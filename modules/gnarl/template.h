
#ifndef GNARL_TEMPLATE_H_
#define GNARL_TEMPLATE_H_

#include <string>
#include <memory>

#include "gnarl/error.h"
#include "gnarl/lexer.h"
#include "gnarl/nodes.h"
#include "gnarl/scope.h"

namespace gnarl {

class Template final {
public:
    Template(std::string name, Scope* scope, Span span, const BlockNode* block);

    const std::string& name() const { return m_name; }
    const Span& span() const { return m_span; }
    const BlockNode* block() const { return m_block; }

    void invoke(Scope* scope, const BlockNode* block, std::string target_name, const Span& span, Error* error) const;

private:
    std::string m_name;
    Span m_span;
    const BlockNode* m_block;
    std::unique_ptr<const Scope> m_closure_scope;
};

}

#endif // GNARL_TEMPLATE_H_


