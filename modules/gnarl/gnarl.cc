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

namespace gnarl {

enum class ExitCode : int {
    Success,
    Failure,
};

void run_gnarl(Workspace& workspace, ExitCode* exit_code) {
    Error error;
    std::unique_ptr<BuildRoot> source_root = BuildRoot::create(workspace, "//BUILD.gn", &error);
    if (error.has_error()) {
        error.print_to_stdout();
        *exit_code = ExitCode::Failure;
        return;
    }
}

}

int main() {
    gnarl::Workspace::Options options {
        .source_dir = std::filesystem::current_path(),
    };
    gnarl::Error error;
    gnarl::Workspace* workspace = gnarl::Workspace::create(options, &error);
    if (error.has_error()) {
        error.print_to_stdout();
        return static_cast<int>(gnarl::ExitCode::Failure);
    }

    gnarl::ExitCode code;
    {
        gnarl::Workspace::Context ctx(workspace);
        gnarl::run_gnarl(*workspace, &code);
    }

    gnarl::Workspace::destroy(workspace);

    return static_cast<int>(code);
}


