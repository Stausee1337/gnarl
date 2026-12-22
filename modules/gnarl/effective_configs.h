#ifndef GNARL_EFFECTIVE_CONFIGS_H_
#define GNARL_EFFECTIVE_CONFIGS_H_

#include <optional>
#include <string>
#include <vector>

#include "gnarl/build_nodes.h"

namespace gnarl {

class ResolvedBuildGraph;
class Workspace;

enum class SourceLanguage {
    C,
    Cxx,
};

struct CompileSettings final {
    std::vector<std::string> cflags;
    std::vector<std::string> defines;
    std::vector<std::string> include_dirs;
};

struct EffectiveLinkSettings final {
    // Borrowed from the Builder's Workspace; null for target-owned settings.
    const ConfigNode* config = nullptr;
    std::string config_label;
    std::vector<std::string> ldflags;
    std::vector<std::string> lib_dirs;
    std::vector<std::string> libs;
};

struct EffectiveTargetSettings final {
    // Borrowed from the Builder's Workspace.
    const TargetNode* target;
    std::vector<std::string> config_labels;
    std::vector<EffectiveLinkSettings> config_link_settings;
    EffectiveLinkSettings direct_link_settings;
    std::vector<std::string> cflags;
    std::vector<std::string> cflags_c;
    std::vector<std::string> cflags_cc;
    std::vector<std::string> defines;
    std::vector<std::string> include_dirs;
    std::vector<std::string> ldflags;
    std::vector<std::string> lib_dirs;
    std::vector<std::string> libs;

    CompileSettings compile_settings(SourceLanguage language) const;
};

class EffectiveConfigPlan final {
public:
    static std::optional<EffectiveConfigPlan> create(
        const ResolvedBuildGraph& graph,
        const Workspace& workspace,
        Error* error);

    const std::vector<EffectiveTargetSettings>& targets() const { return m_targets; }
    const EffectiveTargetSettings* find(const TargetNode& target) const;

private:
    std::vector<EffectiveTargetSettings> m_targets;
};

}

#endif // GNARL_EFFECTIVE_CONFIGS_H_
