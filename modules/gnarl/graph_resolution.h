#ifndef GNARL_GRAPH_RESOLUTION_H_
#define GNARL_GRAPH_RESOLUTION_H_

#include <optional>
#include <vector>

#include "gnarl/build_nodes.h"

namespace gnarl {

class ResolvedBuildGraph final {
public:
    enum class TargetEdgeKind {
        Deps,
        PublicDeps,
        DataDeps,
    };

    struct TargetEdge final {
        const TargetNode* target;
        TargetEdgeKind kind;
        Span span;
    };

    enum class TargetConfigEdgeKind {
        Configs,
        PublicConfigs,
        AllDependentConfigs,
    };

    struct TargetConfigEdge final {
        const ConfigNode* config;
        TargetConfigEdgeKind kind;
        Span span;
    };

    struct TargetEntry final {
        const TargetNode* target;
        std::vector<TargetEdge> dependencies;
        std::vector<TargetConfigEdge> configs;
    };

    struct ConfigEdge final {
        const ConfigNode* config;
        Span span;
    };

    struct ConfigEntry final {
        const ConfigNode* config;
        std::vector<ConfigEdge> configs;
    };

    static std::optional<ResolvedBuildGraph> create(
        const std::vector<const TargetNode*>& targets,
        const std::vector<const ConfigNode*>& configs,
        Error* error);

    const std::vector<TargetEntry>& targets() const { return m_targets; }
    const std::vector<ConfigEntry>& configs() const { return m_configs; }

private:
    bool validate_edges(Error* error) const;
    bool validate_target_cycles(Error* error) const;
    bool validate_config_cycles(Error* error) const;

    std::vector<TargetEntry> m_targets;
    std::vector<ConfigEntry> m_configs;
};

}

#endif // GNARL_GRAPH_RESOLUTION_H_
