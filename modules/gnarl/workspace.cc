
#include <iostream>
#include "gnarl/scope.h"
#include "gnarl/value.h"
#include "gnarl/workspace.h"
#include "gnarl/lexer.h"
#include "gnarl/parser.h"
#include "gnarl/build_root.h"

namespace gnarl {

Workspace::Workspace(Workspace::Options options)
    : m_source_dir(options.source_dir) {
    m_globals = std::make_unique<Scope>(new Scope());
}

Workspace* Workspace::create(Workspace::Options options, Error* error) {
    Workspace* workspace = new Workspace(options);
 
    {
        Workspace::Context ctx(workspace); // FIXME: this is terrible
        Path gnarlfile = normalize("//.gnarl");
        if (!pathexists(gnarlfile)) {
            *error = Error(Span(), "Missing .gnarl file in source directory", "Please create a .gnarl file in the source directory");
            delete workspace;
            return nullptr;
        }

        workspace->m_initialization_root = BuildRoot::create(*workspace, gnarlfile, error);
        if (error->has_error()) {
            delete workspace;
            return nullptr;
        }
        Scope& globals = workspace->globals();
        workspace->m_initialization_root->owned_scope().merge_into(globals, Scope::MergeOptions{}, Span(), error);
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

