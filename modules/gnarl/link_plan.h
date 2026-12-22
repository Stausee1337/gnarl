#ifndef GNARL_LINK_PLAN_H_
#define GNARL_LINK_PLAN_H_

#include <optional>
#include <string>
#include <vector>

#include "gnarl/graph_resolution.h"
#include "gnarl/target_output.h"

namespace gnarl {

class Builder;

struct PlannedTargetDependency final {
    std::string canonical_label;
    ResolvedBuildGraph::TargetEdgeKind kind;
    // Mapped outputs of the resolved target, kept for value-only downstream plans.
    std::vector<std::string> build_outputs;
};

struct PlannedTarget final {
    std::string canonical_label;
    TargetNode::Type kind;
    std::vector<CompileUnit> compile_units;
    std::optional<std::string> artifact_path;
    std::vector<PlannedTargetDependency> dependencies;
};

struct LinkInput final {
    enum class Kind {
        Object,
        Archive,
    };

    Kind kind;
    std::string path;
    std::string target_label;
};

struct ExecutableLinkPlan final {
    std::string target_label;
    std::string executable_path;
    std::vector<LinkInput> ordered_inputs;
    std::vector<std::string> object_paths;
    std::vector<std::string> archive_paths;
    std::vector<std::string> ldflags;
    std::vector<std::string> lib_dirs;
    std::vector<std::string> libs;
};

struct TypedDependencyPlan final {
    std::vector<PlannedTarget> targets;
    std::vector<ExecutableLinkPlan> executables;
};

std::optional<TypedDependencyPlan> create_typed_dependency_plan(
    const Builder& builder,
    const TargetOutputPlan& outputs,
    Error* error);

}

#endif // GNARL_LINK_PLAN_H_
