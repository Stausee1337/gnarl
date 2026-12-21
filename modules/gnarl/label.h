#ifndef GNARL_LABEL_H_
#define GNARL_LABEL_H_

#include <optional>
#include <string>
#include <utility>
#include "basic/format.h"
#include "gnarl/lexer.h"
#include "gnarl/path_io.h"

namespace gnarl {

class Scope;

class Label final {
public:
    Label() = default;

    // Labels are interpreted relative to the active build-root scope. A standalone scope
    // without a BuildRoot falls back to its source file directory.
    static Path declaration_root(const Scope& scope);
    static std::optional<Label> parse(
        std::string_view path,
        Span origin,
        PathView declaration_root,
        Error* error);

    const Span& span() const { return m_span; }

    const std::string& name() const { return m_name; }
    const Path& path() const { return m_path; }
    const Path& target_root() const { return m_target_root; }
    const std::string& spelling() const { return m_spelling; }

    bool is_local() const { return m_is_local; }

    bool same_identity(const Label& other) const {
        return m_target_root.string() == other.m_target_root.string()
            && m_name == other.m_name;
    }

private:
    Label(
        Span span,
        Path path,
        Path target_root,
        std::string name,
        std::string spelling,
        bool is_local)
        : m_span(span),
          m_path(std::move(path)),
          m_target_root(std::move(target_root)),
          m_name(std::move(name)),
          m_spelling(std::move(spelling)),
          m_is_local(is_local)
    { }

    Span m_span;
    Path m_path;
    Path m_target_root;
    std::string m_name;
    std::string m_spelling;
    bool m_is_local = false;
};

}

#endif // GNARL_LABEL_H_
