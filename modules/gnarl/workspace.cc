
#include <iostream>
#include "gnarl/scope.h"
#include "gnarl/value.h"
#include "gnarl/workspace.h"
#include "gnarl/lexer.h"
#include "gnarl/parser.h"

namespace gnarl {

Workspace::Workspace(Workspace::Options options)
    : m_source_dir(options.source_dir) {
    m_globals = std::make_unique<Scope>(new Scope());
}

Workspace* Workspace::create(Workspace::Options options, Error* error) {
    Workspace* workspace = new Workspace(options);

    PathView make_globals = "//make_globals.gn";
    Path normalized;
    {
        Workspace::Context ctx(workspace); // FIXME: this is terrible
        normalized = normalize(make_globals);

        if (pathexists(normalized)) {
            const SourceFile* mg = workspace->get_or_load_source_file(SourceFile::Other, normalized, error);
            if (mg) {
                BaseNode* body = mg->parse(error).release(); // TODO: fix memory leak
                std::unique_ptr<Scope> scope = std::make_unique<Scope>(workspace->globals(), mg, nullptr);
                body->evaluate(scope.get(), error);

                if (!error->has_error()) {
                    Scope* globals = workspace->globals();
                    scope->merge_into(globals, Scope::MergeOptions{}, Span(), error);
                }
            }
        }
    }


    return workspace;
}

void Workspace::destroy(Workspace* workspace) {
    delete workspace;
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

const SourceFile* Workspace::get_or_load_source_file(SourceFile::Origin origin, PathView path, Error* error) {
    auto found = m_source_file_cache.find(path);
    if (found != m_source_file_cache.end())
        return found->second.get();

    std::unique_ptr<SourceFile> source_file = SourceFile::load(origin, path, error);
    if (error->has_error())
        return nullptr;

    const SourceFile* source_file_ptr = source_file.get();
    m_source_file_cache.emplace(source_file->path(), std::move(source_file));

    return source_file_ptr;
}

}

