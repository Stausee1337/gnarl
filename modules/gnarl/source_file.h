#ifndef GNARL_INPUT_FILE_H_
#define GNARL_INPUT_FILE_H_

#include <string>
#include <vector>
#include <memory>
#include "gnarl/path_io.h"

namespace gnarl {

class Error;
class BaseNode;

class SourceFile final {
public:
    enum Origin {
        Import,
        BuildRoot,
        Other,
    };

    SourceFile(Origin type, Path path, std::string source);

    SourceFile(const SourceFile&) = delete;
    const SourceFile& operator=(const SourceFile&) = delete;

    SourceFile(SourceFile&&) = default;
    SourceFile& operator=(SourceFile&&) = default;

    static std::unique_ptr<SourceFile> load(Origin type, PathView path, Error* error);

    bool is_empty() const {
        return m_source.empty();
    }

    const std::string& source() const { return m_source; }
    const Path& path() const { return m_path; }
    Origin origin() const { return m_origin; }

    std::unique_ptr<BaseNode> parse(Error* error) const;

    std::string_view get_line(size_t lineno) const;

private:
    void analyze_lines();

    Origin m_origin;
    Path m_path;
    std::string m_source;
    std::vector<size_t> m_lines;
};

std::string read_entire_file(const char* filename, Error* error);
void write_file(const char* filename, std::string_view data, Error* error);

}

#endif // GNARL_INPUT_FILE_H_

