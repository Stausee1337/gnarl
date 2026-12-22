
#include "basic/assertions.h"
#include "gnarl/source_file.h"
#include "gnarl/error.h"
#include "gnarl/parser.h"
#include "gnarl/workspace.h"

namespace gnarl {

SourceFile::SourceFile(Origin origin, Path path, std::string source)
    : m_origin(origin),
    m_path(path),
    m_source(source) {
    analyze_lines();
}

std::unique_ptr<SourceFile> SourceFile::load(Origin origin, PathView path, Error* error) {
    Workspace* workspace = Workspace::current();
    std::optional<ResolvedPath> resolved =
        workspace->path_access().resolve(path, "//", Span(), error);
    if (!resolved)
        return nullptr;
    std::optional<std::string> data =
        workspace->path_access().read_file(*resolved, Span(), error);
    if (!data)
        return nullptr;
    return std::make_unique<SourceFile>(origin, std::move(resolved->logical), std::move(*data));
}

std::string_view SourceFile::get_line(size_t lineno) const {
    DCHECK(lineno > 0 && lineno <= m_lines.size());
    size_t offset = m_lines[lineno - 1];
    size_t length;
    if (lineno < m_lines.size())
        length = m_lines[lineno] - offset;
    else
        length = m_source.length() - offset;

    DCHECK((offset + length) <= m_source.size());
    std::string_view view(m_source.data() + offset, length);

    while (view.length()) {
        char c = *(view.end() - 1);
        if (c == '\n' || c == '\r')
            view.remove_suffix(1);
        else
            break;
    }

    return view;
}

std::unique_ptr<BaseNode> SourceFile::parse(Error* error) const {
    std::vector<Token> tokens = Lexer::lex_to_buffer(this, error);
    if (error->has_error())
        return nullptr;

    std::unique_ptr<BaseNode> root = Parser::parse(tokens, error);
    if (error->has_error())
        return nullptr;

    return root;
}

void SourceFile::analyze_lines() {
    DCHECK(m_lines.size() == 0);
    m_lines.push_back(0);

    const std::string::const_iterator
        begin = m_source.begin(),
        end = m_source.end();
    for (std::string::const_iterator iterator = begin; iterator != end; ++iterator) {
        char c = *iterator;
        size_t offset = iterator - begin;
        if (c == '\n' && iterator + 1 < end)
            m_lines.push_back(offset + 1);
        else if (c == '\r' && iterator + 2 < end && *(iterator + 1) == '\n')
            m_lines.push_back(offset + 2);
        else if (c == '\r')
            m_lines.push_back(offset + 1);
    }
}

}
