#include "gnarl/graph_resolution.h"

#include "gnarl/error.h"

namespace gnarl {
namespace {

bool supported_target_kind(TargetNode::Type type) {
    return type == TargetNode::SourceSet || type == TargetNode::StaticLibrary
        || type == TargetNode::Executable;
}

bool linkable_target_kind(TargetNode::Type type) {
    return type == TargetNode::SourceSet || type == TargetNode::StaticLibrary;
}

const char* edge_kind_name(ResolvedBuildGraph::TargetEdgeKind kind) {
    switch (kind) {
        case ResolvedBuildGraph::TargetEdgeKind::Deps:
            return "deps";
        case ResolvedBuildGraph::TargetEdgeKind::PublicDeps:
            return "public_deps";
        case ResolvedBuildGraph::TargetEdgeKind::DataDeps:
            return "data_deps";
    }
    return "";
}

}

std::optional<ResolvedBuildGraph> ResolvedBuildGraph::create(
    const std::vector<const TargetNode*>& targets,
    const std::vector<const ConfigNode*>& configs,
    Error* error) {
    ResolvedBuildGraph graph;
    graph.m_targets.reserve(targets.size());
    graph.m_configs.reserve(configs.size());

    for (const TargetNode* target : targets) {
        TargetEntry entry{.target = target, .dependencies = {}};
        auto append_edges = [&](const auto& pointers, TargetEdgeKind kind) {
            for (const auto& pointer : pointers) {
                DCHECK(pointer.initialized());
                entry.dependencies.push_back({
                    .target = pointer.ptr(),
                    .kind = kind,
                    .span = pointer.label().span(),
                });
            }
        };
        append_edges(target->deps().deps, TargetEdgeKind::Deps);
        append_edges(target->deps().public_deps, TargetEdgeKind::PublicDeps);
        append_edges(target->deps().data_deps, TargetEdgeKind::DataDeps);
        graph.m_targets.push_back(std::move(entry));
    }

    for (const ConfigNode* config : configs) {
        ConfigEntry entry{.config = config, .configs = {}};
        for (const auto& pointer : config->configs()) {
            DCHECK(pointer.initialized());
            entry.configs.push_back({
                .config = pointer.ptr(),
                .span = pointer.label().span(),
            });
        }
        graph.m_configs.push_back(std::move(entry));
    }

    if (!graph.validate_edges(error))
        return std::nullopt;
    return graph;
}

bool ResolvedBuildGraph::validate_edges(Error* error) const {
    for (const TargetEntry& entry : m_targets) {
        for (const TargetEdge& edge : entry.dependencies) {
            const bool link_edge = edge.kind == TargetEdgeKind::Deps
                || edge.kind == TargetEdgeKind::PublicDeps;
            if (link_edge && !linkable_target_kind(edge.target->type())) {
                *error = Error(
                    edge.span,
                    "Invalid " + std::string(edge_kind_name(edge.kind)) + " edge from '"
                        + entry.target->identity().canonical_label + "' to '"
                        + edge.target->identity().canonical_label + "'",
                    "deps and public_deps may reference only source_set or static_library targets");
                return false;
            }
        }
    }

    for (const TargetEntry& entry : m_targets) {
        if (!supported_target_kind(entry.target->type())) {
            *error = Error(entry.target->span(), "Unsupported target kind");
            return false;
        }
    }
    return true;
}

}
