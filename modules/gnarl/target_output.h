#ifndef GNARL_TARGET_OUTPUT_H_
#define GNARL_TARGET_OUTPUT_H_

#include <optional>
#include <string>
#include <vector>

#include "gnarl/build_nodes.h"

namespace gnarl {

class Builder;

struct MappedTargetOutputs final {
    // Borrowed from the Builder's Workspace.
    const TargetNode* target;
    std::string fragment_path;
    std::vector<std::string> object_paths;
    std::optional<std::string> artifact_path;
};

struct TargetOutputPlan final {
    std::string manifest_path;
    std::string reserved_gen_dir;
    std::vector<MappedTargetOutputs> targets;
};

// Computes deterministic paths and rejects invalid identities, sources, and
// generated-path collisions. It does not create directories or write files.
std::optional<TargetOutputPlan> map_target_outputs(const Builder& builder, Error* error);

}

#endif // GNARL_TARGET_OUTPUT_H_
