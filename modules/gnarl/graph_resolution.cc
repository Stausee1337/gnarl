#include "gnarl/graph_resolution.h"

#include <algorithm>
#include <string>
#include <unordered_map>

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

struct TargetCycleWalker final {
    explicit TargetCycleWalker(const std::vector<ResolvedBuildGraph::TargetEntry>& entries)
        : entries(entries), states(entries.size(), 0) {
        for (size_t i = 0; i < entries.size(); ++i)
            indexes.emplace(entries[i].target, i);
    }

    bool run(Error* error) {
        for (size_t i = 0; i < entries.size(); ++i) {
            if (states[i] == 0 && !visit(i, error))
                return false;
        }
        return true;
    }

private:
    bool visit(size_t index, Error* error) {
        states[index] = 1;
        path.push_back(index);

        for (const auto& edge : entries[index].dependencies) {
            size_t destination = indexes.at(edge.target);
            if (states[destination] == 0) {
                path_edges.push_back(&edge);
                bool result = visit(destination, error);
                path_edges.pop_back();
                if (!result)
                    return false;
            } else if (states[destination] == 1) {
                return report_cycle(destination, edge, error);
            }
        }

        path.pop_back();
        states[index] = 2;
        return true;
    }

    bool report_cycle(
        size_t destination,
        const ResolvedBuildGraph::TargetEdge& closing_edge,
        Error* error) const {
        auto cycle_begin = std::find(path.begin(), path.end(), destination);
        size_t offset = static_cast<size_t>(cycle_begin - path.begin());
        std::string message = "Target dependency cycle: ";
        std::vector<const Span*> spans;
        for (size_t i = offset; i < path.size(); ++i) {
            if (i != offset)
                message += " -> ";
            message += entries[path[i]].target->identity().canonical_label;
            if (i < path_edges.size())
                spans.push_back(&path_edges[i]->span);
        }
        message += " -> " + entries[destination].target->identity().canonical_label;
        spans.push_back(&closing_edge.span);

        *error = Error(
            *spans.front(),
            std::move(message),
            "The dependency labels below form the cycle");
        for (size_t i = 1; i < spans.size(); ++i)
            error->append_span(*spans[i]);
        return false;
    }

    const std::vector<ResolvedBuildGraph::TargetEntry>& entries;
    std::unordered_map<const TargetNode*, size_t> indexes;
    std::vector<uint8_t> states;
    std::vector<size_t> path;
    std::vector<const ResolvedBuildGraph::TargetEdge*> path_edges;
};

struct ConfigCycleWalker final {
    explicit ConfigCycleWalker(const std::vector<ResolvedBuildGraph::ConfigEntry>& entries)
        : entries(entries), states(entries.size(), 0) {
        for (size_t i = 0; i < entries.size(); ++i)
            indexes.emplace(entries[i].config, i);
    }

    bool run(Error* error) {
        for (size_t i = 0; i < entries.size(); ++i) {
            if (states[i] == 0 && !visit(i, error))
                return false;
        }
        return true;
    }

private:
    bool visit(size_t index, Error* error) {
        states[index] = 1;
        path.push_back(index);

        for (const auto& edge : entries[index].configs) {
            size_t destination = indexes.at(edge.config);
            if (states[destination] == 0) {
                path_edges.push_back(&edge);
                bool result = visit(destination, error);
                path_edges.pop_back();
                if (!result)
                    return false;
            } else if (states[destination] == 1) {
                return report_cycle(destination, edge, error);
            }
        }

        path.pop_back();
        states[index] = 2;
        return true;
    }

    bool report_cycle(
        size_t destination,
        const ResolvedBuildGraph::ConfigEdge& closing_edge,
        Error* error) const {
        auto cycle_begin = std::find(path.begin(), path.end(), destination);
        size_t offset = static_cast<size_t>(cycle_begin - path.begin());
        std::string message = "Config composition cycle: ";
        std::vector<const Span*> spans;
        for (size_t i = offset; i < path.size(); ++i) {
            if (i != offset)
                message += " -> ";
            message += entries[path[i]].config->identity().canonical_label;
            if (i < path_edges.size())
                spans.push_back(&path_edges[i]->span);
        }
        message += " -> " + entries[destination].config->identity().canonical_label;
        spans.push_back(&closing_edge.span);

        *error = Error(
            *spans.front(),
            std::move(message),
            "The config labels below form the cycle");
        for (size_t i = 1; i < spans.size(); ++i)
            error->append_span(*spans[i]);
        return false;
    }

    const std::vector<ResolvedBuildGraph::ConfigEntry>& entries;
    std::unordered_map<const ConfigNode*, size_t> indexes;
    std::vector<uint8_t> states;
    std::vector<size_t> path;
    std::vector<const ResolvedBuildGraph::ConfigEdge*> path_edges;
};

}

std::optional<ResolvedBuildGraph> ResolvedBuildGraph::create(
    const std::vector<const TargetNode*>& targets,
    const std::vector<const ConfigNode*>& configs,
    Error* error) {
    ResolvedBuildGraph graph;
    graph.m_targets.reserve(targets.size());
    graph.m_configs.reserve(configs.size());

    for (const TargetNode* target : targets) {
        TargetEntry entry{
            .target = target,
            .dependencies = {},
            .configs = {},
        };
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
        auto append_config_edges = [&](const auto& pointers, TargetConfigEdgeKind kind) {
            for (const auto& pointer : pointers) {
                DCHECK(pointer.initialized());
                entry.configs.push_back({
                    .config = pointer.ptr(),
                    .kind = kind,
                    .span = pointer.label().span(),
                });
            }
        };
        append_config_edges(
            target->general().configs, TargetConfigEdgeKind::Configs);
        append_config_edges(
            target->dependent_configs().public_configs,
            TargetConfigEdgeKind::PublicConfigs);
        append_config_edges(
            target->dependent_configs().all_dependent_configs,
            TargetConfigEdgeKind::AllDependentConfigs);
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

    if (!graph.validate_edges(error)
        || !graph.validate_target_cycles(error)
        || !graph.validate_config_cycles(error))
        return std::nullopt;
    return graph;
}

bool ResolvedBuildGraph::validate_edges(Error* error) const {
    for (const TargetEntry& entry : m_targets) {
        for (const TargetEdge& edge : entry.dependencies) {
            if (!supported_target_kind(edge.target->type())) {
                *error = Error(edge.span, "Unsupported target kind");
                return false;
            }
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

bool ResolvedBuildGraph::validate_target_cycles(Error* error) const {
    return TargetCycleWalker(m_targets).run(error);
}

bool ResolvedBuildGraph::validate_config_cycles(Error* error) const {
    return ConfigCycleWalker(m_configs).run(error);
}

}
