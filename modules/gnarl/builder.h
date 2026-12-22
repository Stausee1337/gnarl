#ifndef GNARL_BUILDER_H_
#define GNARL_BUILDER_H_

#include <deque>
#include <variant>
#include <vector>

#include "gnarl/error.h"
#include "gnarl/scope.h"
#include "gnarl/label_pointer.h"
#include "gnarl/build_nodes.h"
#include "gnarl/effective_configs.h"
#include "gnarl/graph_resolution.h"

namespace gnarl {

class BuildRoot;
class Workspace;

class Builder final {
public:
    static std::optional<Builder> initialize(Error* error);

    void resolve_node_tree(PathView root, Error* error);

    // Builder and returned nodes borrow the Workspace; keep it alive while using
    // these APIs or their results. Results are ordered by canonical label.
    std::vector<const TargetNode*> target_nodes() const;
    std::vector<const ConfigNode*> config_nodes() const;
    const ResolvedBuildGraph* graph() const {
        return m_graph ? &*m_graph : nullptr;
    }
    const EffectiveConfigPlan* effective_configs() const {
        return m_effective_configs ? &*m_effective_configs : nullptr;
    }
    const Workspace& workspace() const { return *m_workspace; }

private:
    using DeferredLabelPointer = std::variant<
        LabelPointer<ConfigNode>*,
        LabelPointer<TargetNode>*>;

    Builder(
        Workspace* workspace,
        std::unique_ptr<SourceFile> dotfile_file,
        std::unique_ptr<BaseNode> dotfile_body)
        : m_dotfile_file(std::move(dotfile_file)),
          m_dotfile_body(std::move(dotfile_body)),
          m_workspace(workspace)
    {}


    template<typename T>
    bool resolve_pointer(LabelPointer<T>& pointer, BuildRoot& root, Error* error);
    template<typename T>
    bool resolve_or_defer(
        LabelPointer<T>& pointer,
        BuildRoot& root,
        std::deque<DeferredLabelPointer>& deferred,
        Error* error);
    bool resolve_config(
        ConfigNode* node,
        BuildRoot& root,
        std::deque<DeferredLabelPointer>& deferred,
        Error* error);
    bool resolve_target(
        TargetNode* node,
        BuildRoot& root,
        std::deque<DeferredLabelPointer>& deferred,
        Error* error);

    std::unique_ptr<SourceFile> m_dotfile_file;
    std::unique_ptr<BaseNode> m_dotfile_body;
    Workspace* m_workspace;
    std::optional<ResolvedBuildGraph> m_graph;
    std::optional<EffectiveConfigPlan> m_effective_configs;
};

}

#endif // GNARL_BUILDER_H_
