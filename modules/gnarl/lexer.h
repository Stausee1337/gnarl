
#ifndef GNARL_LEXER_H_
#define GNARL_LEXER_H_

#include <optional>
#include <stdint.h>
#include <limits>
#include <string_view>
#include <vector>

#include "gnarl/source_file.h"

namespace gnarl {

class Error;

struct Position final {

    Position() = default;

    Position(const SourceFile* file, uint32_t lineno, uint32_t column)
        : m_file(file),
        m_lineno(lineno),
        m_column(column)
    {}

    const SourceFile* file() const {
        return m_file;
    }

    uint32_t lineno() const {
        return m_lineno;
    }

    uint32_t column() const {
        return m_column;
    }

private:
    const SourceFile* m_file = nullptr;
    uint32_t m_lineno;
    uint32_t m_column;
};

struct Span final {
    Span() = default;

    Span(const Position& start, const Position& end)
        : m_file(start.file() ? start.file() : end.file()),
        m_start_lineno(start.lineno()),
        m_start_column(start.column()),
        m_end_lineno(end.lineno()),
        m_end_column(end.column())
    {}

    const SourceFile* file() const {
        return m_file;
    }

    Position start() const {
        return Position(m_file, m_start_lineno, m_start_column);
    }

    Position end() const {
        return Position(m_file, m_end_lineno, m_end_column);
    }

private:
    const SourceFile* m_file = nullptr;
    uint32_t m_start_lineno;
    uint32_t m_start_column;

    uint32_t m_end_lineno;
    uint32_t m_end_column;

};

template <typename T>
struct Spanned {
    Spanned(T value) : m_value(value), m_span(Span())
    {}

    Spanned(T value, Span span) : m_value(value), m_span(span)
    {}

    const T& get() const { return m_value; }
    const Span& span() const { return m_span; }

private:
    T m_value;
    Span m_span;
};

enum class TokenKind {
    Error,
    EOS,

    String,
    Integer,

    Identifier,
    If,
    Else,
    True,
    False,

    Equal,
    Plus,
    Minus,
    PlusEquals,
    MinusEquals,
    EqualEqual,
    NotEqual,
    LessEqual,
    GreaterEqual,
    LessThan,
    GreaterThan,
    BooleanAnd,
    BooleanOr,
    Bang,
    Dot,
    Comma,

    LParen,
    RParen,
    LBracket,
    RBracket,
    LCurly,
    RCurly,

    UnknownOp,

    LineComment,
    SuffixComment,
    BlockComment,
};

struct Token {
    Token() = default;

    Token(TokenKind kind, std::string_view value, Position position)
        : m_kind(kind),
        m_value(value),
        m_position(position)
    { }

    TokenKind kind() const {
        return m_kind;
    }

    const std::string_view& value() const {
        return m_value;
    }

    const Position& position() const {
        return m_position;
    }

    Span span() const {
        return Span(position(), Position(nullptr, position().lineno(), position().column() + m_value.length()));
    }

private:
    friend class Lexer;

    TokenKind m_kind = TokenKind::Error;
    std::string_view m_value;
    Position m_position;
};

class Lexer final {
public:
    static std::vector<Token> lex_to_buffer(const SourceFile* source_file, Error* error);

    static std::vector<Token> sublex_to_buffer(const Position& start, std::string_view data, Error* error);

private:
    Lexer(const SourceFile* source_file, Error* error)
        : error(error),
        source(source_file->source()), 
        source_file(source_file)
    {}

    void lex(std::vector<Token>& buffer);

    Token lex_one_token();
    void eat_whitespace();
    Token lex_comment();
    Token lex_string_literal();
    Token lex_number_literal();
    Token lex_punct();
    Token lex_identifier_or_keyword();

    Token make_token(TokenKind kind) const;

    uint32_t column() const { return column_offset + (position() - bol) + 1; }
    Position current_position() const;
    Span token_span() const;
    bool at_start_of_line(size_t offset) const;

    void bump();
    bool is_eof() const;
    char next() const;

    size_t position() const { return m_position; }
    char current() const { return m_current; }

    char m_current = 0;

    uint32_t lineno = 1;
    size_t bol = 0;
    size_t tok_start = 0;
    size_t m_position = 0;
    uint32_t column_offset = 0;

    Error* error;
    std::string_view source;
    const SourceFile* source_file;

    std::optional<Token> previous;
};

}

#endif // GNARL_LEXER_H_

