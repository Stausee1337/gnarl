
#include <algorithm>
#include <iostream>
#include <optional>
#include <span>
#include <sstream>
#include <string.h>
#include <unordered_map>
#include <sys/stat.h>

#include "basic/format.h"
#include "gnarl/error.h"
#include "gnarl/nodes.h"
#include "gnarl/path_io.h"
#include "gnarl/build_nodes.h"
#include "gnarl/value.h"
#include "gnarl/scope.h"
#include "gnarl/template.h"
#include "gnarl/functions.h"
#include "gnarl/workspace.h"
#include "gnarl/source_file.h"

namespace gnarl {

bool in_range(size_t target, size_t exactly) { return target == exactly; }
bool in_range(size_t target, size_t min, size_t max) {
    return target >= min && target <= max;
}

constexpr std::string_view count2str[] = {
    "zero", "one", "two", "three", "four"
};

std::string expected_argcount(std::string_view name, size_t exactly) {
    return std::string(name) + "() takes exactly " + std::string(count2str[exactly]) + (exactly != 1 ? " arguments" : " argument");
}

std::string expected_argcount(std::string_view name, size_t min, size_t max) {
    if (max - min == 1)
        return std::string(name) 
                + "() takes "
                + std::string(count2str[min])
                + " or "
                + std::string(count2str[max])
                + " arguments";
    return std::string(name) 
            + "() takes between "
            + std::string(count2str[min])
            + " and "
            + std::string(count2str[max])
            + " arguments";
}

template <typename ArgList, typename ...Args>
bool argumentck(std::string name, const ArgList& args, const Span& span, Error* error, Args... range) {
    if (!in_range(args.size(), range...)) {
        *error = Error(span,
                       "Wrong number of arguments to " + name  + "()",
                       expected_argcount(name.c_str(), range...));
        return false;
    }
    return true;
}

class NonNestableBlockScope;
static const Scope::AttributeKey<NonNestableBlockScope> AKEY_NON_NESTABLE_BLOCK;

class NonNestableBlockScope final {
public:
    NonNestableBlockScope(std::string_view block_name, Span call_span, Scope* scope, Error* error) { 
        if (const NonNestableBlockScope* block = scope->query_attribute(&AKEY_NON_NESTABLE_BLOCK)) {
            *error = Error(call_span,
                          "Can't nest these things",
                          "You are trying to nest a " + std::string(block_name) + " inside a " + std::string(block->m_block_name));
            error->append_suberror(Error(block->m_call_span, "The enclosing block"));
            return;
        }
        scope->set_attribute(&AKEY_NON_NESTABLE_BLOCK, *this);
        m_scope = scope;
        m_call_span = call_span;
        m_block_name = block_name;
    }

    ~NonNestableBlockScope() {
        if (m_scope)
            m_scope->delete_attribute(&AKEY_NON_NESTABLE_BLOCK);
    }

private:
    Scope* m_scope = nullptr;
    Span m_call_span;
    std::string_view m_block_name;
};

const std::string_view block_type_names[] = {
    "config",
    "action",
    "action_foreach",
    "copy",
    "executable",
    "generated_file",
    "group",
    "loadable_module",
    "shared_library",
    "source_set",
    "static_library"
};

uint32_t gnu_hash(std::string_view str) {
    uint32_t h = 5381;
    for (char c : str)
        h = (h << 5) + h + static_cast<uint8_t>(c);
    return h;
}

void do_build_node(DependencyNode::Type type, BuildRoot* build_root, Scope* scope, Error* error, Span span, std::string_view target_name, const BlockNode& block) {
    // TODO: figure out how to not that for config nodes, since they are nestable
    NonNestableBlockScope _nnb_scope(block_type_names[static_cast<int>(type)], span, scope, error);

    std::unique_ptr<Scope> owned_scope = std::make_unique<Scope>(scope);
    block.evaluate_in_scope(owned_scope.get(), error);
    if (error->has_error())
        return;

    // build_root->add_node<type>(*owned_scope.get(), error);
    switch (type) {
        case DependencyNode::Type::Config:
            build_root->add_node<ConfigNode>(type, target_name, owned_scope.get(), span, error); 
            break;
        case DependencyNode::Type::Action:
            build_root->add_node<ActionNode>(type, target_name, owned_scope.get(), span, error);
            break;
        case DependencyNode::Type::ActionForeach:
            build_root->add_node<ActionNode>(type, target_name, owned_scope.get(), span, error); 
            break;
        case DependencyNode::Type::Copy:
            build_root->add_node<CopyNode>(type, target_name, owned_scope.get(), span, error); 
            break;
        case DependencyNode::Type::Executable:
            build_root->add_node<CTargetNode>(type, target_name, owned_scope.get(), span, error);
            break;
        case DependencyNode::Type::GeneratedFile:
            build_root->add_node<GeneratedFileNode>(type, target_name, owned_scope.get(), span, error);
            break;
        case DependencyNode::Type::Group:
            build_root->add_node<GroupNode>(type, target_name, owned_scope.get(), span, error); 
            break;
        case DependencyNode::Type::LoadableModule:
            build_root->add_node<LoadableModuleNode>(type, target_name, owned_scope.get(), span, error);
            break;
        case DependencyNode::Type::SharedLibrary:
            build_root->add_node<CTargetNode>(type, target_name, owned_scope.get(), span, error);
            break;
        case DependencyNode::Type::SourceSet:
            build_root->add_node<SourceSetNode>(type, target_name, owned_scope.get(), span, error);
            break;
        case DependencyNode::Type::StaticLibrary:
            build_root->add_node<CTargetNode>(type, target_name, owned_scope.get(), span, error);
            break;
    }

}

Value builtin_assert(Scope* scope, Error* error, const Span& call_span, const std::vector<Value>& args) {
    if (!argumentck("assert", args, call_span, error, 1, 2))
        return Value();
    const Value& condition_value = args[0];
    if (!condition_value.typeck(Value::Kind::Boolean, error))
        return Value();
    bool condition = condition_value.as_boolean();

    std::string message;
    if (args.size() > 1) {
        const Value& message_value = args[1];
        if (!message_value.typeck(Value::Kind::String, error))
            return Value();
        message = message_value.as_string();
    }

    if (condition) return Value();

    *error = Error(call_span, "Assertion failed", message);
    return Value();
}

bool extract_variables_list_or_star(const Value& raw_value,
                                    Error* error,
                                    std::vector<std::string>* variables_list,
                                    bool* is_wildcard) {
    if (raw_value.kind() != Value::Kind::String && raw_value.kind() != Value::Kind::List)
        return false;

    if (raw_value.kind() == Value::Kind::String) {
        if (raw_value.as_string() != "*") return false;
        *is_wildcard = true;
        return true;
    }

    *is_wildcard = false;

    const std::vector<Value>& list = raw_value.as_list();
    for (const auto& v : list) {
        if (!v.typeck(Value::Kind::String, error))
            return false;
        variables_list->push_back(v.as_string());
    }

    return true;
}


void forward_variables_from_list(Scope* dst_scope,
                                  const Scope* src_scope,
                                  const std::vector<std::string>& variables_list,
                                  const std::vector<Value>& variables_value_list,
                                  const std::vector<std::string>& exclude_list,
                                  const Span& variables_list_span,
                                  Error* error) {
    Scope::ValueMap from_scope_values = src_scope->get_values();
    for (const auto& p : from_scope_values) {
        std::vector<std::string>::const_iterator result = std::find(variables_list.begin(), variables_list.end(), p.first);
        if (!(result != variables_list.end()))
            continue;

        auto exclude_iter = std::find_if(exclude_list.begin(),
                                         exclude_list.end(),
                                         [p](auto v) { return p.first == v; });

        if (exclude_iter != exclude_list.end())
            continue;

        if (!dst_scope->has_value(p.first)) {
            size_t idx = result - variables_list.begin();
            const Value& name_value = variables_value_list[idx];
            Span name_span = name_value.origin() ? *name_value.origin() : variables_list_span;
            *error = Error(name_span,
                           "Clobbering existing value",
                           "The current scope already defines a value \"" + std::string(p.first) + "\".\n"
                           "forward_variables_from() won't clobber existing values. If you want to\n"
                           "merge lists you'll need to do that explicitly.");
            const Value& clobbered_value = p.second;
            if (clobbered_value.origin())
                error->append_suberror(Error(*clobbered_value.origin(), "value being clobbered"));
            return;
        }

        dst_scope->set_value(p.first, Value(p.second));
        dst_scope->mark_as_used(p.first);
    }
}

Value builtin_forward_variables_from(Scope* scope, Error* error, const Span& call_span, const std::vector<Value>& args) {
    if (!argumentck("forward_variables_from", args, call_span, error, 2, 3))
        return Value();

    const Value& from_scope_value = args[0];
    if (!from_scope_value.typeck(Value::Kind::Scope, error))
        return Value();
    const Scope& from_scope = from_scope_value.as_scope();

    const Value& variables_list_or_star_value = args[1];
    Span variables_list_or_star_span = variables_list_or_star_value.origin() ? *variables_list_or_star_value.origin() : call_span;
    bool is_wildcard = false;
    std::vector<std::string> variables_list;
    if (!extract_variables_list_or_star(variables_list_or_star_value, error, &variables_list, &is_wildcard)) {
        if (error->has_error())
            return Value();
        *error = Error(variables_list_or_star_span,
                       "Not a valid list of variables to copy",
                       "Expecting either the string \"*\" or a list of strings");
        return Value();
    }

    std::vector<std::string> exclude_filter;
    if (args.size() > 2) {
        const Value& variables_to_not_forward_value = args[2];
        if (variables_to_not_forward_value.kind() != Value::Kind::List) {
            Span span = variables_to_not_forward_value.origin() ? *variables_to_not_forward_value.origin() : call_span;
            *error = Error(span,
                           "Not a valid list of variables to exclude",
                           "Expecting a list of strings");
            return Value();
        }
        const std::vector<Value>& list = variables_to_not_forward_value.as_list();
        for (const auto& v : list) {
            if (!v.typeck(Value::Kind::String, error))
                return Value();
            exclude_filter.push_back(v.as_string());
        }
    }

    if (is_wildcard) {
        Scope::MergeOptions options {
            .mark_as_used = false,
            .skip_private_variables = true,
            .exclude_list = exclude_filter,
        };
        from_scope.merge_into(scope, options, call_span, error);
        return Value();
    }

    forward_variables_from_list(scope,
                                &from_scope,
                                variables_list,
                                variables_list_or_star_value.as_list(),
                                exclude_filter,
                                variables_list_or_star_span,
                                error);
    return Value();
}


Value builtin_filter_include(Scope* scope, Error* error, const Span& call_span, const std::vector<Value>& args) {
    if (!argumentck("filter_include", args, call_span, error, 2))
        return Value();

    print("TODO: implement filter_include(). Requires pattern egine\n");

    return Value(nullptr, std::vector<Value>());
}

enum class PathInfoKind {
    File,
    Name,
    Extension,
    Directory,
    Abspath
};

Value get_path_info_impl(Scope* scope, std::span<const std::string> paths, PathInfoKind kind, bool return_path) {
    std::optional<Path> currdir_cache;

    auto get_current_dir = [&currdir_cache, scope]() -> PathView {
        if (currdir_cache.has_value())
            return currdir_cache.value();
        currdir_cache = scope->file()->path();
        return currdir_cache.value();
    };

    std::vector<Value> results;
    for (const auto& p : paths) {
        PathView path(p);
        switch (kind) {
            case PathInfoKind::File:
                results.push_back(Value(nullptr, std::string(path.file())));
                break;
            case PathInfoKind::Name:
            {
                std::string_view file = path.file();
                splitext(&file);
                results.push_back(Value(nullptr, std::string(file)));
            }
            break;
            case PathInfoKind::Extension:
            {
                std::string_view file = path.file();
                results.push_back(Value(nullptr, std::string(splitext(&file))));
            }
            break;
            case PathInfoKind::Directory:
            {
                PathView parent = path.parent();
                if (parent.size() == 0)
                    results.push_back(Value(nullptr, std::string(".")));
                else
                    results.push_back(Value(nullptr, std::string(parent.string())));
            }
            break;
            case PathInfoKind::Abspath:
            {
                Path resolved = resolve_unique(path, get_current_dir());
                results.push_back(Value(nullptr, std::string(resolved.string())));
            }
            break;
        
        }

    }
    if (return_path)
        return results[0];

    return Value(nullptr, std::move(results));
}

Value builtin_get_path_info(Scope* scope, Error* error, const Span& call_span, const std::vector<Value>& args) {
    if (!argumentck("get_path_info", args, call_span, error, 2))
        return Value();

    const Value& what_value = args[1];
    if (!what_value.typeck(Value::Kind::String, error))
        return Value();
    const std::string& what_string = what_value.as_string();

    PathInfoKind kind;
    if (what_string == "file")
        kind = PathInfoKind::File;
    else if (what_string == "name")
        kind = PathInfoKind::Name;
    else if (what_string == "extension")
        kind = PathInfoKind::Extension;
    else if (what_string == "dir")
        kind = PathInfoKind::Directory;
    else if (what_string == "abspath")
        kind = PathInfoKind::Abspath;
    else {
        Span span = what_value.origin() ? *what_value.origin() : call_span;
        *error = Error(span, "Unknown value for 'what'");
        return Value();
    }

    const Value& path_value = args[0];
    if (path_value.kind() != Value::Kind::String && path_value.kind() != Value::Kind::List) {
        Span span = path_value.origin() ? *path_value.origin() : call_span;
        *error = Error(span, "Path must be a string or a list of strings");
        return Value();
    }

    if (path_value.kind() == Value::Kind::String)
        return get_path_info_impl(scope, std::span<const std::string>(&path_value.as_string(), 1), kind, true);

    const std::vector<Value>& paths_list = path_value.as_list();

    std::vector<std::string> path_strings;
    for (const auto& v : paths_list) {
        if (!path_value.typeck(Value::Kind::String, error))
            return Value();
        path_strings.push_back(v.as_string());
    }

    return get_path_info_impl(scope, std::span(path_strings), kind, false);
}

Value builtin_getenv(Scope* scope, Error* error, const Span& call_span, const std::vector<Value>& args) {
    if (!argumentck("getenv", args, call_span, error, 1))
        return Value();

    const Value& key_value = args[0];
    if (!key_value.typeck(Value::Kind::String, error))
        return Value();
    const std::string& key = key_value.as_string();

    // FIXME: lookup based on "opposite" case as well
    std::string result;
    const char* variable = std::getenv(key.c_str());
    if (variable != nullptr)
        result = std::string(variable);

    return Value(nullptr, std::move(result));
}

Value builtin_import(Scope* scope, Error* error, const Span& call_span, const std::vector<Value>& args) {
    if (!argumentck("import", args, call_span, error, 1))
        return Value();

    const Value& path_value = args[0];
    if (!path_value.typeck(Value::Kind::String, error))
        return Value();
    const std::string& path = path_value.as_string();

    Span span = path_value.origin() ? *path_value.origin() : call_span;

    const Scope* import_scope = Workspace::current()->import_from(path, scope, span, call_span, error);
    if (error->has_error()) 
        return Value();

    Scope::MergeOptions options {
        .mark_as_used = true,
        .skip_private_variables = true,
        .disallow_clobbering = "import"
    };
    import_scope->merge_into(scope, options, call_span, error);

    return Value();
}

Value builtin_len(Scope* scope, Error* error, const Span& call_span, const std::vector<Value>& args) {
    if (!argumentck("len", args, call_span, error, 1))
        return Value();

    const Value& value = args[0];
    switch(value.kind()) {
        case Value::Kind::String:
            return Value(nullptr, static_cast<int64_t>(value.as_string().size()));
        case Value::Kind::List:
            return Value(nullptr, static_cast<int64_t>(value.as_list().size()));
        default:
        {
            Span span = value.origin() ? *value.origin() : call_span;
            *error = Error(span,
                    "len() expects a string or a list",
                    "Got " + std::string(Value::type_name(value)) + " instead");
            return Value();
        }
        break;

    }
}

Value builtin_not_needed_impl(Error* error, 
                              const Span& call_span,
                              const Scope& target_scope,
                              const std::vector<Value>& args) {
    if (args.size() < 1) {
        *error = Error(call_span,
                       "Wrong number of arguments",
                       "The first argument is a scope, expecting two or three arguments");

        return Value();
    }

    const Value& variables_list_or_star_value = args[0];
    Span variables_list_or_star_span = variables_list_or_star_value.origin() ? *variables_list_or_star_value.origin() : call_span;
    bool is_wildcard = false;
    std::vector<std::string> variables_list;
    if (!extract_variables_list_or_star(variables_list_or_star_value, error, &variables_list, &is_wildcard)) {
        if (error->has_error())
            return Value();
        *error = Error(variables_list_or_star_span,
                       "Not a valid list of variables",
                       "Expecting either the string \"*\" or a list of strings");
        return Value();
    }

    std::vector<std::string> exclude_filter;
    if (args.size() > 1) {
        const Value& variables_to_ignore_value = args[1];
        if (variables_to_ignore_value.kind() != Value::Kind::List) {
            Span span = variables_to_ignore_value.origin() ? *variables_to_ignore_value.origin() : call_span;
            *error = Error(span,
                           "Not a valid list of variables to exclude",
                           "Expecting a list of strings");
            return Value();
        }
        const std::vector<Value>& list = variables_to_ignore_value.as_list();
        for (const auto& v : list) {
            if (!v.typeck(Value::Kind::String, error))
                return Value();
            exclude_filter.push_back(v.as_string());
        }
    }

    for (const auto& v : variables_list) {
        if (target_scope.has_value(v))
            target_scope.mark_as_used(v);
    }

    return Value();
}

Value builtin_not_needed(Scope* scope, Error* error, const Span& call_span, const std::vector<Value>& args) {
    if (!argumentck("not_needed", args, call_span, error, 1, 3))
        return Value();

    if (args[0].kind() == Value::Kind::Scope) {
        const Scope& target_scope = args[0].as_scope();
        std::vector<Value> argscpy(args.begin() + 1, args.end());
        return builtin_not_needed_impl(error, call_span, target_scope, argscpy);
    }
    return builtin_not_needed_impl(error, call_span, *scope, args);
}

Value builtin_print(Scope* scope, Error* error, const Span& call_span, const std::vector<Value>& args) {
    std::string result;
    for (auto iterator = args.begin(); iterator != args.end(); ++iterator) {
        if (iterator != args.begin())
            result.push_back(' ');
        result += iterator->stringify();
    }
    result.push_back('\n');

    printf("%s", result.c_str());
    return Value();
}

std::string rebase_path_impl(PathView path, PathView new_base, PathView current_base) {
    Path normalized_path;
    if (path.is_source_absolute() || path.is_absolute())
        normalized_path = normalize(path);
    else {
        Path absolute(current_base);
        absolute += path;
        normalized_path = normalize(absolute);
    }

    if (new_base.size() == 0)
        return std::string(normalized_path.c_str(), normalized_path.size());

    Path normalized_base = normalize(new_base);

    std::vector<PathParser::Component> path_components;
    std::vector<PathParser::Component> base_components;
    PathParser::Component component;

    PathParser path_parser = normalized_path.components();
    while (path_parser.advance(component))
        path_components.push_back(component);

    PathParser base_parser = normalized_base.components();
    while (base_parser.advance(component))
        base_components.push_back(component);

    // Relative paths cannot cross between different roots, including the
    // ordinary root ("/") and the source root ("//").
    if (path_components.empty() || base_components.empty() ||
        path_components[0].kind != base_components[0].kind) {
        return std::string(normalized_path.c_str(), normalized_path.size());
    }

    size_t common = 1;
    while (common < path_components.size() &&
           common < base_components.size() &&
           path_components[common] == base_components[common]) {
        ++common;
    }

    std::string result;
    auto append = [&result](std::string_view value) {
        if (!result.empty())
            result.push_back('/');
        result.append(value);
    };

    for (size_t i = common; i < base_components.size(); ++i)
        append("..");
    for (size_t i = common; i < path_components.size(); ++i)
        append(path_components[i].data);

    return result.empty() ? "." : result;
}

Value builtin_rebase_path(Scope* scope, Error* error, const Span& call_span, const std::vector<Value>& args) {
    if (!argumentck("rebase_path", args, call_span, error, 1, 3))
        return Value();

    const Value& input_value = args[0];
    if (input_value.kind() != Value::Kind::List && input_value.kind() != Value::Kind::String) {
        *error = Error(call_span,
                       "rebase_path requires a list or a string");
        return Value();
    }

    std::vector<std::string> input_paths;
    if (input_value.kind() == Value::Kind::List) {
        for (const auto& v : input_value.as_list()) {
            if (!v.typeck(Value::Kind::String, error))
                return Value();
            input_paths.push_back(v.as_string());
        }
    }

    std::string new_base("");
    std::string current_base_string(".");

    if (args.size() > 1) {
        const Value& new_base_value = args[1];
        if (!new_base_value.typeck(Value::Kind::String, error))
            return Value();
        new_base = new_base_value.as_string();

        if (args.size() > 2) {
            const Value& current_base_value = args[2];
            if (!current_base_value.typeck(Value::Kind::String, error))
                return Value();
            current_base_string = current_base_value.as_string();
        }
    }

    Path current_base_path(current_base_string);
    if (current_base_path.is_absolute() || current_base_path.is_source_absolute())
        current_base_path = normalize(current_base_path);
    else {
        Path absolute = Path(scope->file()->path().parent());
        absolute += current_base_path;
        current_base_path = normalize(absolute);
    }

    if (input_value.kind() == Value::Kind::String) {
        const std::string& path = input_value.as_string();
        return Value(nullptr, rebase_path_impl(path, new_base, current_base_path));
    }

    std::vector<Value> values;
    for (const auto& path : input_paths)
        values.push_back(Value(nullptr, rebase_path_impl(path, new_base, current_base_path)));

    return Value(nullptr, std::move(values));
}

Value builtin_read_file(Scope* scope, Error* error, const Span& call_span, const std::vector<Value>& args) {
    if (!argumentck("read_file", args, call_span, error, 2))
        return Value();

    const Value& filename_value = args[0];
    if (!filename_value.typeck(Value::Kind::String, error))
        return Value();
    const std::string& filename = filename_value.as_string();

    const Value& input_conversion_value = args[1];
    if (!input_conversion_value.typeck(Value::Kind::String, error))
        return Value();
    const std::string& input_conversion = input_conversion_value.as_string();

    if (input_conversion != "" && input_conversion != "string") {
        *error = Error(call_span,
                       "Unsupported IO conversion",
                       "I only support \"\" and \"string\"");
        return Value();
    }

    Path normalized_filename = normalize(filename);

    std::string contents = read_entire_file(normalized_filename.c_str(), error);
    if (error->has_error())
        return Value();

    if (input_conversion == "")
        return Value();

    return Value(nullptr, std::move(contents));
}

Value builtin_write_file(Scope* scope, Error* error, const Span& call_span, const std::vector<Value>& args) {
    if (!argumentck("write_file", args, call_span, error, 2, 3))
        return Value();

    const Value& filename_value = args[0];
    if (!filename_value.typeck(Value::Kind::String, error))
        return Value();
    const std::string& filename = filename_value.as_string();

    const Value& data_value = args[1];
    if (data_value.kind() != Value::Kind::String && data_value.kind() != Value::Kind::List) {
        *error = Error(call_span,
                       "write_file requires a string or a list of strings");
        return Value();
    }

    std::string_view output_conversion = "";
    if (args.size() > 2) {
        const Value& output_conversion_value = args[2];
        if (!output_conversion_value.typeck(Value::Kind::String, error))
            return Value();
        output_conversion = output_conversion_value.as_string();

        if (output_conversion != "" && output_conversion != "string" && output_conversion != "list lines") {
            *error = Error(call_span,
                           "Unsupported IO conversion",
                           "I only support \"\", \"string\" and \"list lines\"");
            return Value();
        }
    }

    if (data_value.kind() == Value::Kind::List && output_conversion == "string") {
        *error = Error(call_span,
                       "write_file requires a string or a list of strings",
                       "If you want to write a list of strings, you mustn't specify the \"string\" conversion");
        return Value();
    } else if (data_value.kind() == Value::Kind::String && output_conversion == "list lines") {
        *error = Error(call_span,
                       "write_file requires a string or a list of strings",
                       "If you want to write a string, you must specify the \"string\" conversion");
        return Value();
    }

    std::string data;
    if (data_value.kind() == Value::Kind::List) {
        const std::vector<Value>& list = data_value.as_list();
        for (const auto& v : list) {
            if (!v.typeck(Value::Kind::String, error))
                return Value();
            data += v.as_string();
            data.push_back('\n');
        }
    } else
        data = data_value.as_string();

    Path normalized_filename = normalize(filename);

    write_file(normalized_filename.c_str(), data, error);
    return Value();
}

Value builtin_path_exists(Scope* scope, Error* error, const Span& call_span, const std::vector<Value>& args) {
    if (!argumentck("split_list", args, call_span, error, 1))
        return Value();

    const Value& path_value = args[0];
    if (!path_value.typeck(Value::Kind::String, error))
        return Value();
    const std::string& path = path_value.as_string();

    const Path& current_dir = scope->file()->path();

    Path resolved_path = resolve_unique(path, current_dir);

    struct stat info;
    bool exists = stat(resolved_path.c_str(), &info) == 0 && S_ISDIR(info.st_mode);

    return Value(nullptr, exists);
}

Value builtin_split_list(Scope* scope, Error* error, const Span& call_span, const std::vector<Value>& args) {
    if (!argumentck("split_list", args, call_span, error, 2))
        return Value();

    const Value& list_value = args[0];
    if (!list_value.typeck(Value::Kind::List, error))
        return Value();
    const std::vector<Value>& list = list_value.as_list();

    const Value& n_value = args[1];
    if (!n_value.typeck(Value::Kind::Integer, error))
        return Value();
    int64_t n = n_value.as_integer();

    std::vector<Value> result;
    result.resize(n);

    int64_t min_items_per_list = static_cast<int64_t>(list.size()) / n;
    int64_t extra_items = static_cast<int64_t>(list.size()) % n;

    int64_t max_items_per_list = min_items_per_list + 1;
    auto prev_item = list.begin();
    for (int64_t i = 0; i < extra_items; ++i) {
        std::vector<Value> sublist;

        auto curr_item = prev_item + max_items_per_list;
        sublist.assign(prev_item, curr_item);
        prev_item = curr_item;

        result[i] = Value(nullptr, std::move(sublist));
    }

    for (int64_t i = extra_items; i < n; ++i) {
        std::vector<Value> sublist;

        auto curr_item = prev_item + min_items_per_list;
        sublist.assign(prev_item, curr_item);
        prev_item = curr_item;

        result[i] = Value(nullptr, std::move(sublist));
    }

    return Value(nullptr, std::move(result));
}

Value builtin_string_join(Scope* scope, Error* error, const Span& call_span, const std::vector<Value>& args) {
    if (!argumentck("string_join", args, call_span, error, 2))
        return Value();

    const Value& delimiter_value = args[0];
    if (!delimiter_value.typeck(Value::Kind::String, error))
        return Value();
    const std::string& delimiter = delimiter_value.as_string();

    const Value& list_value = args[1];
    if (!list_value.typeck(Value::Kind::List, error))
        return Value();
    const std::vector<Value>& list = list_value.as_list();

    std::stringstream stream;
    for (auto iterator = list.begin(); iterator != list.end(); ++iterator) {
        if (iterator != list.begin())
            stream << delimiter;
        if (!iterator->typeck(Value::Kind::String, error))
            return Value();
        stream << iterator->as_string();
    }

    return Value(nullptr, stream.str());
}

Value builtin_string_replace(Scope* scope, Error* error, const Span& call_span, const std::vector<Value>& args) {
    if (!argumentck("string_replace", args, call_span, error, 3, 4))
        return Value();

    const Value& str_value = args[0];
    if (!str_value.typeck(Value::Kind::String, error))
        return Value();
    std::string_view str = std::string_view(str_value.as_string());

    const Value& old_value = args[1];
    if (!old_value.typeck(Value::Kind::String, error))
        return Value();
    std::string_view old = std::string_view(old_value.as_string());

    const Value& new_value = args[2];
    if (!new_value.typeck(Value::Kind::String, error))
        return Value();
    const std::string& mew = new_value.as_string();

    uint64_t max_split = -1;
    if (args.size() > 3) {
        const Value& maxsplit_value = args[3];
        if (!maxsplit_value.typeck(Value::Kind::Integer, error))
            return Value();
        int64_t maxsplit = maxsplit_value.as_integer();

        if (maxsplit < 1) {
            Span span = maxsplit_value.origin() ? *maxsplit_value.origin() : call_span;
            *error = Error(span, "Requested number of replacements is not positive");
            return Value();
        }
        max_split = maxsplit;
    }

    if (str.size() <= old.size()) {
        if (str == old) return Value(nullptr, std::string(mew));
        return Value(nullptr, std::string(str));
    }
    if (old.empty())
        return Value(nullptr, std::string(str));

    std::stringstream result;
    uint64_t split_count = 0;
    auto current = str.begin();
    while (current != str.end() && split_count < max_split) {
        auto match = std::search(current, str.end(), old.begin(), old.end());
        if (match == str.end())
            break;

        result << std::string(current, match);
        result << mew;
        current = match + old.size();
        split_count++;
    }

    result << std::string(current, str.end());
    return Value(nullptr, result.str());
}

std::string_view chop_by_delim(std::string_view* string, std::string_view delimiter) {
    if (delimiter.empty()) {
        std::string_view result = *string;
        *string = "";
        return result;
    }

    std::string_view original = *string;
    auto match = std::search(
        original.begin(), original.end(),
        delimiter.begin(), delimiter.end());

    if (match == original.end()) {
        *string = "";
        return original;
    }

    size_t segment_size = match - original.begin();
    *string = original.substr(segment_size + delimiter.size());
    return original.substr(0, segment_size);
}

Value builtin_string_split(Scope* scope, Error* error, const Span& call_span, const std::vector<Value>& args) {
    if (!argumentck("string_split", args, call_span, error, 1, 2))
        return Value();

    const Value& string_value = args[0];
    if (!string_value.typeck(Value::Kind::String, error))
        return Value();
    std::string_view string = std::string_view(string_value.as_string());

    // FIXME: gn's string_split edge-behaviour is actually quite different.
    // It behaves differently between default (whitespace) and non-default delimiters
    std::string_view delimiter = " ";
    if (args.size() > 1) {
        const Value& delimiter_value = args[1];
        if (!delimiter_value.typeck(Value::Kind::String, error))
            return Value();
        delimiter = delimiter_value.as_string();
        if (delimiter.empty()) {
            Span span = delimiter_value.origin() ? *delimiter_value.origin() : call_span;
            *error = Error(span, "Seperator argument to string_split() cannot be an empty string");
            return Value();
        }
    }

    std::vector<Value> result;
    while (string.length()) {
        std::string_view segment = chop_by_delim(&string, delimiter);
        result.push_back(Value(nullptr, std::string(segment)));
    }

    return Value(nullptr, std::move(result));
}

Value builtin_defined(Scope* scope, Error* error, const Span& call_span, const ListNode& args) {
    if (!argumentck("defined", args, call_span, error, 1))
        return Value();

    const BaseNode* node = args[0];
    if (!(node->as_identifier() || node->as_accessor())) {
        *error = Error(call_span,
                      "Bad thing passed to defined()",
                      "It should be of the from defined(foo), defined(foo.bar) or defined(foo[<string-expression>])");
        return Value();
    }

    if (auto ident = node->as_identifier())
        return Value(nullptr, scope->has_value(ident->tok().value()));

    auto accessor = node->as_accessor();
    IdentifierNode identifier(accessor->base());
    Value node_scope_value = identifier.evaluate(scope, error);
    if (error->has_error())
        return Value();
    if (!node_scope_value.typeck(Value::Kind::Scope, error))
        return Value();

    const Scope& node_scope = node_scope_value.as_scope();
    if (auto member = accessor->member())
        return Value(nullptr, node_scope.has_value(member->tok().value()));

    Value subscript_value = accessor->subscript()->evaluate(scope, error);
    if (error->has_error())
        return Value();
    if (!subscript_value.typeck(Value::Kind::String, error))
        return Value();

    const std::string& subscript = subscript_value.as_string();
    return Value(nullptr, node_scope.has_value(subscript));
}

Value builtin_foreach(Scope* scope,
                      Error* error,
                      const Span& call_span,
                      const ListNode& args,
                      const BlockNode& block) {
    if (!argumentck("foreach", args, call_span, error, 2))
        return Value();

    if (!args[0]->as_identifier()) {
        *error = Error(args[0], "Expected identifier for the loop var");
        return Value();
    }
    const IdentifierNode* identifier = args[0]->as_identifier();

    Value list_value = args.evaluate(scope, error, 1);
    if (error->has_error())
        return Value();
    if (!list_value.typeck(Value::Kind::List, error))
        return Value();

    const std::vector<Value>& list = list_value.as_list();
    for (const auto& v : list) {
        scope->set_value(identifier->tok().value(), Value(v));
        block.evaluate(scope, error);
        if (error->has_error())
            return Value();
    }
    return Value();
}

Value builtin_declare_args(Scope* scope,
                           Error* error,
                           const Span& call_span,
                           const std::vector<Value>& args,
                           const BlockNode& block) {
    NonNestableBlockScope _nnb_scope("declare_args", call_span, scope, error);
    if (error->has_error())
        return Value();

    print("TODO: declare args\n");

    // TODO: actually declare the args
    block.evaluate(scope, error);
    return Value();
}

Value builtin_action(Scope* scope,
                     Error* error,
                     const Span& call_span,
                     const std::vector<Value>& args,
                     const BlockNode& block) {
    if (!argumentck("action", args, call_span, error, 1))
        return Value();

    const Value& target_name_value = args[0];
    if (!target_name_value.typeck(Value::Kind::String, error))
        return Value();
    const std::string& target_name = target_name_value.as_string();

    Scope* base_scope = scope->base_scope(); // Use the base scope, not the template declaration scope
    if (!base_scope)
        base_scope = scope;

    BuildRoot* root = base_scope->get_build_root();
    if (!root) {
        *error = Error(call_span, "Not valid from an import", "You can only create build nodes inside a build root");
        return Value();
    }

    do_build_node(DependencyNode::Action, root, scope, error, call_span, target_name, block);

    return Value();
}

Value builtin_action_foreach(Scope* scope,
                     Error* error,
                     const Span& call_span,
                     const std::vector<Value>& args,
                     const BlockNode& block) {
    if (!argumentck("action_foreach", args, call_span, error, 1))
        return Value();

    const Value& target_name_value = args[0];
    if (!target_name_value.typeck(Value::Kind::String, error))
        return Value();
    const std::string& target_name = target_name_value.as_string();

    Scope* base_scope = scope->base_scope(); // Use the base scope, not the template declaration scope
    if (!base_scope)
        base_scope = scope;

    BuildRoot* root = base_scope->get_build_root();
    if (!root) {
        *error = Error(call_span, "Not valid from an import", "You can only create build nodes inside a build root");
        return Value();
    }

    do_build_node(DependencyNode::ActionForeach, root, scope, error, call_span, target_name, block);

    return Value();
}

Value builtin_config(Scope* scope,
                     Error* error,
                     const Span& call_span,
                     const std::vector<Value>& args,
                     const BlockNode& block) {
    if (!argumentck("config", args, call_span, error, 1))
        return Value();

    const Value& target_name_value = args[0];
    if (!target_name_value.typeck(Value::Kind::String, error))
        return Value();
    const std::string& target_name = target_name_value.as_string();

    Scope* base_scope = scope->base_scope(); // Use the base scope, not the template declaration scope
    if (!base_scope)
        base_scope = scope;

    BuildRoot* root = base_scope->get_build_root();
    if (!root) {
        *error = Error(call_span, "Not valid from an import", "You can only create build nodes inside a build root");
        return Value();
    }

    do_build_node(DependencyNode::Config, root, scope, error, call_span, target_name, block);

    return Value();
}

Value builtin_copy(Scope* scope,
                   Error* error,
                   const Span& call_span,
                   const std::vector<Value>& args,
                   const BlockNode& block) {
    if (!argumentck("copy", args, call_span, error, 1))
        return Value();

    const Value& target_name_value = args[0];
    if (!target_name_value.typeck(Value::Kind::String, error))
        return Value();
    const std::string& target_name = target_name_value.as_string();

    Scope* base_scope = scope->base_scope(); // Use the base scope, not the template declaration scope
    if (!base_scope)
        base_scope = scope;

    BuildRoot* root = base_scope->get_build_root();
    if (!root) {
        *error = Error(call_span, "Not valid from an import", "You can only create build nodes inside a build root");
        return Value();
    }

    do_build_node(DependencyNode::Copy, root, scope, error, call_span, target_name, block);

    return Value();
}

Value builtin_executable(Scope* scope,
                         Error* error,
                         const Span& call_span,
                         const std::vector<Value>& args,
                         const BlockNode& block) {
    if (!argumentck("executable", args, call_span, error, 1))
        return Value();

    const Value& target_name_value = args[0];
    if (!target_name_value.typeck(Value::Kind::String, error))
        return Value();
    const std::string& target_name = target_name_value.as_string();

    Scope* base_scope = scope->base_scope(); // Use the base scope, not the template declaration scope
    if (!base_scope)
        base_scope = scope;

    BuildRoot* root = base_scope->get_build_root();
    if (!root) {
        *error = Error(call_span, "Not valid from an import", "You can only create build nodes inside a build root");
        return Value();
    }

    do_build_node(DependencyNode::Executable, root, scope, error, call_span, target_name, block);

    return Value();
}

Value builtin_generated_file(Scope* scope,
                             Error* error,
                             const Span& call_span,
                             const std::vector<Value>& args,
                             const BlockNode& block) {
    if (!argumentck("generated_file", args, call_span, error, 1))
        return Value();

    const Value& target_name_value = args[0];
    if (!target_name_value.typeck(Value::Kind::String, error))
        return Value();
    const std::string& target_name = target_name_value.as_string();

    Scope* base_scope = scope->base_scope(); // Use the base scope, not the template declaration scope
    if (!base_scope)
        base_scope = scope;

    BuildRoot* root = base_scope->get_build_root();
    if (!root) {
        *error = Error(call_span, "Not valid from an import", "You can only create build nodes inside a build root");
        return Value();
    }

    do_build_node(DependencyNode::GeneratedFile, root, scope, error, call_span, target_name, block);

    return Value();
}

Value builtin_group(Scope* scope,
                    Error* error,
                    const Span& call_span,
                    const std::vector<Value>& args,
                    const BlockNode& block) {
    if (!argumentck("group", args, call_span, error, 1))
        return Value();

    const Value& target_name_value = args[0];
    if (!target_name_value.typeck(Value::Kind::String, error))
        return Value();
    const std::string& target_name = target_name_value.as_string();

    Scope* base_scope = scope->base_scope(); // Use the base scope, not the template declaration scope
    if (!base_scope)
        base_scope = scope;

    BuildRoot* root = base_scope->get_build_root();
    if (!root) {
        *error = Error(call_span, "Not valid from an import", "You can only create build nodes inside a build root");
        return Value();
    }

    do_build_node(DependencyNode::Group, root, scope, error, call_span, target_name, block);

    return Value();
}

Value builtin_loadable_module(Scope* scope,
                              Error* error,
                              const Span& call_span,
                              const std::vector<Value>& args,
                              const BlockNode& block) {
    if (!argumentck("loadable_module", args, call_span, error, 1))
        return Value();

    const Value& target_name_value = args[0];
    if (!target_name_value.typeck(Value::Kind::String, error))
        return Value();
    const std::string& target_name = target_name_value.as_string();

    Scope* base_scope = scope->base_scope(); // Use the base scope, not the template declaration scope
    if (!base_scope)
        base_scope = scope;

    BuildRoot* root = base_scope->get_build_root();
    if (!root) {
        *error = Error(call_span, "Not valid from an import", "You can only create build nodes inside a build root");
        return Value();
    }

    do_build_node(DependencyNode::LoadableModule, root, scope, error, call_span, target_name, block);

    return Value();
}

Value builtin_shared_library(Scope* scope,
                             Error* error,
                             const Span& call_span,
                             const std::vector<Value>& args,
                             const BlockNode& block) {
    if (!argumentck("shared_library", args, call_span, error, 1))
        return Value();

    const Value& target_name_value = args[0];
    if (!target_name_value.typeck(Value::Kind::String, error))
        return Value();
    const std::string& target_name = target_name_value.as_string();

    Scope* base_scope = scope->base_scope(); // Use the base scope, not the template declaration scope
    if (!base_scope)
        base_scope = scope;

    BuildRoot* root = base_scope->get_build_root();
    if (!root) {
        *error = Error(call_span, "Not valid from an import", "You can only create build nodes inside a build root");
        return Value();
    }

    do_build_node(DependencyNode::SharedLibrary, root, scope, error, call_span, target_name, block);

    return Value();
}

Value builtin_source_set(Scope* scope,
                         Error* error,
                         const Span& call_span,
                         const std::vector<Value>& args,
                         const BlockNode& block) {
    if (!argumentck("source_set", args, call_span, error, 1))
        return Value();

    const Value& target_name_value = args[0];
    if (!target_name_value.typeck(Value::Kind::String, error))
        return Value();
    const std::string& target_name = target_name_value.as_string();

    Scope* base_scope = scope->base_scope(); // Use the base scope, not the template declaration scope
    if (!base_scope)
        base_scope = scope;

    BuildRoot* root = base_scope->get_build_root();
    if (!root) {
        *error = Error(call_span, "Not valid from an import", "You can only create build nodes inside a build root");
        return Value();
    }

    do_build_node(DependencyNode::SourceSet, root, scope, error, call_span, target_name, block);

    return Value();
}

Value builtin_static_library(Scope* scope,
                             Error* error,
                             const Span& call_span,
                             const std::vector<Value>& args,
                             const BlockNode& block) {
    if (!argumentck("static_library", args, call_span, error, 1))
        return Value();

    const Value& target_name_value = args[0];
    if (!target_name_value.typeck(Value::Kind::String, error))
        return Value();
    const std::string& target_name = target_name_value.as_string();

    Scope* base_scope = scope->base_scope(); // Use the base scope, not the template declaration scope
    if (!base_scope)
        base_scope = scope;

    BuildRoot* root = base_scope->get_build_root();
    if (!root) {
        *error = Error(call_span, "Not valid from an import", "You can only create build nodes inside a build root");
        return Value();
    }

    do_build_node(DependencyNode::StaticLibrary, root, scope, error, call_span, target_name, block);

    return Value();
}

Value builtin_set_defaults(Scope* scope,
                           Error* error,
                           const Span& call_span,
                           const std::vector<Value>& args,
                           const BlockNode& block) {
    NonNestableBlockScope _nnb_scope("set_defaults", call_span, scope, error);
    if (error->has_error())
        return Value();

    if (!argumentck("set_defaults", args, call_span, error, 1))
        return Value();

    const Value& name_value = args[0];
    if (!name_value.typeck(Value::Kind::String, error))
        return Value();
    const std::string& name = name_value.as_string();

    print("TODO: set_defaults block: {}\n", name.c_str());

    return Value();
}

Value builtin_target(Scope* scope,
                     Error* error,
                     const Span& call_span,
                     const std::vector<Value>& args,
                     const BlockNode& block) {
    if (!argumentck("target", args, call_span, error, 2))
        return Value();

    const Value& target_type_value = args[0];
    if (!target_type_value.typeck(Value::Kind::String, error))
        return Value();
    const std::string& target_type = target_type_value.as_string();

    const Value& target_name_value = args[0];
    if (!target_name_value.typeck(Value::Kind::String, error))
        return Value();
    const std::string& target_name = target_name_value.as_string();

    // TODO: check that the target type is valid (i.e. is in the list of known target types)

    const Template* tmpl = scope->get_template(target_type);
    DependencyNode::Type node_type;
    if (!tmpl) {
        if (target_type == "action")
            node_type = DependencyNode::Type::Action;
        else if (target_type == "action_foreach")
            node_type = DependencyNode::Type::ActionForeach;
        else if (target_type == "copy")
            node_type = DependencyNode::Type::Copy;
        else if (target_type == "executable")
            node_type = DependencyNode::Type::Executable;
        else if (target_type == "generated_file")
            node_type = DependencyNode::Type::GeneratedFile;
        else if (target_type == "group")
            node_type = DependencyNode::Type::Group;
        else if (target_type == "loadable_module")
            node_type = DependencyNode::Type::LoadableModule;
        else if (target_type == "static_library")
            node_type = DependencyNode::Type::StaticLibrary;
        else if (target_type == "source_set")
            node_type = DependencyNode::Type::SourceSet;
        else if (target_type == "shared_library")
            node_type = DependencyNode::Type::SharedLibrary;
        else {
            *error = Error(target_type_value.origin() ? *target_type_value.origin() : call_span,
                           "Unknown target type",
                           "I don't know how to build a target of type '" + target_type + "'");
            return Value();
        }
    }
    

    Scope* base_scope = scope->base_scope(); // Use the base scope, not the template declaration scope
    if (!base_scope)
        base_scope = scope;

    BuildRoot* root = base_scope->get_build_root();
    if (!root) {
        *error = Error(call_span, "Not valid from an import", "You can only create build nodes inside a build root");
        return Value();
    }

    if (tmpl) {
        tmpl->invoke(scope, block, target_name, call_span, error);
        return Value();
    }
    
    do_build_node(node_type, root, scope, error, call_span, target_name, block);


    return Value();
}

Value builtin_template(Scope* scope,
                       Error* error,
                       const Span& call_span,
                       const std::vector<Value>& args,
                       const BlockNode& block) {
    NonNestableBlockScope _nnb_scope("template", call_span, scope, error);
    if (error->has_error())
        return Value();

    if (!argumentck("template", args, call_span, error, 1))
        return Value();

    const Value& name_value = args[0];
    if (!name_value.typeck(Value::Kind::String, error))
        return Value();
    const std::string& name = name_value.as_string();

    const Template* existing = scope->get_template(name);
    if (existing) {
        *error = Error(call_span,
                       "Duplicate template definition",
                       "A template with this name was already defined");
        error->append_suberror(Error(existing->span(), "Previous definition"));
        return Value();
    }

    std::unique_ptr<Template> templ = std::make_unique<Template>(name, scope, call_span, &block);
    scope->add_template(std::move(templ));

    return Value();
}

using FlatFunc = Value(Scope* scope, Error* error, const Span& call, const std::vector<Value>& args);
using FlatMacro = Value(Scope* scope, Error* error, const Span& call, const ListNode& args);
using BlockFunc = Value(Scope* scope, Error* error, const Span& call, const std::vector<Value>& args, const BlockNode& block);
using BlockMacro = Value(Scope* scope, Error* error, const Span& call, const ListNode& args, const BlockNode& block);

struct BuiltinInfo final {
    enum Linkage {
        func  = 0b00,
        macro = 0b01,
        flat  = 0b00,
        block = 0b10,
    };

    bool is_block() const { return link & block; }
    bool is_macro() const { return link & macro; }
    
    Linkage link;
    union {
        FlatFunc*   flatfunc;
        FlatMacro*  flatmacro;
        BlockFunc*  blockfunc;
        BlockMacro* blockmacro;
    };
};


struct BuiltinFunctionContainer final {
    using Info = BuiltinInfo;
    using Map = std::unordered_map<std::string_view, Info>;

    BuiltinFunctionContainer() {
#define REG_LINKAGE(name, fob, fom) \
    map[#name] = BuiltinInfo { .link = (Info::Linkage)(Info::fob | Info::fom), .fob##fom = &builtin_##name };

#define REG_FLAT_FUNC(name)   REG_LINKAGE(name, flat,  func)
#define REG_FLAT_MACRO(name)  REG_LINKAGE(name, flat,  macro)
#define REG_BLOCK_FUNC(name)  REG_LINKAGE(name, block, func)
#define REG_BLOCK_MACRO(name) REG_LINKAGE(name, block, macro)

BUILTIN_LIST(REG_FLAT_FUNC, REG_FLAT_MACRO, REG_BLOCK_FUNC, REG_BLOCK_MACRO)

#undef REG_FLAT_FUNC
#undef REG_FLAT_MACRO
#undef REG_BLOCK_FUNC
#undef REG_BLOCK_MACRO
#undef REG_LINKAGE
    }

    Map map;
};

const BuiltinInfo* lookup_builtin(const std::string_view& name) {
    static BuiltinFunctionContainer builtins;
    BuiltinFunctionContainer::Map::const_iterator iterator = builtins.map.find(name);
    if (iterator == builtins.map.end())
        return nullptr;
    return &iterator->second;
}

Value FunctionCallNode::evaluate(Scope* scope, Error* error) const {
    Span call_span = get_span();

    const BuiltinInfo* builtin = lookup_builtin(m_function.value());
    if (!builtin) {
        // FIXME: templates should take priority over builtins (as stuff like `executable` can be
        // clobbered by templates). Importantly, there needs to be some template scope to mitigate
        // infinite recursion
        const Template* tmpl = scope->get_template(m_function.value());
        if (!tmpl) {
            *error = Error(m_function.span(), "Unknown function");
            return Value();
        }
        if (!m_block) {
            *error = Error(m_block->get_span(),
                           "Unexpected '{'",
                           "This function call doesn't take a {} block following it, and you\n"
                           "can't have a block that's not connected to something like an if\n"
                           "statement or a target declaration");
            error->append_span(m_function.span());
            return Value();
        }
        Value args_value = m_args->evaluate(scope, error);
        if (error->has_error())
            return Value();
        DCHECK(args_value.kind() == Value::Kind::List);
        const std::vector<Value>& args = args_value.as_list();

        if (!argumentck("template invocation", args, call_span, error, 1))
            return Value();

        if (!args[0].typeck(Value::Kind::String, error))
            return Value();
    
        Scope* base_scope = scope->base_scope(); // Use the base scope, not the template declaration scope
        if (!base_scope)
            base_scope = scope;

        BuildRoot* root = base_scope->get_build_root();
        if (!root) {
            *error = Error(call_span, "Not valid from an import", "You can only create build nodes inside a build root");
            return Value();
        }

        const std::string& target_name = args[0].as_string();

        tmpl->invoke(scope, *m_block.get(), target_name, Span(m_function.position(), m_block->end().position()), error);
        return Value();
    }

    if (!builtin->is_block() && m_block) {
        *error = Error(m_block->get_span(),
                       "Unexpected '{'",
                       "This function call doesn't take a {} block following it, and you\n"
                       "can't have a block that's not connected to something like an if\n"
                       "statement or a target declaration");
        error->append_span(m_function.span());
        return Value();
    }

    if (builtin->is_block() && !m_block) {
        *error = Error(m_function.span(), "This function call requires a block");
        return Value();
    }


#define MK_FLAT_OR_BLOCK_CALL(func_or_macro)                                                \
    if (builtin->is_block())                                                                \
        result = builtin->block##func_or_macro(scope, error, call_span, args, *m_block);    \
    else                                                                                    \
        result = builtin->flat##func_or_macro(scope, error, call_span, args);

    Value result;

    if (builtin->is_macro()) {
        const ListNode& args = *m_args;
        MK_FLAT_OR_BLOCK_CALL(macro);
    } else {
        Value args_value = m_args->evaluate(scope, error);
        if (error->has_error())
            return Value();
        DCHECK(args_value.kind() == Value::Kind::List);
        const std::vector<Value>& args = args_value.as_list();
        MK_FLAT_OR_BLOCK_CALL(func);
    }

    if (result.kind() != Value::Kind::None)
        result.set_origin(this->get_span());
    return result;

#undef MK_FLAT_OR_BLOCK_CALL
}

}

