#include <filesystem>
#include <iostream>
#include <string>

#include "gnarl/builder.h"
#include "gnarl/error.h"
#include "gnarl/ninja_writer.h"
#include "gnarl/target_output.h"
#include "gnarl/workspace.h"

namespace gnarl {
namespace {

enum class Command {
    Help,
    Generate,
};

constexpr const char* kUsage =
    "Usage:\n"
    "  gnarl help\n"
    "  gnarl gen <build-dir>\n"
    "  gnarl --help\n"
    "  gnarl -h\n";

void print_usage(std::ostream& output) {
    output << kUsage;
}

bool parse_command(int argc, char* argv[], Command* command, std::string* build_dir) {
    if (argc == 2 && (std::string(argv[1]) == "--help" || std::string(argv[1]) == "-h")) {
        *command = Command::Help;
        return true;
    }

    if (argc == 2 && std::string(argv[1]) == "help") {
        *command = Command::Help;
        return true;
    }

    auto usage_error = [](const std::string& reason) {
        print_usage(std::cerr);
        std::cerr << "gnarl: " << reason << "; see `gnarl help`\n";
        return false;
    };

    if (argc == 1)
        return usage_error("missing command");

    std::string first_argument(argv[1]);
    if (first_argument == "gen") {
        if (argc < 3)
            return usage_error("missing required <build-dir>");
        if (argc > 3)
            return usage_error("unexpected extra argument");
        *build_dir = argv[2];
        if (build_dir->starts_with("-"))
            return usage_error("unknown option `" + *build_dir + "`");
        if (build_dir->empty())
            return usage_error("<build-dir> must not be empty");
        *command = Command::Generate;
        return true;
    }

    if (first_argument.starts_with("-"))
        return usage_error("unknown option `" + first_argument + "`");
    return usage_error("unknown command `" + first_argument + "`");
}

bool is_path_prefix(const std::filesystem::path& prefix,
                    const std::filesystem::path& path) {
    auto prefix_component = prefix.begin();
    auto path_component = path.begin();
    for (; prefix_component != prefix.end(); ++prefix_component, ++path_component) {
        if (path_component == path.end() || *prefix_component != *path_component)
            return false;
    }
    return true;
}

bool resolve_build_config(const std::filesystem::path& source_dir,
                          const std::string& requested_build_dir,
                          BuildConfig* build_config,
                          std::string* error_message) {
    std::error_code error;
    std::filesystem::path canonical_source = std::filesystem::weakly_canonical(
        source_dir, error);
    if (error) {
        *error_message = "could not resolve source directory: " + error.message();
        return false;
    }

    std::filesystem::path requested(requested_build_dir);
    if (!requested.is_absolute())
        requested = canonical_source / requested;

    std::filesystem::path canonical_build = std::filesystem::weakly_canonical(
        requested, error);
    if (error) {
        *error_message = "could not resolve build directory: " + error.message();
        return false;
    }
    canonical_build = canonical_build.lexically_normal();

    if (is_path_prefix(canonical_source, canonical_build) ||
        is_path_prefix(canonical_build, canonical_source)) {
        *error_message = "build directory must not overlap the source root";
        return false;
    }

    build_config->root_build_dir = canonical_build.string();
    build_config->root_out_dir = (canonical_build / "out").string();
    build_config->root_gen_dir = (canonical_build / "gen").string();
    return true;
}

void run_generation(const BuildConfig& build_config, const std::filesystem::path& source_dir,
                    const std::filesystem::path& gnarl_executable, int* exit_code) {
    Workspace* workspace = Workspace::create({
        .source_dir = source_dir.string(),
        .build_config = build_config,
    });

    Error error;
    {
        Workspace::Context context(workspace);
        std::optional<Builder> maybe_builder = Builder::initialize(&error);
        if (!error.has_error()) {
            maybe_builder->resolve_node_tree("//", &error);
        }
        if (!error.has_error()) {
            std::optional<TargetOutputPlan> outputs =
                map_target_outputs(*maybe_builder, &error);
            if (outputs) {
                std::optional<TypedDependencyPlan> dependencies =
                    create_typed_dependency_plan(*maybe_builder, *outputs, &error);
                if (dependencies) {
                    NinjaWriterPlan plan = create_ninja_writer_plan(
                        *outputs, *maybe_builder->effective_configs(), *dependencies,
                        *workspace, gnarl_executable.string());
                    write_ninja_files(plan);
                }
            }
        }
    }

    if (error.has_error()) {
        error.print_to_stderr();
        *exit_code = 1;
    } else {
        *exit_code = 0;
    }
    Workspace::destroy(workspace);
}

}
}

int main(int argc, char* argv[]) {
    gnarl::Command command;
    std::string build_dir;
    if (!gnarl::parse_command(argc, argv, &command, &build_dir))
        return 1;
    if (command == gnarl::Command::Help) {
        gnarl::print_usage(std::cout);
        return 0;
    }

    std::error_code error;
    std::filesystem::path source_dir = std::filesystem::current_path(error);
    if (error) {
        std::cerr << "ERROR: could not resolve current directory: " << error.message() << '\n';
        return 1;
    }
    source_dir = std::filesystem::weakly_canonical(source_dir, error);
    if (error) {
        std::cerr << "ERROR: could not resolve source directory: " << error.message() << '\n';
        return 1;
    }

    gnarl::BuildConfig build_config;
    std::string error_message;
    if (!gnarl::resolve_build_config(
            source_dir, build_dir, &build_config, &error_message)) {
        std::cerr << "ERROR: " << error_message << '\n';
        return 1;
    }

    const std::filesystem::path gnarl_executable =
        std::filesystem::canonical("/proc/self/exe", error);
    if (error) {
        std::cerr << "ERROR: could not resolve gnarl executable: " << error.message() << '\n';
        return 1;
    }

    int exit_code;
    gnarl::run_generation(build_config, source_dir, gnarl_executable, &exit_code);
    return exit_code;
}
