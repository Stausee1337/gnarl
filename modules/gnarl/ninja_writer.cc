#include "gnarl/ninja_writer.h"

#include <filesystem>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace gnarl {
namespace {

namespace fs = std::filesystem;

std::string relative_to_build_dir(const std::string& path, const fs::path& build_dir) {
    return fs::path(path).lexically_relative(build_dir).generic_string();
}

std::vector<std::string> target_outputs(const PlannedTarget& target) {
    std::vector<std::string> paths;
    paths.reserve(target.compile_units.size() + (target.artifact_path ? 1 : 0));
    for (const CompileUnit& unit : target.compile_units)
        paths.push_back(unit.object_path);
    if (target.artifact_path)
        paths.push_back(*target.artifact_path);
    return paths;
}

}

NinjaWriterPlan create_ninja_writer_plan(
    const TargetOutputPlan& outputs,
    const EffectiveConfigPlan& effective_configs,
    const TypedDependencyPlan& dependencies) {
    const fs::path build_dir = fs::path(outputs.manifest_path).parent_path();
    std::map<std::string, const PlannedTarget*> planned_targets;
    std::map<std::string, const ExecutableLinkPlan*> executable_links;
    for (const PlannedTarget& target : dependencies.targets)
        planned_targets.emplace(target.canonical_label, &target);
    for (const ExecutableLinkPlan& link : dependencies.executables)
        executable_links.emplace(link.target_label, &link);

    NinjaWriterPlan plan{
        .manifest_path = outputs.manifest_path,
        .targets = {},
        .all_outputs = {},
    };
    plan.targets.reserve(outputs.targets.size());

    for (const MappedTargetOutputs& mapped : outputs.targets) {
        const std::string& label = mapped.canonical_label;
        const PlannedTarget& target = *planned_targets.at(label);
        const EffectiveTargetSettings& settings = *effective_configs.find(*mapped.target);

        NinjaTargetPlan ninja_target{
            .kind = target.kind,
            .fragment_path = relative_to_build_dir(mapped.fragment_path, build_dir),
            .compile_edges = {},
            .object_paths = {},
            .artifact_path = std::nullopt,
            .archive_order_only_paths = {},
            .executable_inputs = {},
            .executable_order_only_paths = {},
            .ldflags = {},
            .lib_dirs = {},
            .libs = {},
        };
        ninja_target.compile_edges.reserve(target.compile_units.size());
        for (const CompileUnit& unit : target.compile_units) {
            std::string source_path = relative_to_build_dir(unit.source_path, build_dir);
            std::string object_path = relative_to_build_dir(unit.object_path, build_dir);
            ninja_target.object_paths.push_back(object_path);
            ninja_target.compile_edges.push_back({
                .source_path = std::move(source_path),
                .object_path = object_path,
                .depfile_path = object_path + ".d",
                .language = unit.language,
                .settings = settings.compile_settings(unit.language),
                .order_only_paths = {},
            });
        }
        if (target.artifact_path) {
            ninja_target.artifact_path =
                relative_to_build_dir(*target.artifact_path, build_dir);
        }

        auto append_dependency_outputs = [&](const PlannedTargetDependency& dependency,
                                             std::vector<std::string>* destination) {
            for (const std::string& path : target_outputs(
                     *planned_targets.at(dependency.canonical_label))) {
                destination->push_back(relative_to_build_dir(path, build_dir));
            }
        };

        std::set<std::string> seen_order_only;
        auto append_order_only = [&](const PlannedTargetDependency& dependency,
                                     std::vector<std::string>* destination) {
            std::vector<std::string> paths;
            append_dependency_outputs(dependency, &paths);
            for (std::string& path : paths) {
                if (seen_order_only.insert(path).second)
                    destination->push_back(std::move(path));
            }
        };

        if (target.kind == TargetNode::SourceSet) {
            std::vector<std::string> dependency_paths;
            for (const PlannedTargetDependency& dependency : target.dependencies)
                append_order_only(dependency, &dependency_paths);
            for (NinjaCompileEdge& edge : ninja_target.compile_edges)
                edge.order_only_paths = dependency_paths;
        } else if (target.kind == TargetNode::StaticLibrary) {
            for (const PlannedTargetDependency& dependency : target.dependencies)
                append_order_only(dependency, &ninja_target.archive_order_only_paths);
        } else if (target.kind == TargetNode::Executable) {
            const ExecutableLinkPlan& link = *executable_links.at(label);
            for (const LinkInput& input : link.ordered_inputs)
                ninja_target.executable_inputs.push_back(
                    relative_to_build_dir(input.path, build_dir));
            ninja_target.ldflags = link.ldflags;
            ninja_target.lib_dirs = link.lib_dirs;
            ninja_target.libs = link.libs;
            for (const PlannedTargetDependency& dependency : target.dependencies) {
                if (dependency.kind == ResolvedBuildGraph::TargetEdgeKind::DataDeps)
                    append_order_only(dependency, &ninja_target.executable_order_only_paths);
            }
        }

        for (const std::string& path : ninja_target.object_paths)
            plan.all_outputs.push_back(path);
        if (ninja_target.artifact_path)
            plan.all_outputs.push_back(*ninja_target.artifact_path);
        plan.targets.push_back(std::move(ninja_target));
    }

    return plan;
}

}
