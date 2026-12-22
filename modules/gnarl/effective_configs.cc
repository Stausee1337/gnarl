#include "gnarl/effective_configs.h"

#include <algorithm>
#include <array>
#include <filesystem>
#include <string_view>
#include <unordered_map>
#include <unordered_set>

#include "gnarl/graph_resolution.h"
#include "gnarl/workspace.h"

namespace gnarl {
namespace {

namespace fs = std::filesystem;

bool validate_variables(
    const std::vector<DeclaredVariable>& variables,
    const std::array<std::string_view, 9>& allowed,
    Error* error) {
    for (const DeclaredVariable& variable : variables) {
        if (std::find(allowed.begin(), allowed.end(), variable.name) == allowed.end()) {
            *error = Error(variable.span, "Unsupported variable '" + variable.name + "'");
            return false;
        }
    }
    return true;
}

bool validate_config_variables(const ConfigNode& config, Error* error) {
    constexpr std::array<std::string_view, 9> allowed = {
        "cflags", "cflags_c", "cflags_cc", "defines", "include_dirs",
        "ldflags", "lib_dirs", "libs", "configs",
    };
    return validate_variables(config.declared_variables(), allowed, error);
}

bool validate_target_variables(const TargetNode& target, Error* error) {
    constexpr std::array<std::string_view, 13> allowed = {
        "sources", "cflags", "cflags_c", "cflags_cc", "defines", "include_dirs",
        "ldflags", "lib_dirs", "libs", "configs", "public_configs",
        "deps", "public_deps",
    };
    for (const DeclaredVariable& variable : target.declared_variables()) {
        if (std::find(allowed.begin(), allowed.end(), variable.name) != allowed.end()
            || variable.name == "data_deps")
            continue;
        *error = Error(variable.span, "Unsupported variable '" + variable.name + "'");
        return false;
    }
    return true;
}

std::string resolved_host_path(const Path& path, const fs::path& source_root, Error* error,
                               const Span& span) {
    fs::path unresolved;
    if (path.is_source_absolute())
        unresolved = source_root / std::string(path.string().substr(2));
    else
        unresolved = fs::path(path.string());

    std::error_code ec;
    fs::path resolved = fs::weakly_canonical(unresolved, ec);
    if (ec) {
        *error = Error(
            span,
            "Could not resolve directory path '" + std::string(path.string()) + "'");
        return {};
    }
    return resolved.string();
}

void append_values(std::vector<std::string>& destination, const std::vector<std::string>& source) {
    destination.insert(destination.end(), source.begin(), source.end());
}

bool append_paths(
    std::vector<std::string>& destination,
    const std::vector<DeclaredPath>& source,
    const fs::path& source_root,
    Error* error) {
    for (const DeclaredPath& path : source) {
        std::string resolved = resolved_host_path(path.path, source_root, error, path.span);
        if (error->has_error())
            return false;
        destination.push_back(std::move(resolved));
    }
    return true;
}

bool append_flags(
    EffectiveTargetSettings* settings,
    const CommonFlags& flags,
    const fs::path& source_root,
    Error* error) {
    append_values(settings->cflags, flags.cflags);
    append_values(settings->cflags_c, flags.cflags_c);
    append_values(settings->cflags_cc, flags.cflags_cc);
    append_values(settings->defines, flags.defines);
    append_values(settings->ldflags, flags.ldflags);
    append_values(settings->libs, flags.libs);
    return append_paths(
               settings->include_dirs, flags.resolved_include_dirs, source_root, error)
        && append_paths(settings->lib_dirs, flags.resolved_lib_dirs, source_root, error);
}

}

CompileSettings EffectiveTargetSettings::compile_settings(SourceLanguage language) const {
    CompileSettings settings{
        .cflags = cflags,
        .defines = defines,
        .include_dirs = include_dirs,
    };
    const std::vector<std::string>& language_flags =
        language == SourceLanguage::C ? cflags_c : cflags_cc;
    append_values(settings.cflags, language_flags);
    return settings;
}

const EffectiveTargetSettings* EffectiveConfigPlan::find(const TargetNode& target) const {
    auto found = std::find_if(
        m_targets.begin(), m_targets.end(), [&](const EffectiveTargetSettings& settings) {
            return settings.target->identity().canonical_label
                == target.identity().canonical_label;
        });
    return found == m_targets.end() ? nullptr : &*found;
}

std::optional<EffectiveConfigPlan> EffectiveConfigPlan::create(
    const ResolvedBuildGraph& graph,
    const Workspace& workspace,
    Error* error) {
    for (const ResolvedBuildGraph::ConfigEntry& entry : graph.configs()) {
        if (!validate_config_variables(*entry.config, error))
            return std::nullopt;
    }
    for (const ResolvedBuildGraph::TargetEntry& entry : graph.targets()) {
        if (!validate_target_variables(*entry.target, error))
            return std::nullopt;
    }

    std::unordered_map<const ConfigNode*, const ResolvedBuildGraph::ConfigEntry*> configs;
    for (const ResolvedBuildGraph::ConfigEntry& entry : graph.configs())
        configs.emplace(entry.config, &entry);

    std::unordered_map<const TargetNode*, const ResolvedBuildGraph::TargetEntry*> targets;
    for (const ResolvedBuildGraph::TargetEntry& entry : graph.targets())
        targets.emplace(entry.target, &entry);

    std::error_code ec;
    const fs::path source_root = fs::canonical(workspace.source_dir().c_str(), ec);
    if (ec) {
        *error = Error("Could not resolve canonical source root");
        return std::nullopt;
    }

    EffectiveConfigPlan plan;
    plan.m_targets.reserve(graph.targets().size());

    for (const ResolvedBuildGraph::TargetEntry& target_entry : graph.targets()) {
        EffectiveTargetSettings settings{
            .target = target_entry.target,
            .config_labels = {},
            .config_link_settings = {},
            .direct_link_settings = {
                .config_label = {},
                .ldflags = {},
                .lib_dirs = {},
                .libs = {},
            },
            .cflags = {},
            .cflags_c = {},
            .cflags_cc = {},
            .defines = {},
            .include_dirs = {},
            .ldflags = {},
            .lib_dirs = {},
            .libs = {},
        };
        std::unordered_set<std::string> seen_configs;

        auto expand_config = [&](auto&& self, const ConfigNode* config) -> bool {
            const std::string& label = config->identity().canonical_label;
            if (!seen_configs.insert(label).second)
                return true;

            const ResolvedBuildGraph::ConfigEntry* config_entry = configs.at(config);
            for (const ResolvedBuildGraph::ConfigEdge& edge : config_entry->configs) {
                if (!self(self, edge.config))
                    return false;
            }
            settings.config_labels.push_back(label);
            if (!append_flags(&settings, config->flags(), source_root, error))
                return false;
            EffectiveLinkSettings link_settings{
                .config_label = label,
                .ldflags = config->flags().ldflags,
                .lib_dirs = {},
                .libs = config->flags().libs,
            };
            if (!append_paths(
                    link_settings.lib_dirs,
                    config->flags().resolved_lib_dirs,
                    source_root,
                    error))
                return false;
            settings.config_link_settings.push_back(std::move(link_settings));
            return true;
        };

        auto append_config_edges = [&](ResolvedBuildGraph::TargetConfigEdgeKind kind) {
            for (const ResolvedBuildGraph::TargetConfigEdge& edge : target_entry.configs) {
                if (edge.kind == kind && !expand_config(expand_config, edge.config))
                    return false;
            }
            return true;
        };

        if (!append_config_edges(ResolvedBuildGraph::TargetConfigEdgeKind::Configs)
            || !append_config_edges(ResolvedBuildGraph::TargetConfigEdgeKind::PublicConfigs)) {
            return std::nullopt;
        }

        std::unordered_set<std::string> seen_targets;
        auto visit_dependency = [&](auto&& self, const TargetNode* dependency) -> bool {
            const std::string& label = dependency->identity().canonical_label;
            if (!seen_targets.insert(label).second)
                return true;

            const ResolvedBuildGraph::TargetEntry* dependency_entry = targets.at(dependency);
            for (const ResolvedBuildGraph::TargetConfigEdge& edge : dependency_entry->configs) {
                if (edge.kind == ResolvedBuildGraph::TargetConfigEdgeKind::PublicConfigs
                    && !expand_config(expand_config, edge.config))
                    return false;
            }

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

        for (ResolvedBuildGraph::TargetEdgeKind kind : {
                 ResolvedBuildGraph::TargetEdgeKind::Deps,
                 ResolvedBuildGraph::TargetEdgeKind::PublicDeps,
             }) {
            for (const ResolvedBuildGraph::TargetEdge& edge : target_entry.dependencies) {
                if (edge.kind == kind && !visit_dependency(visit_dependency, edge.target))
                    return std::nullopt;
            }
        }

        if (!append_flags(&settings, target_entry.target->flags(), source_root, error))
            return std::nullopt;
        settings.direct_link_settings.ldflags = target_entry.target->flags().ldflags;
        settings.direct_link_settings.libs = target_entry.target->flags().libs;
        if (!append_paths(
                settings.direct_link_settings.lib_dirs,
                target_entry.target->flags().resolved_lib_dirs,
                source_root,
                error))
            return std::nullopt;
        plan.m_targets.push_back(std::move(settings));
    }

    return plan;
}

}
