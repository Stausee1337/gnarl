#include "gnarl/build_root.h"
#include "gnarl/path_io.h"
#include "gnarl/workspace.h"

namespace gnarl {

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

