#ifndef GNARL_NINJA_WRITER_H_
#define GNARL_NINJA_WRITER_H_

#include <optional>
#include <string>
#include <vector>

#include "gnarl/effective_configs.h"
#include "gnarl/link_plan.h"

namespace gnarl {

class Workspace;

struct NinjaCompileEdge final {
    std::string source_path;
    std::string object_path;
    std::string depfile_path;
    SourceLanguage language;
    CompileSettings settings;
    std::vector<std::string> order_only_paths;
};

struct NinjaTargetPlan final {
    TargetNode::Type kind;
    std::string fragment_path;
    std::vector<NinjaCompileEdge> compile_edges;
    std::vector<std::string> object_paths;
    std::optional<std::string> artifact_path;
    std::vector<std::string> archive_order_only_paths;
    std::vector<std::string> executable_inputs;
    std::vector<std::string> executable_order_only_paths;
    std::vector<std::string> ldflags;
    std::vector<std::string> lib_dirs;
    std::vector<std::string> libs;
};

struct NinjaWriterPlan final {
    std::string manifest_path;
    std::string source_root;
    std::string gnarl_executable;
    std::vector<std::string> regeneration_inputs;
    std::vector<NinjaTargetPlan> targets;
    std::vector<std::string> all_outputs;
};

// Combines completed output, effective-configuration, and typed link plans into
// a value-only description for Ninja serialization.
NinjaWriterPlan create_ninja_writer_plan(
    const TargetOutputPlan& outputs,
    const EffectiveConfigPlan& effective_configs,
    const TypedDependencyPlan& dependencies,
    const Workspace& workspace,
    std::string gnarl_executable);

// Writes the manifest and target fragments. Stale generated files are retained.
void write_ninja_files(const NinjaWriterPlan& plan);

}

#endif // GNARL_NINJA_WRITER_H_
