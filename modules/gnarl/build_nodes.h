#ifndef GNARL_BUILD_NODE_H_
#define GNARL_BUILD_NODE_H_

#include <memory>
#include <string>

#include "gnarl/conversions.h"
#include "gnarl/error.h"
#include "gnarl/lexer.h"
#include "gnarl/label_pointer.h"
#include "gnarl/logical_path.h"
#include "gnarl/scope.h"

namespace gnarl {

class ConfigNode;
class TargetNode;

struct NodeIdentity final {
    static constexpr std::string_view kMvpToolchain = "mvp";

    Path build_root;
    std::string name;
    std::string toolchain = std::string(kMvpToolchain);
    std::string canonical_label;
};

struct DeclaredPath final {
    Path path;
    Span span;
};

struct DeclaredVariable final {
    std::string name;
    Span span;
};

class DependencyNode {
public:
    virtual ~DependencyNode() = default;

    virtual ConfigNode* as_config_node();
    virtual TargetNode* as_target_node();

    const std::string& label() const { return m_label; }
    const NodeIdentity& identity() const { return m_identity; }
    const Span& span() const { return m_span; }

protected:
    DependencyNode(std::string label, Path build_root, Span span)
        : m_label(std::move(label)),
          m_span(span)
    {
        m_identity.build_root = std::move(build_root);
        m_identity.name = m_label;
        m_identity.canonical_label = std::string(m_identity.build_root.string())
            + ":" + m_label;
        if (m_identity.build_root.string() == "//")
            m_identity.canonical_label = "//:" + m_label;
    }

private:
    std::string m_label;
    NodeIdentity m_identity;
    Span m_span;
};

struct CommonFlags final {
    std::vector<std::string> asmflags;
    std::vector<std::string> cflags;
    std::vector<std::string> cflags_c;
    std::vector<std::string> cflags_cc;
    std::vector<std::string> cflags_objc;
    std::vector<std::string> cflags_objcc;
    std::vector<std::string> defines;
    std::vector<std::string> include_dirs;
    std::vector<DeclaredPath> resolved_include_dirs;
    std::vector<std::string> inputs;
    std::vector<std::string> ldflags;
    std::vector<std::string> lib_dirs;
    std::vector<DeclaredPath> resolved_lib_dirs;
    std::vector<std::string> libs;
    std::vector<std::string> precompiled_header;
    std::vector<std::string> precompiled_source;
    bool testonly = false;
};

struct CommonDeps final {
    std::vector<std::string> assert_no_deps;
    UniqueLabelList<TargetNode> data_deps;
    UniqueLabelList<TargetNode> deps;
    UniqueLabelList<TargetNode> public_deps;
    std::vector<std::string> runtime_deps;
    std::string write_runtime_deps;
};

struct DependentConfigs final {
    UniqueLabelList<ConfigNode> all_dependent_configs;
    UniqueLabelList<ConfigNode> public_configs;
};

struct GeneralVars final {
    bool check_includes = false;
    UniqueLabelList<ConfigNode> configs;
    std::vector<std::string> data;
    std::vector<std::string> friend_;
    std::vector<std::string> inputs;
    Value metadata;
    std::string output_extension;
    std::string output_name;
    std::vector<std::string> public_;
    std::vector<std::string> sources;
    std::vector<DeclaredPath> resolved_sources;
    std::vector<std::string> visibility;
};

struct ActionVars final {
    std::vector<std::string> args;
    std::vector<std::string> bridge_header;
    std::string depfile;
    std::vector<std::string> framework_dirs;
    std::string mnemonic;
    std::vector<std::string> module_deps;
    std::string module_name;
    std::vector<std::string> outputs;
    std::vector<std::string> pool;
    std::vector<std::string> public_inputs;
    std::vector<std::string> response_file_contents;
    std::string script;
    std::vector<std::string> sources;
};

struct CopyVars final {
    std::vector<std::string> outputs;
    std::vector<std::string> sources;
};

struct BinaryVars final {
    bool complete_static_lib = false;
};

struct GeneratedFileVars final {
    std::string contents;
    std::vector<std::string> data_keys;
    bool rebase = false;
    std::vector<std::string> walk_keys;
    std::string output_conversion;
    std::vector<std::string> outputs;
    bool collect_validations_metadata = false;
    UniqueLabelList<TargetNode> walk_deps;
    std::vector<std::string> dep_keys;
};

struct GroupVars final {
    std::vector<std::string> public_inputs;
};

class ConfigNode final : public DependencyNode {
public:
    ConfigNode(std::string label, Path build_root, Span span)
        : DependencyNode(std::move(label), std::move(build_root), span)
    {}

    ConfigNode* as_config_node() override;

    const CommonFlags& flags() const { return m_flags; }
    CommonFlags& flags() { return m_flags; }

    const std::vector<DeclaredVariable>& declared_variables() const {
        return m_declared_variables;
    }

    const UniqueLabelList<ConfigNode>& configs() const { return m_configs; }
    UniqueLabelList<ConfigNode>& configs() { return m_configs; }

    const std::vector<std::string>& visibility() const { return m_visibility; }
    std::vector<std::string>& visibility() { return m_visibility; }

private:
    friend std::unique_ptr<ConfigNode> parse_config_node(
        std::string_view label,
        Scope* scope,
        Span origin,
        Error* error);

    CommonFlags m_flags;
    UniqueLabelList<ConfigNode> m_configs;
    std::vector<std::string> m_visibility;
    std::vector<DeclaredVariable> m_declared_variables;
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

    TargetNode(Type type, std::string label, Path build_root, Span span)
        : DependencyNode(std::move(label), std::move(build_root), span),
          m_type(type)
    {}

    TargetNode* as_target_node() override;

    Type type() const { return m_type; }

    const ActionVars& action() const { return m_action; }
    ActionVars& action() { return m_action; }

    const CopyVars& copy() const { return m_copy; }
    CopyVars& copy() { return m_copy; }

    const BinaryVars& binary() const { return m_binary; }
    BinaryVars& binary() { return m_binary; }

    const GeneratedFileVars& generated_file() const { return m_generated_file; }
    GeneratedFileVars& generated_file() { return m_generated_file; }

    const GroupVars& group() const { return m_group; }
    GroupVars& group() { return m_group; }

    const CommonFlags& flags() const { return m_flags; }
    CommonFlags& flags() { return m_flags; }

    const std::vector<DeclaredVariable>& declared_variables() const {
        return m_declared_variables;
    }

    const CommonDeps& deps() const { return m_deps; }
    CommonDeps& deps() { return m_deps; }

    const DependentConfigs& dependent_configs() const { return m_dependent_configs; }
    DependentConfigs& dependent_configs() { return m_dependent_configs; }

    const GeneralVars& general() const { return m_general; }
    GeneralVars& general() { return m_general; }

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
    std::vector<DeclaredVariable> m_declared_variables;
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
