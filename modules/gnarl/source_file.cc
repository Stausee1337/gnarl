
#include "basic/assertions.h"
#include "gnarl/source_file.h"
#include "gnarl/error.h"
#include "gnarl/parser.h"

namespace gnarl {

SourceFile::SourceFile(Origin origin, Path path, std::string source)
    : m_origin(origin),
    m_path(path),
    m_source(source) {
    analyze_lines();
}

std::unique_ptr<SourceFile> SourceFile::load(Origin origin, PathView path, Error* error) {
    std::string data = read_entire_file(normalize(path).c_str(), error);
    if (error->has_error())
        return nullptr;
    return std::make_unique<SourceFile>(origin, Path(path), data);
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

std::string read_entire_file(const char* filename, Error* error) {
    std::string result;

    FILE* file = fopen(filename, "r");
    long int fsize;

    if (file == NULL) goto failure;
    if (fseek(file, 0L, SEEK_END) != 0) goto failure;

    fsize = ftell(file);
    if (fsize == -1) goto failure;

    result.resize(fsize);
    if (fseek(file, 0L, SEEK_SET) != 0) goto failure;
    if (fread(result.data(), 1, fsize, file) == 0 && fsize > 0) goto failure;

    if (fclose(file) != 0) goto failure;

    return result;

failure:
    *error = Error("Could not read file: " + std::string(filename) + ": " + std::string(strerror(errno)));
    return std::string();
}

void write_file(const char* filename, std::string_view data, Error* error) {
    FILE* file = fopen(filename, "w");
    if (file == NULL) {
        *error = Error("Could not write file: " + std::string(filename) + ": " + std::string(strerror(errno)));
        return;
    }

    size_t written = fwrite(data.data(), 1, data.size(), file);
    if (written != data.size()) {
        *error = Error("Could not write file: " + std::string(filename) + ": " + std::string(strerror(errno)));
        fclose(file);
        return;
    }

    if (fclose(file) != 0) {
        *error = Error("Could not write file: " + std::string(filename) + ": " + std::string(strerror(errno)));
        return;
    }
}

}
