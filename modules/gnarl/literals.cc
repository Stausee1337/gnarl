
#include <sstream>
#include <string>
#include <variant>
#include <iterator>

#include "basic/assertions.h"
#include "basic/integer.h"
#include "gnarl/error.h"
#include "gnarl/lexer.h"
#include "gnarl/parser.h"
#include "gnarl/value.h"
#include "gnarl/scope.h"
#include "gnarl/nodes.h"

namespace gnarl {
    
std::string expand_string_literal(const Token& token, const Scope* scope, Error* error);

Value LiteralNode::evaluate(Scope* scope, Error* error) const {
    switch (m_tok.kind()) {
        case TokenKind::True:
            return Value(this, true);
        case TokenKind::False:
            return Value(this, false);
        case TokenKind::Integer:
        {
            const std::string_view& value = m_tok.value();
            if ((value.starts_with("0") && value.size() > 1) || value.starts_with("-0")) {
                if (value == "-0")
                    *error = Error(get_span(), "Negative zero doesn't make sense");
                else
                    *error = Error(get_span(), "Leading zeros not allowed");
                return Value();
            }
            int64_t result;
            if (!basic::i64_from_ascii(value.data(), value.size(), &result)) {
                *error = Error(get_span(), "This doesn't look like an integer");
                return Value();
            }
            return Value(this, result);
        }
        case TokenKind::String:
        {
            std::string strval = expand_string_literal(m_tok, scope, error);
            if (error->has_error())
                return Value();
            Value v(this, std::move(strval));
            return v;
        }
        default:
            ABORT("invalid token kind in LiteralNode");
    }
}

bool hexdigit(char c, char* result) {
    if (c >= '0' && c <= '9') {
        *result |= (c - '0');
        return true;
    }
    if (c >= 'A' && c <= 'F') {
        *result |= (c - 'A') + 10;
        return true;
    }
    if (c >= 'a' && c <= 'f') {
        *result |= (c - 'a') + 10;
        return true;
    }

    return false;
}

class StringParser final {
public:
    struct Segment final {
        enum Kind {
            Data,
            InterpolatedIdent,
            InterpolatedExpr,
            End,
        };

        static Segment data(Position position, std::string_view text) {
            return Segment(Kind::Data, position, text);
        }

        static Segment interpolated_ident(Position position, std::string_view text) {
            return Segment(Kind::InterpolatedIdent, position, text);
        }

        static Segment interpolated_expr(Position position, std::string_view text) {
            return Segment(Kind::InterpolatedExpr, position, text);
        }

        static Segment end() {
            return Segment(Kind::End, {}, {});
        }

        Kind kind() const { return m_kind; }
        const std::string_view& string() const { return m_string; }

        Span span() const {
            return Span(m_position, Position(nullptr, m_position.lineno(), m_position.column() + m_string.length()));
        }

    private:
        Segment(Kind kind, Position position, std::string_view string)
            : m_kind(kind),
            m_position(position),
            m_string(string)
        {}

        Kind m_kind;
        Position m_position;
        std::string_view m_string;
    };

    struct Iterator final {
        Iterator(Segment segment, StringParser* parser)
            : m_segment(segment),
            m_parser(parser)
        {}

        const Segment& operator*() const { return m_segment; }

        Iterator& operator++() {
            m_segment = m_parser->advance();
            return *this;
        }

        bool operator==(const Iterator& other) const {
            return m_parser == other.m_parser && m_segment.kind() == other.m_segment.kind();
        }

    private:
        Segment m_segment;
        StringParser* m_parser;
    };

    StringParser(const Token& token, Error* error)
        : position(token.position()),
        error(error)
    {
        std::string_view value = token.value();
        DCHECK(value.length() >= 2);

        literal = value;
        literal_end = std::prev(literal.end());
        current_char = std::next(literal.begin());
    }


    Iterator begin() {
        return Iterator(advance(), this);
    }

    Iterator end() {
        return Iterator(Segment::end(), this);
    }

private:
    enum State {
        Detect,
        Normal,
        Escape,
        SpecialDectect,
        ArbitraryChar,
        FormatFlat,
        FormatBlock,
        Done,
    };


    Segment advance() {
        using StateFn = State(StringParser::*)();
        constexpr StateFn functions[] = {
            &StringParser::detect,
            &StringParser::normal,
            &StringParser::escape,
            &StringParser::special_detect,
            &StringParser::arbitrary_char,
            &StringParser::format_flat,
            &StringParser::format_block,
        };

        if (current_char == literal_end)
            return  Segment::end();

        error_begin = current_char;

        State s = State::Detect;
        while (s < State::Done) {
            s = (this->*functions[s])();
        }

        if (error->has_error())
            return Segment::end();
        return m_segment;
    }

    State detect() {
        segment_begin = current_char;
        switch (*current_char) {
            case '\\':
                return State::Escape;
            case '$':
                return State::SpecialDectect;
            default:
                return State::Normal;
        }
    }

    State normal() {
        char c = *current_char;
        while (c != '\\' && c != '$' && current_char != literal_end) {
            c = *std::next(current_char);
            ++current_char;
        }

        m_segment = Segment::data(current_position(), current_string());
        return State::Done;
    }

    State escape() {
        char c = *std::next(current_char);
        if (c == '\\' || c == '$' || c == '"')
            segment_begin = std::next(current_char);
        else
            segment_begin = current_char;
        ++current_char;
        return State::Normal;
    }

    State special_detect() {
        ++current_char;
        segment_begin = current_char;
        if (current_char == literal_end) {
            make_error("$ at the end of string",
                       "I was expecting an identifier, 0xFF, or {...} after the $");
            return State::Done;
        }
        char c = *current_char;
        if (c == '{') {
            ++current_char;
            segment_begin = current_char;
            return State::FormatBlock;
        } else if (c == '0') {
            ++current_char;
            return State::ArbitraryChar;
        }
        return State::FormatFlat;
    }

    State arbitrary_char() {
#define error_out()                                                                 \
        do {                                                                        \
            make_error("Invalid hex character. Hex values must look like 0xFF");    \
            return State::Done; \
        } while (0)

#define is_end() (current_char == literal_end)

        char c = *current_char;
        if (is_end() || c != 'x')
            error_out();

        ++current_char;
        c = *current_char;
        if (is_end()) error_out();

        m_storage = 0;
        if (!hexdigit(c, &m_storage)) error_out();

        ++current_char;
        c = *current_char;
        if (is_end()) error_out();

        m_storage <<= 4;
        if (!hexdigit(c, &m_storage)) error_out();

        ++current_char;
        m_segment = Segment::data(current_position(), std::string_view(&m_storage, 1));

        return State::Done;
#undef is_end
#undef error_out
    }

    State format_flat() {
        char c = *current_char;
        if (!(isalpha(c) || c == '_')) {
            make_error("$ not followed by an identifier char",
                       "If you want a literal $ use \"\\$\"");
            return State::Done;
        }
        while ((isalnum(c) || c == '_') && current_char != literal_end) {
            c = *std::next(current_char);
            ++current_char;
        }
        m_segment = Segment::interpolated_ident(current_position(), current_string());
        return State::Done;
    }

    State format_block() {
        char c = *current_char;

        bool simple_identifier = true;
        while (current_char != literal_end && c != '}') {
            simple_identifier &= (isalnum(c) || c == '_');
            c = *std::next(current_char);
            ++current_char;
        }
        if (current_char == literal_end) {
            make_error("Unterminated ${...");
            return State::Done;
        }
        DCHECK(c == '}');

        if (simple_identifier)
            m_segment = Segment::interpolated_ident(current_position(), current_string());
        else
            m_segment = Segment::interpolated_expr(current_position(), current_string());
        ++current_char;
        return State::Done;
    }

    void make_error(std::string message, std::string help = std::string()) {
        size_t offset = std::distance(literal.begin(), error_begin);
        Position begin(position.file(), position.lineno(), position.column() + offset);


        size_t length = std::distance(error_begin, current_char);
        Span span(begin, Position(nullptr, begin.lineno(), begin.column() + length));
        *error = Error(span, message, help);
    }

    std::string_view current_string() {
        size_t offset = std::distance(literal.begin(), segment_begin);
        size_t length = std::distance(segment_begin, current_char);
        return literal.substr(offset, length);
    }

    Position current_position() {
        size_t offset = std::distance(literal.begin(), segment_begin);
        return Position(position.file(), position.lineno(), position.column() + offset);

    }

    Segment m_segment = Segment::end();
    Position position;
    Error* error;

    char m_storage;

    using CharIterator = std::string_view::const_iterator;
    std::string_view literal;
    CharIterator literal_end;
    CharIterator current_char;
    CharIterator segment_begin;
    CharIterator error_begin;
};

std::string expand_string_literal(const Token& token, const Scope* scope, Error* error) {
    StringParser p(token, error);

    std::stringstream result;

    for (auto seg : p) {
        switch (seg.kind()) {
            case StringParser::Segment::Data:
                result << seg.string();
                break;
            case StringParser::Segment::InterpolatedIdent:
            {
                const std::string_view& name = seg.string();
                const Value* value = scope->get_value(name);
                if (!value) {
                    *error = Error(seg.span(), "Undefined identifier in string expansion", "\"" + std::string(name) + "\" is currently not in scope");
                    return std::string();
                }
                result << value->stringify();
            }
            break;
            case StringParser::Segment::InterpolatedExpr:
            {
                std::string_view data = seg.string();
                std::vector<Token> tokens =  Lexer::sublex_to_buffer(seg.span().start(), data, error);
                if (error->has_error())
                    return std::string();

                // FIXME: some error messages in the parser refer to "file", retwrite to file/input
                // depending on a call to `parse`/`parse_expression` accordingly
                std::unique_ptr<BaseNode> expression = Parser::parse_expression(tokens, error);
                if (error->has_error())
                    return std::string();

                if (!(expression->as_identifier() || expression->as_accessor())) {
                    *error = Error(seg.span(),
                                   "Invalid string interpolation",
                                   "The thing inside the ${} must be an identifier ${foo},\n"
                                   "a scope accesss ${foo.bar} or a list access ${foo[0]}."); 
                    return std::string();
                }

                Value value = expression->evaluate(const_cast<Scope*>(scope), error);
                if (error->has_error())
                    return std::string();

                result << value.stringify();
            }
            break;
            default:
                break;
        }
    }

    if (error->has_error())
        return std::string();

    return result.str();
}

}

