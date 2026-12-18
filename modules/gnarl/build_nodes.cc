#include "gnarl/build_nodes.h"

namespace gnarl {

template <typename T>
struct ValueParsingTraits;

template <typename T>
struct ScopeParsingTraits;

template<typename T>
bool parse_optional(T* out, const Value* value, Span origin, Error* error) {
    if (value == nullptr)
        return true;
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
    static bool parse(Value value, Span, Error* error) {
        if (!value.typeck(Value::Kind::Boolean, error))
            return false;
        return value.as_boolean();
    }
};

template<>
struct ValueParsingTraits<std::string> {
    static std::string parse(Value value, Span, Error* error) {
        if (!value.typeck(Value::Kind::String, error))
            return {};
        return value.as_string();
    }
};

template <typename T>
struct ValueParsingTraits<LabelPointer<T>> {
    static LabelPointer<T> parse(Value value, Span, Error* error) {
        if (!value.typeck(Value::Kind::String, error))
            return {};
        return {};
    }
};

template <typename T>
struct ValueParsingTraits<std::vector<T>> {
    static std::vector<T> parse(Value value, Span origin, Error* error) {
        std::vector<T> result;

        if (!value.typeck(Value::Kind::List, error))
            return result;

        for (const auto& item : value.as_list()) {
            result.push_back(ValueParsingTraits<T>::parse(item, origin, error));
            if (error->has_error())
                return {};
        }

        return result;
    }
};

template<>
struct ScopeParsingTraits<CommonFlags> {
    static CommonFlags parse(Scope* scope, Span origin, Error* error) {
        CommonFlags flags;

        if (!parse_optional(&flags.asmflags, scope->get_value("asmflags"), origin, error))
            return {};
        if (!parse_optional(&flags.cflags, scope->get_value("cflags"), origin, error))
            return {};
        if (!parse_optional(&flags.cflags_c, scope->get_value("cflags_c"), origin, error))
            return {};
        if (!parse_optional(&flags.cflags_cc, scope->get_value("cflags_cc"), origin, error))
            return {};
        if (!parse_optional(&flags.cflags_objc, scope->get_value("cflags_objc"), origin, error))
            return {};
        if (!parse_optional(&flags.cflags_objcc, scope->get_value("cflags_objcc"), origin, error))
            return {};
        if (!parse_optional(&flags.defines, scope->get_value("defines"), origin, error))
            return {};
        if (!parse_optional(&flags.include_dirs, scope->get_value("include_dirs"), origin, error))
            return {};
        if (!parse_optional(&flags.inputs, scope->get_value("inputs"), origin, error))
            return {};
        if (!parse_optional(&flags.ldflags, scope->get_value("ldflags"), origin, error))
            return {};
        if (!parse_optional(&flags.lib_dirs, scope->get_value("lib_dirs"), origin, error))
            return {};
        if (!parse_optional(&flags.libs, scope->get_value("libs"), origin, error))
            return {};
        if (!parse_optional(&flags.precompiled_header, scope->get_value("precompiled_header"), origin, error))
            return {};
        if (!parse_optional(&flags.precompiled_source, scope->get_value("precompiled_source"), origin, error))
            return {};
        if (!parse_optional(&flags.testonly, scope->get_value("testonly"), origin, error))
            return {};

        return flags;
    }
};

template<>
struct ScopeParsingTraits<CommonDeps> {
    static CommonDeps parse(Scope* scope, Span origin, Error* error) {
        CommonDeps deps;

        if (!parse_optional(&deps.assert_no_deps, scope->get_value("assert_no_deps"), origin, error))
            return {};
        if (!parse_optional(&deps.data_deps, scope->get_value("data_deps"), origin, error))
            return {};
        if (!parse_optional(&deps.deps, scope->get_value("deps"), origin, error))
            return {};
        if (!parse_optional(&deps.public_deps, scope->get_value("public_deps"), origin, error))
            return {};
        if (!parse_optional(&deps.runtime_deps, scope->get_value("runtime_deps"), origin, error))
            return {};
        if (!parse_optional(&deps.write_runtime_deps, scope->get_value("write_runtime_deps"), origin, error))
            return {};

        return deps;
    }
};

template<>
struct ScopeParsingTraits<DependentConfigs> {
    static DependentConfigs parse(Scope* scope, Span origin, Error* error) {
        DependentConfigs configs;

        if (!parse_optional(&configs.all_dependent_configs, scope->get_value("all_dependent_configs"), origin, error))
            return {};
        if (!parse_optional(&configs.public_configs, scope->get_value("public_configs"), origin, error))
            return {};

        return configs;
    }
};

template<>
struct ScopeParsingTraits<GeneralVars> {
    static GeneralVars parse(Scope* scope, Span origin, Error* error) {
        GeneralVars vars;

        if (!parse_optional(&vars.check_includes, scope->get_value("check_includes"), origin, error))
            return {};
        if (!parse_optional(&vars.configs, scope->get_value("configs"), origin, error))
            return {};
        if (!parse_optional(&vars.data, scope->get_value("data"), origin, error))
            return {};
        if (!parse_optional(&vars.friend_, scope->get_value("friend"), origin, error))
            return {};
        if (!parse_optional(&vars.inputs, scope->get_value("inputs"), origin, error))
            return {};
        if (const Value* metadata = scope->get_value("metadata")) {
            if (!metadata->typeck(Value::Kind::Scope, error, origin))
                return {};
            vars.metadata = *metadata;
        }
        if (!parse_optional(&vars.output_extension, scope->get_value("output_extension"), origin, error))
            return {};
        if (!parse_optional(&vars.output_name, scope->get_value("output_name"), origin, error))
            return {};
        if (!parse_optional(&vars.public_, scope->get_value("public"), origin, error))
            return {};
        if (!parse_optional(&vars.sources, scope->get_value("sources"), origin, error))
            return {};
        if (!parse_optional(&vars.visibility, scope->get_value("visibility"), origin, error))
            return {};

        return vars;
    }
};

template<>
struct ScopeParsingTraits<ActionVars> {
    static ActionVars parse(Scope* scope, Span origin, Error* error) {
        ActionVars vars;

        if (!parse_optional(&vars.args, scope->get_value("args"), origin, error))
            return {};
        if (!parse_optional(&vars.bridge_header, scope->get_value("bridge_header"), origin, error))
            return {};
        if (!parse_optional(&vars.depfile, scope->get_value("depfile"), origin, error))
            return {};
        if (!parse_optional(&vars.framework_dirs, scope->get_value("framework_dirs"), origin, error))
            return {};
        if (!parse_optional(&vars.mnemonic, scope->get_value("mnemonic"), origin, error))
            return {};
        if (!parse_optional(&vars.module_deps, scope->get_value("module_deps"), origin, error))
            return {};
        if (!parse_optional(&vars.module_name, scope->get_value("module_name"), origin, error))
            return {};
        if (!parse_optional(&vars.outputs, scope->get_value("outputs"), origin, error))
            return {};
        if (!parse_optional(&vars.pool, scope->get_value("pool"), origin, error))
            return {};
        if (!parse_optional(&vars.public_inputs, scope->get_value("public_inputs"), origin, error))
            return {};
        if (!parse_optional(&vars.response_file_contents, scope->get_value("response_file_contents"), origin, error))
            return {};
        if (!parse_optional(&vars.script, scope->get_value("script"), origin, error))
            return {};
        if (!parse_optional(&vars.sources, scope->get_value("sources"), origin, error))
            return {};

        return vars;
    }
};

template<>
struct ScopeParsingTraits<CopyVars> {
    static CopyVars parse(Scope* scope, Span origin, Error* error) {
        CopyVars vars;

        if (!parse_optional(&vars.outputs, scope->get_value("outputs"), origin, error))
            return {};
        if (!parse_optional(&vars.sources, scope->get_value("sources"), origin, error))
            return {};

        return vars;
    }
};

template<>
struct ScopeParsingTraits<BinaryVars> {
    static BinaryVars parse(Scope* scope, Span origin, Error* error) {
        BinaryVars vars;

        if (!parse_optional(&vars.complete_static_lib,
                            scope->get_value("complete_static_lib"),
                            origin,
                            error))
            return {};

        return vars;
    }
};

template<>
struct ScopeParsingTraits<GeneratedFileVars> {
    static GeneratedFileVars parse(Scope* scope, Span origin, Error* error) {
        GeneratedFileVars vars;

        if (!parse_optional(&vars.contents, scope->get_value("contents"), origin, error))
            return {};
        if (!parse_optional(&vars.data_keys, scope->get_value("data_keys"), origin, error))
            return {};
        if (!parse_optional(&vars.dep_keys, scope->get_value("dep_keys"), origin, error))
            return {};
        if (!parse_optional(&vars.output_conversion,
                            scope->get_value("output_conversion"),
                            origin,
                            error))
            return {};
        if (!parse_optional(&vars.outputs, scope->get_value("outputs"), origin, error))
            return {};
        if (!parse_optional(&vars.rebase, scope->get_value("rebase"), origin, error))
            return {};
        if (!parse_optional(&vars.walk_deps, scope->get_value("walk_deps"), origin, error))
            return {};
        if (!parse_optional(&vars.walk_keys, scope->get_value("walk_keys"), origin, error))
            return {};
        if (!parse_optional(&vars.collect_validations_metadata,
                            scope->get_value("collect_validations_metadata"),
                            origin,
                            error))
            return {};

        return vars;
    }
};

template<>
struct ScopeParsingTraits<GroupVars> {
    static GroupVars parse(Scope* scope, Span origin, Error* error) {
        GroupVars vars;

        if (!parse_optional(&vars.public_inputs, scope->get_value("public_inputs"), origin, error))
            return {};

        return vars;
    }
};

std::unique_ptr<ConfigNode> parse_config_node(
    std::string_view label,
    Scope* scope,
    Span origin,
    Error* error) {
    auto node = std::make_unique<ConfigNode>(std::string(label), origin);

    if (!parse_from_scope(&node->m_flags, scope, origin, error))
        return nullptr;
    if (!parse_optional(&node->m_configs, scope->get_value("configs"), origin, error))
        return nullptr;
    if (!parse_optional(&node->m_visibility, scope->get_value("visibility"), origin, error))
        return nullptr;

    return node;
}

std::unique_ptr<TargetNode> parse_target_node(
    TargetNode::Type type,
    std::string_view label,
    Scope* scope,
    Span origin,
    Error* error) {
    auto node = std::make_unique<TargetNode>(type, std::string(label), origin);

    if (!parse_from_scope(&node->m_deps, scope, origin, error))
        return nullptr;
    if (!parse_from_scope(&node->m_dependent_configs, scope, origin, error))
        return nullptr;
    if (!parse_from_scope(&node->m_general, scope, origin, error))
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

    return node;
}

}
