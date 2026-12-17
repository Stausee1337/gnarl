#ifndef GNARL_BUILD_NODE_H_
#define GNARL_BUILD_NODE_H_

#include <memory>
#include <string>

#include "gnarl/error.h"
#include "gnarl/lexer.h"
#include "gnarl/scope.h"

namespace gnarl {

class DependencyNode {
public:
    virtual ~DependencyNode() = default;

    const std::string& label() const { return m_label; }
    const Span& span() const { return m_span; }

protected:
    DependencyNode(std::string label, Span span)
        : m_label(std::move(label)),
          m_span(span)
    {}

private:
    std::string m_label;
    Span m_span;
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
    bool m_testonly = false;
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
    bool m_check_includes = false;
    std::vector<Spanned<std::string>> m_configs;
    std::vector<Spanned<std::string>> m_data;
    std::vector<Spanned<std::string>> m_friend;
    std::vector<Spanned<std::string>> m_inputs;
    Value m_metadata;
    Spanned<std::string> m_output_extension = Spanned(std::string());
    Spanned<std::string> m_output_name = Spanned(std::string());
    std::vector<Spanned<std::string>> m_public;
    std::vector<Spanned<std::string>> m_sources;
    std::vector<Spanned<std::string>> m_visibility;
};

struct ActionVars {
    std::vector<Spanned<std::string>> args;
    std::vector<Spanned<std::string>> bridge_header;
    Spanned<std::string> depfile = Spanned(std::string());
    std::vector<Spanned<std::string>> framework_dirs;
    Spanned<std::string> mnemonic = Spanned(std::string());
    std::vector<Spanned<std::string>> module_deps;
    Spanned<std::string> module_name = Spanned(std::string());
    std::vector<Spanned<std::string>> outputs;
    std::vector<Spanned<std::string>> pool;
    std::vector<Spanned<std::string>> public_inputs;
    std::vector<Spanned<std::string>> response_file_contents;
    Spanned<std::string> script = Spanned(std::string());
    std::vector<Spanned<std::string>> sources;
};

struct CopyVars {
    std::vector<Spanned<std::string>> outputs;
    std::vector<Spanned<std::string>> sources;
};

struct BinaryVars {
    bool complete_static_lib = false;
};

struct GeneratedFileVars {
    Spanned<std::string> contents = Spanned(std::string());
    std::vector<Spanned<std::string>> data_keys;
    bool rebase = false;
    std::vector<Spanned<std::string>> walk_keys;
    Spanned<std::string> output_conversion = Spanned(std::string());
    std::vector<Spanned<std::string>> outputs;
    bool collect_validations_metadata = false;
    std::vector<Spanned<std::string>> walk_deps;
    std::vector<Spanned<std::string>> dep_keys;
};

struct GroupVars {
    std::vector<Spanned<std::string>> public_inputs;
};

class ConfigNode final : public DependencyNode {
public:
    ConfigNode(std::string label, Span span)
        : DependencyNode(std::move(label), span)
    {}

private:
    friend std::unique_ptr<ConfigNode> parse_config_node(
        std::string_view label,
        Scope* scope,
        Span origin,
        Error* error);

    CommonFlags m_flags;
    std::vector<Spanned<std::string>> m_configs;
    std::vector<Spanned<std::string>> m_visibility;
};

class TargetNode final : public DependencyNode {
public:
    enum Type : uint8_t {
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

    TargetNode(Type type, std::string label, Span span)
        : DependencyNode(std::move(label), span),
          m_type(type)
    {}

    Type type() const { return m_type; }

private:
    friend std::unique_ptr<TargetNode> parse_target_node(
        TargetNode::Type type,
        std::string_view label,
        Scope* scope,
        Span origin,
        Error* error);

    Type m_type;

    ActionVars m_action;
    CopyVars m_copy;
    BinaryVars m_binary;
    GeneratedFileVars m_generated_file;
    GroupVars m_group;

    CommonFlags m_flags;
    CommonDeps m_deps;
    DependentConfigs m_dependent_configs;
    GeneralVars m_general;
};

std::unique_ptr<ConfigNode> parse_config_node(
    std::string_view label,
    Scope* scope,
    Span origin,
    Error* error);

std::unique_ptr<TargetNode> parse_target_node(
    TargetNode::Type type,
    std::string_view label,
    Scope* scope,
    Span origin,
    Error* error);

}

#endif // GNARL_BUILD_NODE_H_
