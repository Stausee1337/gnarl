
#include <iostream>
#include "gnarl/scope.h"
#include "gnarl/value.h"
#include "gnarl/workspace.h"
#include "gnarl/lexer.h"
#include "gnarl/parser.h"

namespace gnarl {

// TODO: maybe factor into a `globals.h`
void setup_gnarl_globals(Scope* globals) {
    globals->set_value("gnarl_version", Value(nullptr, (int64_t)100)); 
}

Workspace::Workspace(Workspace::Options options)
    : m_source_dir(options.source_dir) {
    m_globals = new Scope();
    setup_gnarl_globals(m_globals);
}

static Workspace* current_workspace = nullptr;

Workspace* Workspace::current() {
    return current_workspace;
}

Workspace::Context::Context(Workspace* workspace) {
    DCHECK(!current_workspace);
    current_workspace = workspace;
}

Workspace::Context::~Context() {
    DCHECK(current_workspace);
    current_workspace = nullptr;
}

const Scope* Workspace::import_from(PathView path,
                                    const Scope* scope,
                                    const Span& value_span,
                                    const Span& call_span,
                                    Error* error) {
    const SourceFile* source_file = scope->file();
    PathView current_dir = source_file->path().parent();
    Path file_path = resolve_unique(path, current_dir);

    ImportCache::const_iterator entry = m_import_cache.find(file_path);
    if (entry != m_import_cache.end())
        return entry->second;

    std::cout << file_path.string() << "\n";

    const SourceFile* import_file = SourceFile::load(SourceFile::Import, file_path, error);
    if (error->has_error())
        return nullptr;

    std::unique_ptr<Scope> owned_scope = run_file(import_file, error);
    if (error->has_error()) return nullptr;

    const Scope* leaked_scope = owned_scope.release();
    m_import_cache.insert(std::pair(PathView(import_file->path()), scope));

    return leaked_scope;
}

std::unique_ptr<Scope> Workspace::run_file(const SourceFile* file, Error* error) {
    std::vector<Token> token_buffer = Lexer::lex_to_buffer(file, error);
    if (error->has_error()) return std::unique_ptr<Scope>();

    // FIXME: come up with smarter ownership structure
    BaseNode* expr = Parser::parse(token_buffer, error).release();
    if (error->has_error()) return std::unique_ptr<Scope>();

    std::unique_ptr<Scope> owned_scope = std::make_unique<Scope>(this->globals(), file);
    expr->evaluate(owned_scope.get(), error);

    return owned_scope;
}

}

