
#include <iostream>
#include "gnarl/scope.h"
#include "gnarl/value.h"
#include "gnarl/workspace.h"
#include "gnarl/lexer.h"
#include "gnarl/parser.h"
#include "gnarl/build_root.h"
#include "gnarl/logical_path.h"

namespace gnarl {
namespace {

bool valid_source_root_path(PathView path) {
    PathParser parser = path.components();
    PathParser::Component component;
    if (!parser.advance(component) || component.kind != PathParser::Component::SourceDir)
        return false;

    size_t depth = 0;
    while (parser.advance(component)) {
        if (component.kind == PathParser::Component::ParentDir) {
            if (depth == 0)
                return false;
            --depth;
        } else if (component.kind == PathParser::Component::Normal) {
            ++depth;
        }
    }
    return true;
}

}

Workspace::Workspace(Workspace::Options options)
    : m_source_dir(options.source_dir),
    m_path_access(std::filesystem::path(options.source_dir)),
    m_build_config(std::move(options.build_config)) {
    m_globals = std::make_unique<Scope>(new Scope());
    m_globals->set_value(
        "root_build_dir", Value(nullptr, m_build_config.root_build_dir.string()));
    m_globals->set_value(
        "root_out_dir", Value(nullptr, m_build_config.root_out_dir.string()));
    m_globals->set_value(
        "root_gen_dir", Value(nullptr, m_build_config.root_gen_dir.string()));
}

Workspace* Workspace::create(Workspace::Options options) {
    Workspace* workspace = new Workspace(options);
    return workspace;
}

void Workspace::destroy(Workspace* workspace) {
    delete workspace;
}

static Workspace* current_workspace = nullptr;

Workspace* Workspace::current() {
    return current_workspace;
}

void Workspace::record_input_file(PathView path) {
    Error error;
    std::optional<std::filesystem::path> host =
        m_path_access.host_path(path, Span(), &error);
    if (host)
        m_input_files.emplace(host->string());
}

Workspace::Context::Context(Workspace* workspace) {
    DCHECK(!current_workspace);
    current_workspace = workspace;
}

Workspace::Context::~Context() {
    DCHECK(current_workspace);
    current_workspace = nullptr;
}

const Scope* Workspace::import_from(const Scope* scope, PathView path, Span origin, Error* error) {
    const SourceFile& source_file = scope->file();
    std::optional<ResolvedPath> resolved =
        m_path_access.resolve(path, source_file.path().parent(), origin, error);
    if (!resolved)
        return nullptr;
    Path file_path = resolved->logical;

    auto entry = m_import_cache.find(file_path);
    if (entry != m_import_cache.end())
        return entry->second.scope.get();

    std::unique_ptr<SourceFile> import_file = SourceFile::load(SourceFile::Import, file_path, error);
    if (error->has_error()) {
        error->append_span(origin);
        return nullptr;
    }
    DCHECK(import_file);
    record_input_file(import_file->path());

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

BuildRoot* Workspace::get_or_load_build_root(PathView path, Span origin, Error* error) {
    DCHECK(path.is_source_absolute());
    if (!valid_source_root_path(path)) {
        *error = Error(origin, "Invalid build root", "The build root escapes the source root");
        return nullptr;
    }

    std::optional<ResolvedPath> resolved =
        m_path_access.resolve(path, "//", origin, error);
    if (!resolved)
        return nullptr;
    Path build_root_path = resolved->logical;
    Path build_root_file_path = build_root_path + "BUILD.gn";

    auto cached = m_build_root_cache.find(build_root_path);
    if (cached != m_build_root_cache.end())
        return cached->second.get();

    std::unique_ptr<SourceFile> source_file = SourceFile::load(SourceFile::BuildRoot, build_root_file_path, error);
    if (error->has_error()) {
        *error = Error(origin,
                       "Missing build root '" + std::string(build_root_file_path.string()) + "'",
                       "The label refers to a directory without a BUILD.gn file");
        return nullptr;
    }
    DCHECK(source_file);
    record_input_file(source_file->path());
    const SourceFile& source_file_ref = *source_file;

    std::unique_ptr<BaseNode> body = source_file->parse(error);
    if (error->has_error())
        return nullptr;

    std::unique_ptr<BuildRoot> build_root = std::make_unique<BuildRoot>(
        Path(build_root_path),
        EvaluatedSourceFile{
            .file = std::move(source_file),
            .scope = nullptr,
            .body = std::move(body)
        }
    );
    build_root->m_file_data.scope = std::make_unique<Scope>(globals(), source_file_ref, build_root.get());

    build_root->m_file_data.body->evaluate(build_root->m_file_data.scope.get(), error);
    if (error->has_error())
        return nullptr;

    BuildRoot* build_root_ptr = build_root.get();
    m_build_root_cache.emplace(std::move(build_root_path), std::move(build_root));

    return build_root_ptr;
}

}
