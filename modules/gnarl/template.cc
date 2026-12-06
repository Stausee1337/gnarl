
#include <memory>

#include "basic/format.h"
#include "gnarl/scope.h"
#include "gnarl/template.h"
#include "gnarl/error.h"
#include "gnarl/value.h"

namespace gnarl {

Template::Template(std::string name, Scope* scope, Span span, const BlockNode* block) 
    : m_name(name), m_span(span) {
    m_block = block;
    m_closure_scope = scope->make_closure();
}

void Template::invoke(Scope* base_scope, const BlockNode& block, std::string target_name, const Span& span, Error* error) const {
    {
        const SourceFile* file = base_scope->file();
        const Position& position = span.start();

        if (file == nullptr) {
            print("at unknown: invoke template {} with target name {}\n",
                  position.lineno(),
                  position.column(),
                  m_name,
                  target_name
            );
        } else {
            print("at {}:{}:{}: invoke template {} with target name {}\n",
                  file->path().string(),
                  position.lineno(),
                  position.column(),
                  m_name,
                  target_name
            );
        }
    }
    // TODO: call tracing
    std::unique_ptr<Scope> invoker_scope = std::make_unique<Scope>(base_scope);
    block.evaluate_in_scope(invoker_scope.get(), error);
    if (error->has_error())
        return;

    std::unique_ptr<Scope> owned_scope = std::make_unique<Scope>(m_closure_scope.get(), base_scope);
    // TODO: Provide reference to template callsite scope `base_scope`
    owned_scope->set_value("target_name", Value(nullptr, std::move(target_name)));
    owned_scope->set_value("invoker", Value(&block, std::move(invoker_scope)));
    m_block->evaluate_in_scope(owned_scope.get(), error);
}

}

