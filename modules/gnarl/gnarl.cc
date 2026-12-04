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

std::unique_ptr<Scope> do_run_file(Workspace* workspace, const SourceFile* file, Error* error) {
    std::vector<Token> token_buffer = Lexer::lex_to_buffer(file, error);
    if (error->has_error()) return std::unique_ptr<Scope>();

    std::unique_ptr<BaseNode> expr = Parser::parse(token_buffer, error);
    if (error->has_error()) return std::unique_ptr<Scope>();

    std::unique_ptr<Scope> scope = std::make_unique<Scope>(workspace->globals(), file);
    expr->evaluate(scope.get(), error);

    return scope;
}

void run_gnarl(Workspace* workspace, ExitCode* exit_code) {
    Error error;

    PathView make_globals = "//make_globals.gn";
    Path normalized = normalize(make_globals);
    if (pathexists(normalized)) {
        const SourceFile* mg = SourceFile::load(make_globals, &error);
        if (mg) {
            std::unique_ptr<Scope> scope = do_run_file(workspace, mg, &error);
            Scope* globals = workspace->globals();

            for (const auto& v : scope->get_values())
                globals->set_value(v.first, Value(v.second)); 
        }
    }

    const SourceFile* entry = SourceFile::load("//BUILD.gn", &error);
    if (entry) {
        do_run_file(workspace, entry, &error);
    }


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


