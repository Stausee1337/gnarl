
#ifndef GNARL_BUILD_NODE_H_
#define GNARL_BUILD_NODE_H_

#include <string>
#include <memory>
#include <type_traits>
#include "gnarl/lexer.h"
#include "gnarl/scope.h"
#include "gnarl/error.h"

namespace gnarl {

class DependencyNode {
public:
    enum Type : uint8_t {
        Config,

        Action,
        ActionForeach,
        Copy,
        Executable,
        GeneratedFile,
        Group,
        LoadableModule,
        SharedLibrary,
        SourceSet,
        StaticLibrary,

    };

protected:
    DependencyNode(Type type, std::string label, Span span) 
        : m_type(type),
        m_label(label),
        m_span(span)
    {}

    Type m_type;
    std::string m_label;
    Span m_span;
};

class BuildRoot final {
public:
    template<typename T>
    requires std::is_base_of_v<DependencyNode, T>
    void add_node(DependencyNode::Type type, std::string_view label, Scope* scope, Span origin, Error* error) {
        std::unique_ptr<T> node = T::create(type, label, scope, origin, error);
        if (error->has_error())
            return;
        m_nodes.push_back(std::move(node));
    }


private:
    std::vector<std::unique_ptr<DependencyNode>> m_nodes;
};

struct CommonFlags {
    std::vector<Spanned<std::string>> m_asmflags;
    std::vector<Spanned<std::string>> m_cflags;
    std::vector<Spanned<std::string>> m_cflags_c;
    std::vector<Spanned<std::string>> m_cflags_cc;
    std::vector<Spanned<std::string>> m_cflags_objc;
    std::vector<Spanned<std::string>> m_cflags_objcc;
    std::vector<Spanned<std::string>> m_defines;
    std::vector<Spanned<std::string>> m_include_dirs;
    std::vector<Spanned<std::string>> m_inputs;
    std::vector<Spanned<std::string>> m_ldflags;
    std::vector<Spanned<std::string>> m_lib_dirs;
    std::vector<Spanned<std::string>> m_libs;
    std::vector<Spanned<std::string>> m_precompiled_header;
    std::vector<Spanned<std::string>> m_precompiled_source;
    bool m_testonly;
};

struct CommonDeps {
    std::vector<Spanned<std::string>> m_assert_no_deps;
    std::vector<Spanned<std::string>> m_data_deps;
    std::vector<Spanned<std::string>> m_deps;
    std::vector<Spanned<std::string>> m_public_deps;
    std::vector<Spanned<std::string>> m_runtime_deps;
    std::vector<Spanned<std::string>> m_write_runtime_deps;
};

struct DependentConfigs {
    std::vector<Spanned<std::string>> m_all_dependent_configs;
    std::vector<Spanned<std::string>> m_public_configs;
};

struct GeneralVars {
    bool m_check_includes;
    std::vector<Spanned<std::string>> m_configs;
    std::vector<Spanned<std::string>> m_data;
    std::vector<Spanned<std::string>> m_friend;
    std::vector<Spanned<std::string>> m_inputs;
    std::vector<Spanned<std::string>> m_metadata; 
    std::vector<Spanned<std::string>> m_output_extension;
    std::vector<Spanned<std::string>> m_output_name;
    std::vector<Spanned<std::string>> m_public;
    std::vector<Spanned<std::string>> m_sources;
    std::vector<Spanned<std::string>> m_visibility;
};

class ConfigNode final : public DependencyNode {
public:
    static std::unique_ptr<ConfigNode> create(DependencyNode::Type type, std::string_view label, Scope* scope, Span origin, Error* error);

    ConfigNode(DependencyNode::Type type, std::string label, Span span)
        : DependencyNode(type, std::move(label), span)
    {}

private:
    CommonFlags m_flags;
    std::vector<Spanned<std::string>> m_visibility;
};

class ActionNode final : public DependencyNode {
public:
    static std::unique_ptr<ActionNode> create(DependencyNode::Type type, std::string_view label, Scope* scope, Span origin, Error* error);

    ActionNode(DependencyNode::Type type, std::string label, Span span)
        : DependencyNode(type, std::move(label), span)
    {}


private:
    std::vector<Spanned<std::string>> m_args;
    std::vector<Spanned<std::string>> m_bridge_header;
    Spanned<std::string> m_depfile = Spanned(std::string());
    std::vector<Spanned<std::string>> m_framework_dirs;
    Spanned<std::string> m_mnemonic = Spanned(std::string());
    std::vector<Spanned<std::string>> m_module_deps;
    Spanned<std::string> m_module_name = Spanned(std::string());
    std::vector<Spanned<std::string>> m_outputs;
    std::vector<Spanned<std::string>> m_pool;
    std::vector<Spanned<std::string>> m_public_inputs;
    std::vector<Spanned<std::string>> m_response_file_contents;
    Spanned<std::string> m_script = Spanned(std::string());
    std::vector<Spanned<std::string>> m_sources;

    CommonFlags m_flags;
    CommonDeps  m_deps;
    DependentConfigs m_dependent_configs;
    GeneralVars m_general;
};

class CopyNode final : public DependencyNode {
public:
    static std::unique_ptr<CopyNode> create(DependencyNode::Type type, std::string_view label, Scope* scope, Span origin, Error* error);

    CopyNode(DependencyNode::Type type, std::string label, Span span)
        : DependencyNode(type, std::move(label), span)
    {}
};


class CTargetNode final : public DependencyNode {
public:
    static std::unique_ptr<CTargetNode> create(DependencyNode::Type type, std::string_view label, Scope* scope, Span origin, Error* error);

    CTargetNode(DependencyNode::Type type, std::string label, Span span)
        : DependencyNode(type, std::move(label), span)
    {}

private:
    CommonFlags m_flags;
    CommonDeps  m_deps;
    DependentConfigs m_dependent_configs;
    GeneralVars m_general;
};

class GeneratedFileNode final : public DependencyNode {
public:
    static std::unique_ptr<GeneratedFileNode> create(DependencyNode::Type type, std::string_view label, Scope* scope, Span origin, Error* error);

    GeneratedFileNode(DependencyNode::Type type, std::string label, Span span)
        : DependencyNode(type, std::move(label), span)
    {}
};

class GroupNode final : public DependencyNode {
public:
    static std::unique_ptr<GroupNode> create(DependencyNode::Type type, std::string_view label, Scope* scope, Span origin, Error* error);

    GroupNode(DependencyNode::Type type, std::string label, Span span)
        : DependencyNode(type, std::move(label), span)
    {}

private:

    std::vector<Spanned<std::string>> m_public_inputs;
    CommonDeps m_deps;
    DependentConfigs m_dependent_configs;
    GeneralVars m_general;
};

class LoadableModuleNode final : public DependencyNode {
public:
    static std::unique_ptr<LoadableModuleNode> create(DependencyNode::Type type, std::string_view label, Scope* scope, Span origin, Error* error);

    LoadableModuleNode(DependencyNode::Type type, std::string label, Span span)
        : DependencyNode(type, std::move(label), span)
    {}
};

class SourceSetNode final : public DependencyNode {
public:
    static std::unique_ptr<SourceSetNode> create(DependencyNode::Type type, std::string_view label, Scope* scope, Span origin, Error* error);

    SourceSetNode(DependencyNode::Type type, std::string label, Span span)
        : DependencyNode(type, std::move(label), span)
    {}

private:
    CommonFlags m_flags;
    CommonDeps  m_deps;
    DependentConfigs m_dependent_configs;
    GeneralVars m_general;
};

}

#endif // GNARL_BUILD_NODE_H_
