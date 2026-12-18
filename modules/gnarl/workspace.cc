
#include <iostream>
#include "gnarl/scope.h"
#include "gnarl/value.h"
#include "gnarl/workspace.h"
#include "gnarl/lexer.h"
#include "gnarl/parser.h"
#include "gnarl/build_root.h"
#include "gnarl/path_io.h"

namespace gnarl {

Workspace::Workspace(Workspace::Options options)
    : m_source_dir(options.source_dir) {
    m_globals = std::make_unique<Scope>(new Scope());
}

Workspace* Workspace::create(Workspace::Options options, Error* error) {
    Workspace* workspace = new Workspace(options);
 
    {
        Workspace::Context ctx(workspace); // FIXME: this is terrible
        if (!workspace->initialize(error)) {
            delete workspace;
            return nullptr;
        }
    }

    return workspace;
}

bool Workspace::initialize(Error* error) {
    Path gnarlfile = normalize("//.gnarl");
    if (!pathexists(gnarlfile)) {
        *error = Error(Span(), "Missing .gnarl file in source directory", "Please create a .gnarl file in the source directory");
        return false;
    }

    std::unique_ptr<SourceFile> source_file = load_source_file(SourceFile::Other, gnarlfile, error);
    if (error->has_error())
        return false;
    DCHECK(source_file);

    std::unique_ptr<BaseNode> body = source_file->parse(error);
    if (error->has_error())
        return false;

    m_initialization_file = std::move(source_file);
    std::unique_ptr<Scope> owned_scope = std::make_unique<Scope>(
        *m_globals, *m_initialization_file.get(), nullptr);

    body->evaluate(owned_scope.get(), error);
    if (error->has_error())
        return false;

    owned_scope->merge_into(*m_globals.get(), Scope::MergeOptions{}, Span(), error);

    m_initialization_body = std::move(body);
    return !error->has_error();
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

std::unique_ptr<SourceFile> Workspace::load_source_file(SourceFile::Origin origin, PathView path, Error* error) {
    std::unique_ptr<SourceFile> source_file = SourceFile::load(origin, path, error);
    if (error->has_error())
        return nullptr;

    return source_file;
}

const Scope* Workspace::import_from(const Scope* scope, PathView path, Error* error) {
    const SourceFile& source_file = scope->file();
    Path file_path = resolve_unique(path, source_file.path().parent());

    auto entry = m_import_cache.find(file_path);
    if (entry != m_import_cache.end())
        return entry->second.scope.get();

    std::unique_ptr<SourceFile> import_file = load_source_file(SourceFile::Import, file_path, error);
    if (error->has_error())
        return nullptr;
    DCHECK(import_file);

    std::unique_ptr<BaseNode> body = import_file->parse(error);
    if (error->has_error())
        return nullptr;

    std::unique_ptr<Scope> owned_scope = std::make_unique<Scope>(*m_globals, *import_file.get(), nullptr);
    body->evaluate(owned_scope.get(), error);
    if (error->has_error())
        return nullptr;

    Scope* scope_ptr = owned_scope.get();
    m_import_cache.emplace(file_path, EvaluatedSourceFile{
        .file = std::move(import_file),
        .scope = std::move(owned_scope),
        .body = std::move(body)
    });

    return scope_ptr;
}

std::unique_ptr<BuildRoot> Workspace::create_build_root(PathView path, Error* error) {
    std::unique_ptr<SourceFile> source_file = load_source_file(SourceFile::BuildRoot, path, error);
    if (error->has_error())
        return nullptr;
    DCHECK(source_file);
    const SourceFile& source_file_ref = *source_file;

    std::unique_ptr<BaseNode> body = source_file->parse(error);
    if (error->has_error())
        return nullptr;

    std::unique_ptr<BuildRoot> build_root = std::make_unique<BuildRoot>(EvaluatedSourceFile{
        .file = std::move(source_file),
        .scope = nullptr,
        .body = std::move(body)
    });
    build_root->m_file_data.scope = std::make_unique<Scope>(globals(), source_file_ref, build_root.get());

    build_root->m_file_data.body->evaluate(build_root->m_file_data.scope.get(), error);
    if (error->has_error())
        return nullptr;

    return build_root;
}

}

