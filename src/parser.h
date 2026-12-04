#ifndef GNARL_PARSER_H_
#define GNARL_PARSER_H_

#include <memory>
#include <vector>

#include "error.h"
#include "nodes.h"
#include "token.h"


namespace gnarl {
struct TokInfo;

enum class Precedence : int8_t {
    None = -1,
    Lowest = 0,
    Assignment = 1,
    BooleanOr = 2,
    BooleanAnd = 3,

    Equality = 4,
    Comparison = 5,
    Addition = 6,
    Prefix = 7,
    Call = 8,
    Dot = 9,
};

constexpr bool operator<(Precedence lhs, Precedence rhs) {
    return static_cast<int>(lhs) < static_cast<int>(rhs);
}

constexpr Precedence operator+(Precedence precedence, int offset) {
    return static_cast<Precedence>(static_cast<int>(precedence) + offset);
}

class Parser final {
public:

    static std::unique_ptr<BaseNode> parse(const std::vector<Token>& buffer, Error* error);
    static std::unique_ptr<BaseNode> parse_expression(const std::vector<Token>& buffer, Error* error);

private:
    Parser(const std::vector<Token>& buffer, Error* error)
        : error(error),
        buffer(buffer)
    {}

    std::unique_ptr<BaseNode> parse_file();

    std::unique_ptr<BaseNode> parse_statement();
    std::unique_ptr<BaseNode> parse_conditional();

    std::unique_ptr<BaseNode> parse_expression(Precedence min_prec = Precedence::Lowest);
    std::unique_ptr<BaseNode> parse_prefix_expression();

    std::unique_ptr<BaseNode> parse_not();
    std::unique_ptr<BaseNode> parse_literal();
    std::unique_ptr<BaseNode> parse_identifier_or_call();
    std::unique_ptr<BaseNode> parse_paren();
    std::unique_ptr<BaseNode> parse_list();
    std::unique_ptr<BaseNode> parse_block();
    std::unique_ptr<BaseNode> parse_block_comment();
    std::unique_ptr<BaseNode> parse_block_comments();

    std::unique_ptr<BaseNode> parse_assign_operator(std::unique_ptr<BaseNode> lhs);
    std::unique_ptr<BaseNode> parse_binary_operator(std::unique_ptr<BaseNode> lhs);
    std::unique_ptr<BaseNode> parse_dot(std::unique_ptr<BaseNode> lhs);
    std::unique_ptr<BaseNode> parse_subscript(std::unique_ptr<BaseNode> lhs);

    std::unique_ptr<ListNode> parse_comma_seperated_list(TokenKind end_token, bool allow_trailing_comma);
    std::unique_ptr<BlockNode> parse_block(BlockNode::Mode mode);

    static const TokInfo expression_table[];

    const Token& current() const {
        return buffer[cursor];
    }

    const Token& bump();
    bool bump_if(TokenKind kind);
    bool matches(TokenKind kind);
    bool expect(TokenKind kind, std::string_view error_msg);

    bool is_eof() const {
        return cursor >= (ssize_t)buffer.size();
    }

    ssize_t cursor = -1;

    Error* error;
    const std::vector<Token>& buffer;
    std::vector<Token> line_commment_tokens;
    std::vector<Token> suffix_commment_tokens;
};

}

#endif // GNARL_PARSER_H_

