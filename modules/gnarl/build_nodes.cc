#include "gnarl/build_nodes.h"
#include "gnarl/build_root.h"

namespace gnarl {
namespace {

bool parse_resolved_paths(
    std::vector<DeclaredPath>* out,
    const Value* value,
    Scope* scope,
    Span origin,
    Error* error) {
    if (!value)
        return true;
    if (!value->typeck(Value::Kind::List, error, origin))
        return false;

    std::vector<DeclaredPath> paths;
    paths.reserve(value->as_list().size());
    for (const Value& item : value->as_list()) {
        if (!item.typeck(Value::Kind::String, error, origin))
            return false;
        Span span = item.origin() ? *item.origin() : origin;
        paths.push_back({
            .path = resolve_unique(item.as_string(), scope->file().path().parent()),
            .span = span,
        });
    }
    *out = std::move(paths);
    return true;
}

bool reject_unsupported_path_variables(Scope* scope, Span origin, Error* error) {
    const Scope::ValueMap values = scope->get_values();
    for (std::string_view name : {"inputs", "output_name", "output_extension"}) {
        auto found = values.find(name);
        if (found == values.end())
            continue;
        Span span = found->second.origin() ? *found->second.origin() : origin;
        *error = Error(span, "Unsupported variable '" + std::string(name) + "'");
        return false;
    }
    return true;
}

std::vector<DeclaredVariable> declared_variables(Scope* scope, Span origin) {
    std::vector<DeclaredVariable> variables;
    for (const auto& [name, value] : scope->get_values()) {
        variables.push_back({
            .name = std::string(name),
            .span = value.origin() ? *value.origin() : origin,
        });
    }
    return variables;
}

}

ConfigNode* DependencyNode::as_config_node() {
    return nullptr;
}

TargetNode* DependencyNode::as_target_node() {
    return nullptr;
}

ConfigNode* ConfigNode::as_config_node() {
    return this;
}

TargetNode* TargetNode::as_target_node() {
    return this;
}

std::unique_ptr<ConfigNode> parse_config_node(
    std::string_view label,
    Scope* scope,
    Span origin,
    Error* error) {
    BuildRoot* build_root = scope->get_build_root();
    DCHECK(build_root);
    auto node = std::make_unique<ConfigNode>(
        Label::declaration(Path(build_root->path()), std::string(label)), origin);

    node->m_declared_variables = declared_variables(scope, origin);
    if (!reject_unsupported_path_variables(scope, origin, error))
        return nullptr;
    if (!parse_from_scope(&node->m_flags, scope, origin, error))
        return nullptr;
    if (!parse_optional(&node->m_configs, scope->get_value("configs"), origin, error, scope))
        return nullptr;
    if (!parse_optional(&node->m_visibility, scope->get_value("visibility"), origin, error))
        return nullptr;
    if (!parse_resolved_paths(
            &node->m_flags.resolved_include_dirs,
            scope->get_value("include_dirs"),
            scope,
            origin,
            error)
        || !parse_resolved_paths(
            &node->m_flags.resolved_lib_dirs,
            scope->get_value("lib_dirs"),
            scope,
            origin,
            error))
        return nullptr;

    return node;
}

std::unique_ptr<TargetNode> parse_target_node(
    TargetNode::Type type,
    std::string_view label,
    Scope* scope,
    Span origin,
    Error* error) {
    BuildRoot* build_root = scope->get_build_root();
    DCHECK(build_root);
    auto node = std::make_unique<TargetNode>(
        type,
        Label::declaration(Path(build_root->path()), std::string(label)),
        origin);

    node->m_declared_variables = declared_variables(scope, origin);
    if (!reject_unsupported_path_variables(scope, origin, error))
        return nullptr;
    if (!parse_from_scope(&node->m_deps, scope, origin, error))
        return nullptr;
    if (!parse_from_scope(&node->m_dependent_configs, scope, origin, error))
        return nullptr;
    if (!parse_from_scope(&node->m_general, scope, origin, error))
        return nullptr;
    if (!parse_resolved_paths(
            &node->m_general.resolved_sources,
            scope->get_value("sources"),
            scope,
            origin,
            error))
        return nullptr;

    switch (type) {
        case TargetNode::Action:
        case TargetNode::ActionForeach:
            if (!parse_from_scope(&node->m_flags, scope, origin, error))
                return nullptr;
            if (!parse_from_scope(&node->m_action, scope, origin, error))
                return nullptr;
            if (scope->get_value("outputs") == nullptr) {
                *error = Error(origin, "Action has no outputs",
                               "If you have no outputs, the build system cannot tell when your script needs to be run");
                return nullptr;
            }
            if (scope->get_value("script") == nullptr) {
                *error = Error(origin, "This target requires a 'script'");
                return nullptr;
            }
            break;
        case TargetNode::Copy:
            if (!parse_from_scope(&node->m_copy, scope, origin, error))
                return nullptr;
            if (scope->get_value("sources") == nullptr) {
                *error = Error(origin, "Copy target has no sources");
                return nullptr;
            }
            if (scope->get_value("outputs") == nullptr) {
                *error = Error(origin, "Copy target has no outputs");
                return nullptr;
            }
            break;
        case TargetNode::Executable:
        case TargetNode::LoadableModule:
        case TargetNode::SharedLibrary:
        case TargetNode::SourceSet:
        case TargetNode::StaticLibrary:
            if (!parse_from_scope(&node->m_flags, scope, origin, error))
                return nullptr;
            if (!parse_from_scope(&node->m_binary, scope, origin, error))
                return nullptr;
            break;
        case TargetNode::GeneratedFile:
            if (!parse_from_scope(&node->m_generated_file, scope, origin, error))
                return nullptr;
            if (scope->get_value("outputs") == nullptr) {
                *error = Error(origin, "Generated file has no outputs");
                return nullptr;
            }
            if (scope->get_value("contents") == nullptr && scope->get_value("data_keys") == nullptr) {
                *error = Error(origin,
                               "Generated file has no contents or data keys",
                               "Specify either 'contents' or 'data_keys'");
                return nullptr;
            }
            break;
        case TargetNode::Group:
            if (!parse_from_scope(&node->m_group, scope, origin, error))
                return nullptr;
            break;
    }
    if (!parse_resolved_paths(
            &node->m_flags.resolved_include_dirs,
            scope->get_value("include_dirs"),
            scope,
            origin,
            error)
        || !parse_resolved_paths(
            &node->m_flags.resolved_lib_dirs,
            scope->get_value("lib_dirs"),
            scope,
            origin,
            error))
        return nullptr;

    return node;
}

}
