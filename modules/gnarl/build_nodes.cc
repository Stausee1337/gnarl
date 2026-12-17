#include "basic/format.h"
#include "gnarl/build_nodes.h"
#include "gnarl/value.h"

namespace gnarl {

template <typename T>
struct ValueParsingTraits;

template <typename T>
struct ScopeParsingTraits;

template<typename T>
bool parse_optional(T* out, const Value* value, Span origin, Error* error) {
    if (value == nullptr) return true;
    *out = ValueParsingTraits<T>::parse(*value, origin, error);
    return !error->has_error();
}

template<typename T>
bool parse_required(T* out, const Value* value, Span origin, Error* error, std::string error_message, std::string error_help = std::string()) {
    if (value == nullptr) {
        *error = Error(origin, error_message, error_help);
        return false;
    }
    *out = ValueParsingTraits<T>::parse(*value, origin, error);
    return !error->has_error();
}

template<typename T>
bool parse_from_scope(T* out, Scope* scope, Span origin, Error* error) {
    *out = ScopeParsingTraits<T>::parse(scope, origin, error);
    return !error->has_error();
}

template<>
struct ValueParsingTraits<bool> {
    static bool parse(Value value, Span origin, Error* error) {
        if (!value.typeck(Value::Kind::Boolean, error))
            return false;
        return value.as_boolean();
    }
};

template<>
struct ValueParsingTraits<Spanned<std::string>> { 
    static Spanned<std::string> parse(Value value, Span origin, Error* error) {
        if (!value.typeck(Value::Kind::String, error))
            return Spanned(std::string(), origin);
        Span span = value.origin() ? *value.origin() : origin;
        return Spanned(value.as_string(), span);
    }
};

template<>
struct ValueParsingTraits<std::vector<Spanned<std::string>>> {
    using Result = std::vector<Spanned<std::string>>;
 
    static Result parse(Value value, Span origin, Error* error) {
        std::vector<Spanned<std::string>> result;

        if (!value.typeck(Value::Kind::List, error))
            return Result();

        const std::vector<Value>& list = value.as_list();
        for (const auto& v : list) {
            if (!v.typeck(Value::Kind::String, error))
                return Result();

            Span span = v.origin() ? *v.origin() : origin;
            result.push_back(Spanned(v.as_string(), span));
        }

        return result;
    }
};


template<>
struct ScopeParsingTraits<CommonFlags> {
    static CommonFlags parse(Scope* scope, Span origin, Error* error) {
        CommonFlags flags;

        if (!parse_optional(&flags.m_asmflags, scope->get_value("asmflags"), origin, error))
            return CommonFlags();
        if (!parse_optional(&flags.m_cflags, scope->get_value("cflags"), origin, error))
            return CommonFlags();
        if (!parse_optional(&flags.m_cflags_c, scope->get_value("cflags_c"), origin, error))
            return CommonFlags();
        if (!parse_optional(&flags.m_cflags_cc, scope->get_value("cflags_cc"), origin, error))
            return CommonFlags();
        if (!parse_optional(&flags.m_cflags_objc, scope->get_value("cflags_objc"), origin, error))
            return CommonFlags();
        if (!parse_optional(&flags.m_cflags_objcc, scope->get_value("cflags_objcc"), origin, error))
            return CommonFlags();
        if (!parse_optional(&flags.m_defines, scope->get_value("defines"), origin, error))
            return CommonFlags();
        if (!parse_optional(&flags.m_include_dirs, scope->get_value("include_dirs"), origin, error))
            return CommonFlags();
        if (!parse_optional(&flags.m_inputs, scope->get_value("inputs"), origin, error))
            return CommonFlags();
        if (!parse_optional(&flags.m_ldflags, scope->get_value("ldflags"), origin, error))
            return CommonFlags();
        if (!parse_optional(&flags.m_lib_dirs, scope->get_value("lib_dirs"), origin, error))
            return CommonFlags();
        if (!parse_optional(&flags.m_libs, scope->get_value("libs"), origin, error))
            return CommonFlags();
        if (!parse_optional(&flags.m_precompiled_header, scope->get_value("precompiled_header"), origin, error))
            return CommonFlags();
        if (!parse_optional(&flags.m_precompiled_source, scope->get_value("precompiled_source"), origin, error))
            return CommonFlags();
        if (!parse_optional(&flags.m_testonly, scope->get_value("testonly"), origin, error))
            return CommonFlags();

        return flags;
    }
};

template<>
struct ScopeParsingTraits<CommonDeps> {
    static CommonDeps parse(Scope* scope, Span span, Error* error) {
        CommonDeps deps;

        if (!parse_optional(&deps.m_assert_no_deps, scope->get_value("assert_no_deps"), span, error))
            return CommonDeps();
        if (!parse_optional(&deps.m_data_deps, scope->get_value("data_deps"), span, error))
            return CommonDeps();
        if (!parse_optional(&deps.m_deps, scope->get_value("deps"), span, error))
            return CommonDeps();
        if (!parse_optional(&deps.m_public_deps, scope->get_value("public_deps"), span, error))
            return CommonDeps();
        if (!parse_optional(&deps.m_runtime_deps, scope->get_value("runtime_deps"), span, error))
            return CommonDeps();
        if (!parse_optional(&deps.m_write_runtime_deps, scope->get_value("write_runtime_deps"), span, error))
            return CommonDeps();

        return deps;
    }
};

template<>
struct ScopeParsingTraits<DependentConfigs> {
    static DependentConfigs parse(Scope* scope, Span span, Error* error) {
        DependentConfigs configs;

        if (!parse_optional(&configs.m_all_dependent_configs, scope->get_value("all_dependent_configs"), span, error))
            return DependentConfigs();
        if (!parse_optional(&configs.m_public_configs, scope->get_value("public_configs"), span, error))
            return DependentConfigs();

        return configs;
    }
};

template<>
struct ScopeParsingTraits<GeneralVars> {
    static GeneralVars parse(Scope* scope, Span span, Error* error) {
        GeneralVars vars;

        if (!parse_optional(&vars.m_check_includes, scope->get_value("check_includes"), span, error))
            return GeneralVars();
        if (!parse_optional(&vars.m_configs, scope->get_value("configs"), span, error))
            return GeneralVars();
        if (!parse_optional(&vars.m_data, scope->get_value("data"), span, error))
            return GeneralVars();
        if (!parse_optional(&vars.m_friend, scope->get_value("friend"), span, error))
            return GeneralVars();
        if (const Value* metadata = scope->get_value("metadata")) {
            if (!metadata->typeck(Value::Kind::Scope, error, span))
                return GeneralVars();
            vars.m_metadata = *metadata;
        }
        if (!parse_optional(&vars.m_output_extension, scope->get_value("output_extension"), span, error))
            return GeneralVars();
        if (!parse_optional(&vars.m_output_name, scope->get_value("output_name"), span, error))
            return GeneralVars();
        if (!parse_optional(&vars.m_public, scope->get_value("public"), span, error))
            return GeneralVars();
        if (!parse_optional(&vars.m_sources, scope->get_value("sources"), span, error))
            return GeneralVars();
        if (!parse_optional(&vars.m_visibility, scope->get_value("visibility"), span, error))
            return GeneralVars();

        return vars;
    }
};

std::unique_ptr<ConfigNode> ConfigNode::create(DependencyNode::Type type, std::string_view label, Scope* scope, Span span, Error* error) {
    std::unique_ptr<ConfigNode> node = std::make_unique<ConfigNode>(type, std::string(label), span);

    if (!parse_from_scope(&node->m_flags, scope, span, error))
        return nullptr;
    if (!parse_optional(&node->m_configs, scope->get_value("configs"), span, error))
        return nullptr;
    if (!parse_optional(&node->m_visibility, scope->get_value("visibility"), span, error))
        return nullptr;

    return node;
}

std::unique_ptr<ActionNode> ActionNode::create(DependencyNode::Type type, std::string_view label, Scope* scope, Span span, Error* error) {
    std::unique_ptr<ActionNode> node = std::make_unique<ActionNode>(type, std::string(label), span);

    if (!parse_optional(&node->m_args, scope->get_value("args"), span, error))
        return nullptr;
    if (!parse_optional(&node->m_bridge_header, scope->get_value("bridge_header"), span, error))
        return nullptr;
    if (!parse_optional(&node->m_depfile, scope->get_value("depfile"), span, error))
        return nullptr;
    if (!parse_optional(&node->m_framework_dirs, scope->get_value("framework_dirs"), span, error))
        return nullptr;
    if (!parse_optional(&node->m_mnemonic, scope->get_value("mnemonic"), span, error))
        return nullptr;
    if (!parse_optional(&node->m_module_deps, scope->get_value("module_deps"), span, error))
        return nullptr;
    if (!parse_optional(&node->m_module_name, scope->get_value("module_name"), span, error))
        return nullptr;
    if (!parse_required(&node->m_outputs, scope->get_value("outputs"), span, error, "Action has no outputs", "If you have no outputs, the build system cannot tell when your script needs to be run"))
        return nullptr;
    if (!parse_optional(&node->m_pool, scope->get_value("pool"), span, error))
        return nullptr;
    if (!parse_optional(&node->m_public_inputs, scope->get_value("public_inputs"), span, error))
        return nullptr;
    if (!parse_optional(&node->m_response_file_contents, scope->get_value("response_file_contents"), span, error))
        return nullptr;
    if (!parse_required(&node->m_script, scope->get_value("script"), span, error, "This target requires a 'script'"))
        return nullptr;
    if (!parse_optional(&node->m_sources, scope->get_value("sources"), span, error))
        return nullptr;

    if (!parse_from_scope(&node->m_flags, scope, span, error))
        return nullptr;
    if (!parse_from_scope(&node->m_deps, scope, span, error))
        return nullptr;
    if (!parse_from_scope(&node->m_dependent_configs, scope, span, error))
        return nullptr;
    if (!parse_from_scope(&node->m_general, scope, span, error))
        return nullptr;

    return node;
}

std::unique_ptr<CopyNode> CopyNode::create(DependencyNode::Type type, std::string_view label, Scope* scope, Span span, Error* error) {
    std::unique_ptr<CopyNode> node = std::make_unique<CopyNode>(type, std::string(label), span);

    if (!parse_required(&node->m_sources, scope->get_value("sources"), span, error, "Copy target has no sources"))
        return nullptr;
    if (!parse_required(&node->m_outputs, scope->get_value("outputs"), span, error, "Copy target has no outputs"))
        return nullptr;

    if (!parse_from_scope(&node->m_deps, scope, span, error))
        return nullptr;
    if (!parse_from_scope(&node->m_dependent_configs, scope, span, error))
        return nullptr;
    if (!parse_from_scope(&node->m_general, scope, span, error))
        return nullptr;

    return node;
}

std::unique_ptr<CTargetNode> CTargetNode::create(DependencyNode::Type type, std::string_view label, Scope* scope, Span span, Error* error) {
    std::unique_ptr<CTargetNode> node = std::make_unique<CTargetNode>(type, std::string(label), span);

    if (!parse_optional(&node->m_complete_static_lib, scope->get_value("complete_static_lib"), span, error))
        return nullptr;
    if (!parse_from_scope(&node->m_flags, scope, span, error))
        return nullptr;
    if (!parse_from_scope(&node->m_deps, scope, span, error))
        return nullptr;
    if (!parse_from_scope(&node->m_dependent_configs, scope, span, error))
        return nullptr;
    if (!parse_from_scope(&node->m_general, scope, span, error))
        return nullptr;

    return node;
}

std::unique_ptr<GeneratedFileNode> GeneratedFileNode::create(DependencyNode::Type type, std::string_view label, Scope* scope, Span span, Error* error) {
    std::unique_ptr<GeneratedFileNode> node = std::make_unique<GeneratedFileNode>(type, std::string(label), span);

    if (!parse_required(&node->m_outputs, scope->get_value("outputs"), span, error, "Generated file has no outputs"))
        return nullptr;

    const Value* contents = scope->get_value("contents");
    const Value* data_keys = scope->get_value("data_keys");
    if (contents == nullptr && data_keys == nullptr) {
        *error = Error(span,
                       "Generated file has no contents or data keys",
                       "Specify either 'contents' or 'data_keys'");
        return nullptr;
    }

    if (!parse_optional(&node->m_contents, contents, span, error))
        return nullptr;
    if (!parse_optional(&node->m_data_keys, data_keys, span, error))
        return nullptr;
    if (!parse_optional(&node->m_rebase, scope->get_value("rebase"), span, error))
        return nullptr;
    if (!parse_optional(&node->m_walk_keys, scope->get_value("walk_keys"), span, error))
        return nullptr;
    if (!parse_optional(&node->m_output_conversion, scope->get_value("output_conversion"), span, error))
        return nullptr;
    if (!parse_optional(&node->m_collect_validations_metadata, scope->get_value("collect_validations_metadata"), span, error))
        return nullptr;
    if (!parse_optional(&node->m_walk_deps, scope->get_value("walk_deps"), span, error))
        return nullptr;
    if (!parse_optional(&node->m_dep_keys, scope->get_value("dep_keys"), span, error))
        return nullptr;

    if (!parse_from_scope(&node->m_deps, scope, span, error))
        return nullptr;
    if (!parse_from_scope(&node->m_dependent_configs, scope, span, error))
        return nullptr;
    if (!parse_from_scope(&node->m_general, scope, span, error))
        return nullptr;

    return node;
}

std::unique_ptr<GroupNode> GroupNode::create(DependencyNode::Type type, std::string_view label, Scope* scope, Span span, Error* error) {
    std::unique_ptr<GroupNode> node = std::make_unique<GroupNode>(type, std::string(label), span);

    if (!parse_optional(&node->m_public_inputs, scope->get_value("public_inputs"), span, error))
        return nullptr;

    if (!parse_from_scope(&node->m_deps, scope, span, error))
        return nullptr;
    if (!parse_from_scope(&node->m_dependent_configs, scope, span, error))
        return nullptr;
    if (!parse_from_scope(&node->m_general, scope, span, error))
        return nullptr;
    
    return node;
}

std::unique_ptr<LoadableModuleNode> LoadableModuleNode::create(DependencyNode::Type type, std::string_view label, Scope* scope, Span span, Error* error) {
    std::unique_ptr<LoadableModuleNode> node = std::make_unique<LoadableModuleNode>(type, std::string(label), span);

    if (!parse_from_scope(&node->m_flags, scope, span, error))
        return nullptr;
    if (!parse_from_scope(&node->m_deps, scope, span, error))
        return nullptr;
    if (!parse_from_scope(&node->m_dependent_configs, scope, span, error))
        return nullptr;
    if (!parse_from_scope(&node->m_general, scope, span, error))
        return nullptr;

    return node;
}



std::unique_ptr<SourceSetNode> SourceSetNode::create(DependencyNode::Type type, std::string_view label, Scope* scope, Span span, Error* error) {
    std::unique_ptr<SourceSetNode> node = std::make_unique<SourceSetNode>(type, std::string(label), span);

    if (!parse_from_scope(&node->m_flags, scope, span, error))
        return nullptr;
    if (!parse_from_scope(&node->m_deps, scope, span, error))
        return nullptr;
    if (!parse_from_scope(&node->m_dependent_configs, scope, span, error))
        return nullptr;
    if (!parse_from_scope(&node->m_general, scope, span, error))
        return nullptr;

    return node;
}

}

