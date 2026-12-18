#ifndef GNARL_LABEL_H_
#define GNARL_LABEL_H_

#include "gnarl/lexer.h"

namespace gnarl {

class Label final {
public:
    Label() = default;

    static std::optional<Label> parse(std::string_view, Span origin, Error* error);

    const Span& span() const { return m_span; }

    std::string_view name() const { return m_name; }

private:
    Label(const Span& span, std::string_view name)
        : m_span(span),
        m_name(name)
    {}

    Span m_span;
    std::string_view m_name;
};

}

#endif // GNARL_LABEL_H_
