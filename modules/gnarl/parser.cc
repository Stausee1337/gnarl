
#include <memory>
#include <string>

#include "basic/assertions.h"
#include "gnarl/parser.h"

namespace gnarl {


using PrefixFn = std::unique_ptr<BaseNode>(Parser::*)();
using InfixFn = std::unique_ptr<BaseNode>(Parser::*)(std::unique_ptr<BaseNode> lhs);

struct TokInfo final {
    PrefixFn prefix;
    InfixFn infix;
    Precedence prec;
};

const TokInfo Parser::expression_table[] = {
    {nullptr, nullptr, Precedence::None}, // Error
    {nullptr, nullptr, Precedence::None}, // EOS

    {&Parser::parse_literal, nullptr, Precedence::None}, // String
    {&Parser::parse_literal, nullptr, Precedence::None}, // Integer

    {&Parser::parse_identifier_or_call, nullptr, Precedence::None}, // Identifier
    {nullptr, nullptr, Precedence::None}, // If
    {nullptr, nullptr, Precedence::None}, // Else
    {&Parser::parse_literal, nullptr, Precedence::None}, // True
    {&Parser::parse_literal, nullptr, Precedence::None}, // False

    {nullptr, &Parser::parse_assign_operator, Precedence::Assignment}, // Equal
    {nullptr, &Parser::parse_binary_operator, Precedence::Addition}, // Plus
    {nullptr, &Parser::parse_binary_operator, Precedence::Addition}, // Minus
    {nullptr, &Parser::parse_assign_operator, Precedence::Assignment}, // PlusEquals
    {nullptr, &Parser::parse_assign_operator, Precedence::Assignment}, // MinusEquals
    {nullptr, &Parser::parse_binary_operator, Precedence::Equality}, // EqualEqual
    {nullptr, &Parser::parse_binary_operator, Precedence::Equality}, // NotEqual
    {nullptr, &Parser::parse_binary_operator, Precedence::Comparison}, // LessEqual
    {nullptr, &Parser::parse_binary_operator, Precedence::Comparison}, // GreaterEqual
    {nullptr, &Parser::parse_binary_operator, Precedence::Comparison}, // LessThan
    {nullptr, &Parser::parse_binary_operator, Precedence::Comparison}, // GreaterThan
    {nullptr, &Parser::parse_binary_operator, Precedence::BooleanAnd}, // BooleanAnd
    {nullptr, &Parser::parse_binary_operator, Precedence::BooleanOr}, // BooleanOr
    {&Parser::parse_not, nullptr, Precedence::None}, // Bang
    {nullptr, &Parser::parse_dot, Precedence::Dot}, // Dot
    {nullptr, nullptr, Precedence::None}, // Comma

    {&Parser::parse_paren, nullptr, Precedence::None}, // LParen
    {nullptr, nullptr, Precedence::None}, // RParen
    {&Parser::parse_list, &Parser::parse_subscript, Precedence::Call}, // LBracket
    {nullptr, nullptr, Precedence::None}, // RBracket
    {&Parser::parse_block, nullptr, Precedence::None}, // LCurly
    {nullptr, nullptr, Precedence::None}, // RCurly

    {nullptr, nullptr, Precedence::None}, // UnknownOp

    {nullptr, nullptr, Precedence::None}, // LineComment
    {nullptr, nullptr, Precedence::None}, // SuffixComment
    {&Parser::parse_block_comments, nullptr, Precedence::None}, // BlockComment
};

std::unique_ptr<BaseNode> Parser::parse_file() {
    std::unique_ptr<BlockNode> block = std::make_unique<BlockNode>(BlockNode::Mode::Discard);

    while (!is_eof()) {
        std::unique_ptr<BaseNode> stmt = parse_statement();
        if (error->has_error())
            return std::unique_ptr<BlockNode>();
        if (!stmt)
            break;
        block->append(std::move(stmt));
    }

    if (error->has_error())
        return std::unique_ptr<BlockNode>();

    if (!is_eof()) {
        *error = Error(current().position(), "Unexpected here, exepcted newline");
        return std::unique_ptr<BlockNode>();
    }

    // TODO: assign comments 
    return block;
}

bool is_assignment(const BaseNode* node) {
    if (!node) return false;

    const BinaryOpNode* binary_op = node->as_binary_op();
    if (!binary_op) return false;

    TokenKind kind = binary_op->tok().kind();
    return kind == TokenKind::Equal || kind == TokenKind::PlusEquals || kind == TokenKind::MinusEquals;
}

std::unique_ptr<BaseNode> Parser::parse_statement() {
    if (matches(TokenKind::If))
        return parse_conditional();
    else if (matches(TokenKind::BlockComment))
        return parse_block_comment();

    std::unique_ptr<BaseNode> expression = parse_expression();
    if (expression && (expression->as_function_call() || is_assignment(expression.get())))
        return expression;
    if (error->has_error())
        return std::unique_ptr<BaseNode>();
    if (!expression)
        return expression;

    printf("Token Kind: %d\n", current().kind());

    *error = Error(!is_eof() ? current().span() : buffer.back().span(),
                  "Expecting assignment or function call");
    return std::unique_ptr<BaseNode>();
}

std::unique_ptr<BaseNode> Parser::parse_conditional() {
    const Token& token = bump();
    if (!expect(TokenKind::LParen, "Expected '(' after 'if'")) {
        return std::unique_ptr<BaseNode>();
    }

    std::unique_ptr<BaseNode> condition = parse_expression();
    if (error->has_error())
        return std::unique_ptr<BaseNode>();
    if (is_assignment(condition.get())) {
        *error = Error(condition.get(), "Assignment not allowed in 'if'");
        return std::unique_ptr<BaseNode>();
    }

    if (!expect(TokenKind::RParen, "Expected ')' after condition of 'if'"))
        return std::unique_ptr<BaseNode>();

    if (!matches(TokenKind::LCurly)) {
        *error = Error(current().position(), "Expected '{' to start 'if' block");
        return std::unique_ptr<BaseNode>();
    }

    std::unique_ptr<BlockNode> if_branch = parse_block(BlockNode::Mode::Discard);
    if (error->has_error())
        return std::unique_ptr<BaseNode>();

    std::unique_ptr<ConditionalNode> conditional = std::make_unique<ConditionalNode>(
            token, std::move(condition), std::move(if_branch));

    if (matches(TokenKind::Else)) {
        if (is_eof()) {
            *error = Error(current().span(), "Unexpected end of file in list");
            return std::unique_ptr<BaseNode>();
        }

        bump();
        std::unique_ptr<BaseNode> else_branch;

        if (matches(TokenKind::If))
            else_branch = parse_conditional();
        else
            else_branch = parse_block(BlockNode::Mode::Discard);

        if (error->has_error())
            return std::unique_ptr<BaseNode>();
        conditional->set_else_branch(std::move(else_branch));
    }

    return conditional;
}

std::unique_ptr<BaseNode> Parser::parse_expression(Precedence min_prec) {
    if (is_eof())
        return std::unique_ptr<BaseNode>();

    auto lhs = parse_prefix_expression();
    if (error->has_error())
        return std::unique_ptr<BaseNode>();

    if (is_eof())
        return lhs;

    TokInfo info = expression_table[(uint)current().kind()];

    while (info.infix != nullptr && !is_eof()) {
        if (info.prec < min_prec)
            break;
        lhs = (this->*(info.infix))(std::move(lhs));
        if (is_eof()) break;
        info = expression_table[(uint)current().kind()];
    }

    return lhs;
}

std::unique_ptr<BaseNode> Parser::parse_prefix_expression() {
    const Token& token = current();

    auto prefix = expression_table[(uint)token.kind()].prefix;
    if (prefix == nullptr) {
        *error = Error(token.position(), "Unexpected token '" + std::string(token.value()) + "'");
        return std::unique_ptr<BaseNode>();
    }

    return (this->*(prefix))();
}

std::unique_ptr<BaseNode> Parser::parse_not() {
    const Token& token = bump();
    auto rhs = parse_expression(Precedence::Prefix + 1);
    if (!rhs) {
        if (error->has_error())
            return std::unique_ptr<BaseNode>();
        *error = Error(token.position(), "Expected right-hand-side for '!'");
        return std::unique_ptr<BaseNode>();
    }

    return std::make_unique<UnaryOpNode>(token, std::move(rhs));
}

std::unique_ptr<BaseNode> Parser::parse_literal() {
    return std::make_unique<LiteralNode>(bump());
}

std::unique_ptr<BaseNode> Parser::parse_identifier_or_call() {
    const Token& token = bump();
    if (!matches(TokenKind::LParen))
        return std::make_unique<IdentifierNode>(token);

    auto list = parse_comma_seperated_list(TokenKind::RParen, false);
    if (error->has_error())
        return std::unique_ptr<BaseNode>();

    std::unique_ptr<BlockNode> block;
    if (matches(TokenKind::LCurly)) {
        block = parse_block(BlockNode::Mode::Discard);
        if (error->has_error())
            return std::unique_ptr<BaseNode>();
    }

    return std::make_unique<FunctionCallNode>(token, std::move(list), std::move(block));
}

std::unique_ptr<BaseNode> Parser::parse_paren() {
    bump();
    auto expr = parse_expression();
    if (error->has_error())
        return std::unique_ptr<BaseNode>();
    if (!expect(TokenKind::RParen, "Expected ')'"))
        return std::unique_ptr<BaseNode>();
    return expr;
}

std::unique_ptr<BaseNode> Parser::parse_list() {
    auto list = parse_comma_seperated_list(TokenKind::RBracket, true);
    if (error->has_error())
        return std::unique_ptr<BaseNode>();
    return list;
}

std::unique_ptr<BaseNode> Parser::parse_block() {
    auto block = parse_block(BlockNode::Mode::Return);
    if (error->has_error())
        return std::unique_ptr<BaseNode>();
    return block;
}

std::unique_ptr<BaseNode> Parser::parse_block_comment() {
    return std::make_unique<BlockCommentNode>(bump());
}

std::unique_ptr<BaseNode> Parser::parse_block_comments() {
    while (matches(TokenKind::BlockComment))
        parse_block_comment();
    return parse_prefix_expression();
}

std::unique_ptr<BaseNode> Parser::parse_binary_operator(std::unique_ptr<BaseNode> lhs) {
    const Token& token = bump();

    auto rhs = parse_expression(expression_table[(uint)token.kind()].prec + 1);
    if (!rhs) {
        if (error->has_error())
            return std::unique_ptr<BaseNode>();
        *error = Error(token.position(), "Exepcted right-hand-side for '" + std::string(token.value()) + "'");
        return std::unique_ptr<BaseNode>();
    }

    return std::make_unique<BinaryOpNode>(token, std::move(lhs), std::move(rhs));
}

std::unique_ptr<BaseNode> Parser::parse_assign_operator(std::unique_ptr<BaseNode> lhs) {
    if (lhs->as_identifier() == nullptr && lhs->as_accessor() == nullptr) {
        *error = Error(lhs.get(), "The left-hand-side of an assignment must be an indentifier, array access or socpe access");
        return std::unique_ptr<BaseNode>();
    }

    const Token& token = bump();
    auto rhs = parse_expression(Precedence::Assignment + 1);
    if (!rhs) {
        if (error->has_error())
            return std::unique_ptr<BaseNode>();
        *error = Error(token.position(), "Exepcted right-hand-side for assignment");
        return std::unique_ptr<BaseNode>();
    }

    return std::make_unique<BinaryOpNode>(token, std::move(lhs), std::move(rhs));
}

std::unique_ptr<BaseNode> Parser::parse_dot(std::unique_ptr<BaseNode> lhs) {
    bump();

    auto base = lhs->as_identifier();
    if (base == nullptr) {
        // TODO: add "sorry-help-text"
        *error = Error(base, "May only use '.' for identifiers");
        return std::unique_ptr<BaseNode>();
    }

    auto rhs = parse_expression(Precedence::Dot);
    if (!rhs || rhs->as_identifier() == nullptr) {
        if (error->has_error())
            return std::unique_ptr<BaseNode>();
        // TODO: add "good-bad-help-text"
        *error = Error(base, "Expected identifier as right-hand-side of '.'");
        return std::unique_ptr<BaseNode>();
    }

    return std::make_unique<AccessorNode>(
        base->tok(),
        std::unique_ptr<IdentifierNode>(static_cast<IdentifierNode*>(rhs.release())));
}

std::unique_ptr<BaseNode> Parser::parse_subscript(std::unique_ptr<BaseNode> lhs) {
    bump();
    auto base = lhs->as_identifier();
    if (base == nullptr) {
        // TODO: add "sorry-help-text"
        *error = Error(base, "May only subscript identifiers");
        return std::unique_ptr<BaseNode>();
    }

    auto rhs = parse_expression();
    if (error->has_error())
        return std::unique_ptr<BaseNode>();
    if (!expect(TokenKind::RBracket, "Expecting ']' after subscript"))
        return std::unique_ptr<BaseNode>();

    return std::make_unique<AccessorNode>(base->tok(), std::move(rhs));
}

std::unique_ptr<BlockNode> Parser::parse_block(BlockNode::Mode mode) {
    std::unique_ptr<BlockNode> block = std::make_unique<BlockNode>(mode, bump());
    while (!matches(TokenKind::RCurly)) {
        std::unique_ptr<BaseNode> stmt = parse_statement();
        if (error->has_error())
            return std::unique_ptr<BlockNode>();
        block->append(std::move(stmt));
    }
    block->set_end(bump());

    return block;
}

std::unique_ptr<ListNode> Parser::parse_comma_seperated_list(TokenKind end_token, bool allow_trailing_comma) {
    std::unique_ptr<ListNode> list = std::make_unique<ListNode>(bump());

    bool had_comma = !matches(end_token);
    while (!matches(end_token)) {
        if (!had_comma) {
            *error = Error(current().position(), "Expected comma between items");
            return std::unique_ptr<ListNode>();
        }

        std::unique_ptr<BaseNode> expr;
        if (matches(TokenKind::BlockComment))
            expr = parse_block_comment();
        else
            expr = parse_expression(Precedence::BooleanOr);

        if (error->has_error())
            return std::unique_ptr<ListNode>();

        if (is_eof()) {
            *error = Error(list.get(), "Unexpected end of file in list");
            return std::unique_ptr<ListNode>();
        }

        if (expr->as_block_comment())
            had_comma = allow_trailing_comma;
        else
            had_comma = bump_if(TokenKind::Comma);

        list->append(std::move(expr));
    }
    if (had_comma && !allow_trailing_comma) {
        *error = Error(current().position(), "Trailing comma");
        return std::unique_ptr<ListNode>();
    }

    list->set_end(bump());

    return list;
}

const Token& Parser::bump() {
    DCHECK(buffer.size());

    if (cursor >= (ssize_t)buffer.size())
        ABORT("bump() on eof parser");

    const Token& old_token = buffer[cursor];
    TokenKind current_kind;
    do {
        const Token& current = buffer[++cursor];
        switch (current_kind = current.kind()) {
            case TokenKind::LineComment:
                line_commment_tokens.push_back(current);
                break;
            case TokenKind::SuffixComment:
                suffix_commment_tokens.push_back(current);
                break;
            default:
                break;
        }
    } while (current_kind == TokenKind::LineComment || current_kind == TokenKind::SuffixComment);

    return old_token;
}

bool Parser::bump_if(TokenKind kind) {
    bool matched = matches(kind);
    if (matched) bump();
    return matched;
}

bool Parser::matches(TokenKind kind) {
    return !is_eof() && current().kind() == kind;
}

bool Parser::expect(TokenKind kind, std::string_view err_msg) {
    if (!bump_if(kind)) {
        *error = Error(current().position(), std::string(err_msg));
        return false;
    }
    return true;
}

std::unique_ptr<BaseNode> Parser::parse(const std::vector<Token>& buffer, Error* error) {
    if (!buffer.size())
        return std::make_unique<BlockNode>(BlockNode::Mode::Discard);

    Parser p(buffer, error);
    p.bump();
    return p.parse_file();
}

std::unique_ptr<BaseNode> Parser::parse_expression(const std::vector<Token>& buffer, Error* error) {
    if (!buffer.size())
        return std::unique_ptr<BaseNode>();
    Parser p(buffer, error);
    p.bump();
    return p.parse_expression();
}


}
