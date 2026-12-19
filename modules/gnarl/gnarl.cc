#include <memory>
#include <filesystem>

#include "gnarl/error.h"
#include "gnarl/workspace.h"
#include "gnarl/source_file.h"
#include "gnarl/lexer.h"
#include "gnarl/parser.h"
#include "gnarl/scope.h"
#include "gnarl/path_io.h"
#include "gnarl/build_root.h"
#include "gnarl/builder.h"

namespace gnarl {

enum class ExitCode : int {
    Success,
    Failure,
};

void run_gnarl(ExitCode* exit_code) {
    Error error;

    std::optional<Builder> maybe_builder = Builder::initialize(&error);
    if (error.has_error()) {
        error.print_to_stdout();
        *exit_code = ExitCode::Failure;
        return;
    }

    Builder& builder = *maybe_builder;
    builder.resolve_node_tree("//", &error);
    if (error.has_error()) {
        error.print_to_stdout();
        *exit_code = ExitCode::Failure;
        return;
    }

    *exit_code = ExitCode::Success;
}

}

int main() {
    gnarl::Workspace::Options options {
        .source_dir = std::filesystem::current_path(),
    };
    gnarl::Workspace* workspace = gnarl::Workspace::create(options);

    gnarl::ExitCode code;
    {
        gnarl::Workspace::Context ctx(workspace);
        gnarl::run_gnarl(&code);
    }

    gnarl::Workspace::destroy(workspace);

    return static_cast<int>(code);
}


