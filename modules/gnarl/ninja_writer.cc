#include "gnarl/ninja_writer.h"

#include <fstream>
#include <filesystem>
#include <ostream>
#include <set>
#include <string>
#include <string_view>
#include <vector>
#include "gnarl/workspace.h"

namespace gnarl {
namespace {

namespace fs = std::filesystem;

struct NinjaTools final {
    std::string_view c_compiler = "clang";
    std::string_view cxx_compiler = "clang++";
    std::string_view archiver = "ar";
};

constexpr NinjaTools kMvpTools;

std::string relative_to_build_dir(const std::string& path, const fs::path& build_dir) {
    return fs::path(path).lexically_relative(build_dir).generic_string();
}

std::string escape_ninja_path(std::string_view path) {
    std::string escaped;
    escaped.reserve(path.size());
    for (char character : path) {
        switch (character) {
            case '$':
                escaped += "$$";
                break;
            case ' ':
                escaped += "$ ";
                break;
            case ':':
                escaped += "$:";
                break;
            default:
                escaped += character;
                break;
        }
    }
    return escaped;
}

std::string escape_ninja_value(std::string_view value) {
    std::string escaped;
    escaped.reserve(value.size());
    for (char character : value) {
        if (character == '$')
            escaped += "$$";
        else
            escaped += character;
    }
    return escaped;
}

std::string shell_quote(std::string_view argument) {
    std::string quoted = "'";
    for (char character : argument) {
        if (character == '\'')
            quoted += "'\\''";
        else
            quoted += character;
    }
    quoted += '\'';
    return quoted;
}

std::string shell_arguments(const std::vector<std::string>& arguments) {
    std::string result;
    for (const std::string& argument : arguments) {
        if (!result.empty())
            result += ' ';
        result += shell_quote(argument);
    }
    return result;
}

std::vector<std::string> compile_arguments(const CompileSettings& settings) {
    std::vector<std::string> arguments = settings.cflags;
    for (const std::string& define : settings.defines)
        arguments.push_back("-D" + define);
    for (const std::string& include_dir : settings.include_dirs)
        arguments.push_back("-I" + include_dir);
    return arguments;
}

std::vector<std::string> linker_directory_arguments(
    const std::vector<std::string>& directories) {
    std::vector<std::string> arguments;
    arguments.reserve(directories.size());
    for (const std::string& directory : directories)
        arguments.push_back("-L" + directory);
    return arguments;
}

std::vector<std::string> linker_library_arguments(
    const std::vector<std::string>& libraries) {
    std::vector<std::string> arguments;
    arguments.reserve(libraries.size());
    for (const std::string& library : libraries)
        arguments.push_back("-l" + library);
    return arguments;
}

std::ofstream open_output(const fs::path& path) {
    fs::create_directories(path.parent_path());
    std::ofstream output;
    output.exceptions(std::ios::failbit | std::ios::badbit);
    output.open(path);
    return output;
}

void write_top_level(const NinjaWriterPlan& plan) {
    const fs::path manifest_path(plan.manifest_path);
    const fs::path build_dir = manifest_path.parent_path();
    std::ofstream output = open_output(manifest_path);
    output << "ninja_required_version = 1.10\n\n"
           << "rule gnarl_regen\n"
           << "  command = cd " << escape_ninja_value(shell_quote(plan.source_root))
           << " && " << escape_ninja_value(shell_quote(plan.gnarl_executable))
           << " gen " << escape_ninja_value(shell_quote(build_dir.string())) << '\n'
           << "  description = Regenerating build.ninja\n\n"
           << "rule gnarl_cc\n"
           << "  command = " << kMvpTools.c_compiler
           << " $flags -MMD -MF $depfile_arg -MQ $object_arg -c $source_arg -o $object_arg\n"
           << "  depfile = $depfile\n"
           << "  deps = gcc\n"
           << "  description = CC $object\n\n"
           << "rule gnarl_cxx\n"
           << "  command = " << kMvpTools.cxx_compiler
           << " $flags -MMD -MF $depfile_arg -MQ $object_arg -c $source_arg -o $object_arg\n"
           << "  depfile = $depfile\n"
           << "  deps = gcc\n"
           << "  description = CXX $object\n\n"
           << "rule gnarl_archive\n"
           << "  command = " << kMvpTools.archiver
           << " rcs $output_arg $input_args\n"
           << "  description = AR $out\n\n"
           << "rule gnarl_link\n"
           << "  command = " << kMvpTools.cxx_compiler
           << " $ldflags_args $input_args $libs_args -o $output_arg\n"
           << "  description = LINK $out\n\n";

    for (const NinjaTargetPlan& target : plan.targets)
        output << "subninja " << escape_ninja_path(target.fragment_path) << '\n';

    output << "\nbuild build.ninja: gnarl_regen";
    for (const std::string& path : plan.regeneration_inputs)
        output << ' ' << escape_ninja_path(relative_to_build_dir(path, build_dir));
    output << "\n  generator = 1\n";

    output << "\nbuild all: phony";
    for (const std::string& path : plan.all_outputs)
        output << ' ' << escape_ninja_path(path);
    output << "\ndefault all\n";
}

void write_compile_edge(std::ostream& output, const NinjaCompileEdge& edge) {
    const bool is_c = edge.language == SourceLanguage::C;
    output << "build " << escape_ninja_path(edge.object_path) << ": "
           << (is_c ? "gnarl_cc " : "gnarl_cxx ")
           << escape_ninja_path(edge.source_path);
    if (!edge.order_only_paths.empty()) {
        output << " ||";
        for (const std::string& path : edge.order_only_paths)
            output << ' ' << escape_ninja_path(path);
    }
    output << '\n'
           << "  object = " << escape_ninja_value(edge.object_path) << '\n'
           << "  object_arg = " << escape_ninja_value(shell_quote(edge.object_path)) << '\n'
           << "  source_arg = " << escape_ninja_value(shell_quote(edge.source_path)) << '\n'
           << "  depfile = " << escape_ninja_path(edge.depfile_path) << '\n'
           << "  depfile_arg = " << escape_ninja_value(shell_quote(edge.depfile_path)) << '\n'
           << "  flags = "
           << escape_ninja_value(shell_arguments(compile_arguments(edge.settings))) << "\n\n";
}

void write_archive_edge(const NinjaTargetPlan& target, std::ostream& output) {
    output << "build " << escape_ninja_path(*target.artifact_path) << ": gnarl_archive";
    for (const std::string& path : target.object_paths)
        output << ' ' << escape_ninja_path(path);
    if (!target.archive_order_only_paths.empty()) {
        output << " ||";
        for (const std::string& path : target.archive_order_only_paths)
            output << ' ' << escape_ninja_path(path);
    }
    output << '\n'
           << "  output_arg = "
           << escape_ninja_value(shell_quote(*target.artifact_path)) << '\n'
           << "  input_args = "
           << escape_ninja_value(shell_arguments(target.object_paths)) << "\n\n";
}

void write_executable_edge(const NinjaTargetPlan& target, std::ostream& output) {
    output << "build " << escape_ninja_path(*target.artifact_path) << ": gnarl_link";
    for (const std::string& path : target.executable_inputs)
        output << ' ' << escape_ninja_path(path);
    if (!target.executable_order_only_paths.empty()) {
        output << " ||";
        for (const std::string& path : target.executable_order_only_paths)
            output << ' ' << escape_ninja_path(path);
    }

    std::vector<std::string> ldflags_args = target.ldflags;
    std::vector<std::string> library_dirs = linker_directory_arguments(target.lib_dirs);
    ldflags_args.insert(ldflags_args.end(), library_dirs.begin(), library_dirs.end());
    output << '\n'
           << "  output_arg = "
           << escape_ninja_value(shell_quote(*target.artifact_path)) << '\n'
           << "  ldflags_args = " << escape_ninja_value(shell_arguments(ldflags_args)) << '\n'
           << "  input_args = "
           << escape_ninja_value(shell_arguments(target.executable_inputs)) << '\n'
           << "  libs_args = "
           << escape_ninja_value(shell_arguments(linker_library_arguments(target.libs)))
           << "\n\n";
}

void write_fragment(const NinjaTargetPlan& target, const fs::path& build_dir) {
    const fs::path fragment_path = build_dir / target.fragment_path;
    std::ofstream output = open_output(fragment_path);
    for (const NinjaCompileEdge& edge : target.compile_edges)
        write_compile_edge(output, edge);

    if (!target.artifact_path)
        return;
    if (target.kind == TargetNode::StaticLibrary)
        write_archive_edge(target, output);
    else if (target.kind == TargetNode::Executable)
        write_executable_edge(target, output);
}

}

NinjaWriterPlan create_ninja_writer_plan(
    const TargetOutputPlan& outputs,
    const EffectiveConfigPlan& effective_configs,
    const TypedDependencyPlan& dependencies,
    const Workspace& workspace,
    std::string gnarl_executable) {
    const fs::path build_dir = fs::path(outputs.manifest_path).parent_path();
    NinjaWriterPlan plan{
        .manifest_path = outputs.manifest_path,
        .source_root = std::string(workspace.source_dir().string()),
        .gnarl_executable = std::move(gnarl_executable),
        .regeneration_inputs = {},
        .targets = {},
        .all_outputs = {},
    };
    plan.regeneration_inputs.assign(
        workspace.input_files().begin(), workspace.input_files().end());
    plan.targets.reserve(outputs.targets.size());

    std::size_t executable_index = 0;
    for (std::size_t target_index = 0; target_index < outputs.targets.size(); ++target_index) {
        const MappedTargetOutputs& mapped = outputs.targets[target_index];
        const PlannedTarget& target = dependencies.targets[target_index];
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
            for (const std::string& path : dependency.build_outputs) {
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
            const ExecutableLinkPlan& link = dependencies.executables[executable_index++];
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

void write_ninja_files(const NinjaWriterPlan& plan) {
    const fs::path manifest_path(plan.manifest_path);
    const fs::path build_dir = manifest_path.parent_path();
    fs::create_directories(build_dir / "out");
    for (const NinjaTargetPlan& target : plan.targets)
        write_fragment(target, build_dir);
    write_top_level(plan);
}

}
