#include <memory>
#include <filesystem>

#include "gnarl/error.h"
#include "gnarl/workspace.h"
#include "gnarl/source_file.h"
#include "gnarl/lexer.h"
#include "gnarl/parser.h"
#include "gnarl/scope.h"
#include "gnarl/path_io.h"

namespace gnarl {

enum class ExitCode : int {
    Success,
    Failure,
};

void run_gnarl(Workspace* workspace, ExitCode* exit_code) {
    Error error;

    PathView make_globals = "//make_globals.gn";
    Path normalized = normalize(make_globals);
    if (pathexists(normalized)) {
        const SourceFile* mg = SourceFile::load(SourceFile::Other, make_globals, &error);
        if (mg) {
            std::unique_ptr<Scope> scope = workspace->run_file(mg, &error);
            Scope* globals = workspace->globals();
            scope->merge_into(globals, Scope::MergeOptions{}, Span(), &error);
        }
    }

    const SourceFile* entry = SourceFile::load(SourceFile::BuildRoot, "//BUILD.gn", &error);
    if (entry)
        workspace->run_file(entry, &error);


    if (error.has_error()) {
        error.print_to_stdout();
        *exit_code = ExitCode::Failure;
    }
}

}

int main() {
    gnarl::Workspace::Options options {
        .source_dir = std::filesystem::current_path(),
    };
    gnarl::Workspace workspace(options);

    gnarl::ExitCode code;
    {
        gnarl::Workspace::Context ctx(&workspace);
        gnarl::run_gnarl(&workspace, &code);
    }

    return static_cast<int>(code);
}


