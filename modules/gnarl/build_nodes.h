
#ifndef GNARL_BUILD_NODE_H_
#define GNARL_BUILD_NODE_H_

#include <string>
#include <memory>
#include "gnarl/lexer.h"

namespace gnarl {

class BuildRoot final {
public:


private:
};

class DependencyNode {
public:
    enum Type : uint8_t {
        Config,

        Action,
        ActionForeach,
        Copy,
        Executable,
        GeneratedFile,
        Group,
        LoadableModule,
        SharedLibrary,
        SourceSet,
        StaticLibrary,

    };

protected:
    DependencyNode(Type type, std::string label, Span span)
        : m_type(type),
        m_label(std::move(label)),
        m_span(span)
    {}

    Type m_type;
    std::string m_label;
    Span m_span;
};

}

#endif // GNARL_BUILD_NODE_H_
