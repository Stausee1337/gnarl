#include "gnarl/link_plan.h"

#include <unordered_map>
#include <unordered_set>

#include "gnarl/builder.h"

namespace gnarl {
namespace {

void append_link_settings(
    ExecutableLinkPlan* link_plan,
    const EffectiveLinkSettings& settings) {
    link_plan->ldflags.insert(
        link_plan->ldflags.end(), settings.ldflags.begin(), settings.ldflags.end());
    link_plan->lib_dirs.insert(
        link_plan->lib_dirs.end(), settings.lib_dirs.begin(), settings.lib_dirs.end());
    link_plan->libs.insert(link_plan->libs.end(), settings.libs.begin(), settings.libs.end());
}

}

std::optional<TypedDependencyPlan> create_typed_dependency_plan(
    const Builder& builder,
    const TargetOutputPlan& outputs,
    Error* error) {
    const ResolvedBuildGraph* graph = builder.graph();
    const EffectiveConfigPlan* effective_configs = builder.effective_configs();
    if (!graph || !effective_configs) {
        *error = Error("Typed dependency planning requires a validated Builder");
        return std::nullopt;
    }

    std::unordered_map<const TargetNode*, const ResolvedBuildGraph::TargetEntry*> entries;
    std::unordered_map<std::string, const MappedTargetOutputs*> mapped_outputs;
    for (const ResolvedBuildGraph::TargetEntry& entry : graph->targets())
        entries.emplace(entry.target, &entry);
    for (const MappedTargetOutputs& mapped : outputs.targets)
        mapped_outputs.emplace(mapped.canonical_label, &mapped);

    TypedDependencyPlan plan;
    const std::vector<const TargetNode*> targets = builder.target_nodes();
    plan.targets.reserve(targets.size());
    for (const TargetNode* target : targets) {
        auto output = mapped_outputs.find(target->identity().canonical_label);
        const auto* entry = entries.at(target);
        if (output == mapped_outputs.end()) {
            *error = Error(target->span(), "Missing mapped outputs for target '"
                               + target->identity().canonical_label + "'");
            return std::nullopt;
        }

        PlannedTarget planned{
            .canonical_label = target->identity().canonical_label,
            .kind = target->type(),
            .compile_units = output->second->compile_units,
            .artifact_path = output->second->artifact_path,
            .dependencies = {},
        };
        planned.dependencies.reserve(entry->dependencies.size());
        for (const ResolvedBuildGraph::TargetEdge& dependency : entry->dependencies) {
            const std::string& dependency_label =
                dependency.target->identity().canonical_label;
            const MappedTargetOutputs* dependency_output =
                mapped_outputs.at(dependency_label);
            PlannedTargetDependency planned_dependency{
                .canonical_label = dependency.target->identity().canonical_label,
                .kind = dependency.kind,
                .build_outputs = dependency_output->object_paths,
            };
            if (dependency_output->artifact_path)
                planned_dependency.build_outputs.push_back(*dependency_output->artifact_path);
            planned.dependencies.push_back(std::move(planned_dependency));
        }
        plan.targets.push_back(std::move(planned));
    }

    for (const TargetNode* target : targets) {
        if (target->type() != TargetNode::Executable)
            continue;

        const MappedTargetOutputs* mapped = mapped_outputs.at(
            target->identity().canonical_label);
        if (!mapped->artifact_path) {
            *error = Error(target->span(), "Executable has no mapped output");
            return std::nullopt;
        }
        ExecutableLinkPlan link_plan{
            .target_label = target->identity().canonical_label,
            .executable_path = *mapped->artifact_path,
            .ordered_inputs = {},
            .object_paths = {},
            .archive_paths = {},
            .ldflags = {},
            .lib_dirs = {},
            .libs = {},
        };

        auto append_object = [&](const std::string& path, const std::string& label) {
            link_plan.ordered_inputs.push_back({
                .kind = LinkInput::Kind::Object,
                .path = path,
                .target_label = label,
            });
            link_plan.object_paths.push_back(path);
        };
        auto append_archive = [&](const std::string& path, const std::string& label) {
            link_plan.ordered_inputs.push_back({
                .kind = LinkInput::Kind::Archive,
                .path = path,
                .target_label = label,
            });
            link_plan.archive_paths.push_back(path);
        };

        for (const CompileUnit& unit : mapped->compile_units)
            append_object(unit.object_path, target->identity().canonical_label);

        std::vector<const TargetNode*> closure;
        std::unordered_set<std::string> visited_targets;
        std::unordered_set<std::string> visited_archives;
        auto visit_dependency = [&](auto&& self, const TargetNode* dependency) -> bool {
            const std::string& label = dependency->identity().canonical_label;
            if (!visited_targets.insert(label).second)
                return true;

            closure.push_back(dependency);
            const MappedTargetOutputs* dependency_output = mapped_outputs.at(label);
            if (dependency->type() == TargetNode::SourceSet) {
                for (const CompileUnit& unit : dependency_output->compile_units)
                    append_object(unit.object_path, label);
            } else if (dependency->type() == TargetNode::StaticLibrary) {
                if (!dependency_output->artifact_path) {
                    *error = Error(dependency->span(), "Static library has no mapped archive");
                    return false;
                }
                if (visited_archives.insert(*dependency_output->artifact_path).second)
                    append_archive(*dependency_output->artifact_path, label);
            }

            const ResolvedBuildGraph::TargetEntry* dependency_entry = entries.at(dependency);
            for (ResolvedBuildGraph::TargetEdgeKind kind : {
                     ResolvedBuildGraph::TargetEdgeKind::Deps,
                     ResolvedBuildGraph::TargetEdgeKind::PublicDeps,
                 }) {
                for (const ResolvedBuildGraph::TargetEdge& edge : dependency_entry->dependencies) {
                    if (edge.kind == kind && !self(self, edge.target))
                        return false;
                }
            }
            return true;
        };

        const ResolvedBuildGraph::TargetEntry* target_entry = entries.at(target);
        for (ResolvedBuildGraph::TargetEdgeKind kind : {
                 ResolvedBuildGraph::TargetEdgeKind::Deps,
                 ResolvedBuildGraph::TargetEdgeKind::PublicDeps,
             }) {
            for (const ResolvedBuildGraph::TargetEdge& edge : target_entry->dependencies) {
                if (edge.kind == kind && !visit_dependency(visit_dependency, edge.target))
                    return std::nullopt;
            }
        }

        std::unordered_set<std::string> visited_configs;
        auto append_target_settings = [&](const TargetNode* settings_target) -> bool {
            const EffectiveTargetSettings* settings = effective_configs->find(*settings_target);
            if (!settings) {
                *error = Error(settings_target->span(), "Missing effective settings for target '"
                                   + settings_target->identity().canonical_label + "'");
                return false;
            }
            for (const EffectiveLinkSettings& config : settings->config_link_settings) {
                if (visited_configs.insert(config.config_label).second)
                    append_link_settings(&link_plan, config);
            }
            append_link_settings(&link_plan, settings->direct_link_settings);
            return true;
        };

        if (!append_target_settings(target))
            return std::nullopt;
        for (const TargetNode* dependency : closure) {
            if (!append_target_settings(dependency))
                return std::nullopt;
        }
        plan.executables.push_back(std::move(link_plan));
    }

    return plan;
}

}
