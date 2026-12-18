#ifndef GNARL_LABEL_H_
#define GNARL_LABEL_H_

#include <optional>
#include "basic/format.h"
#include "gnarl/lexer.h"
#include "gnarl/path_io.h"

namespace gnarl {

class Label final {
public:
    Label() = default;

    static std::optional<Label> parse(std::string_view path, Span origin, Error* error);

    const Span& span() const { return m_span; }

    const std::string& name() const { return m_name; }
    const Path& path() const { return m_path; }

    bool is_local() const { return !m_path.size(); }

private:
    Label(const Span& span, Path path, std::string name)
        : m_span(span),
        m_path(path),
        m_name(name)
    {
        basic::print("Parsed label: {}:{}\n", m_path.string(), m_name);
    }

    Span m_span;
    Path m_path;
    std::string m_name;
};

}

#endif // GNARL_LABEL_H_
