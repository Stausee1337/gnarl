#include "gnarl/build_root.h"
#include "gnarl/path_io.h"

namespace gnarl {


std::unique_ptr<BuildRoot> BuildRoot::create(Workspace& workspace, PathView path, Error* error) {
    const SourceFile* maybe_source_file = workspace.get_or_load_source_file(SourceFile::BuildRoot, path, error);
    if (error->has_error())
        return nullptr;
    DCHECK(maybe_source_file);
    const SourceFile& source_file = *maybe_source_file;

    std::unique_ptr<BaseNode> body = source_file.parse(error);
    if (error->has_error())
        return nullptr;

    std::unique_ptr<BuildRoot> build_root = std::make_unique<BuildRoot>(workspace, BuildRoot::SourceFileData{
        .file = source_file,
        .scope = nullptr,
        .body = std::move(body)
    });
    build_root->m_file_data.scope = std::make_unique<Scope>(workspace.globals(), source_file, build_root.get());

    build_root->m_file_data.body->evaluate(build_root->m_file_data.scope.get(), error);
    if (error->has_error())
        return nullptr;

    return build_root;
}

const Scope* BuildRoot::import_from(PathView path,
                                    const Scope* scope,
                                    const Span& value_span,
                                    const Span& call_span,
                                    Error* error) {
    const SourceFile& source_file = scope->file();
    PathView current_dir = source_file.path().parent();
    Path file_path = resolve_unique(path, current_dir);

    auto entry = m_import_cache.find(file_path);
    if (entry != m_import_cache.end())
        return entry->second.scope.get();

    const SourceFile* maybe_import_file = m_workspace.get_or_load_source_file(SourceFile::Import, file_path, error);
    if (error->has_error())
        return nullptr;
    DCHECK(maybe_import_file);
    const SourceFile& import_file = *maybe_import_file;

    std::unique_ptr<BaseNode> body = import_file.parse(error);
    if (error->has_error())
        return nullptr;

    std::unique_ptr<Scope> owned_scope = std::make_unique<Scope>(m_workspace.globals(), import_file, this);
    body->evaluate(owned_scope.get(), error);
    if (error->has_error())
        return nullptr;

    Scope* scope_ptr = owned_scope.get();
    m_import_cache.emplace(file_path, SourceFileData{
        .file = import_file,
        .scope = std::move(owned_scope),
        .body = std::move(body)
    });

    return scope_ptr;
}

}

