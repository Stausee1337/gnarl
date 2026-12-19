#ifndef GNARL_BUILDER_H_
#define GNARL_BUILDER_H_

#include "gnarl/error.h"
#include "gnarl/scope.h"

namespace gnarl {

class Builder final {
public:
    static std::optional<Builder> initialize(Error* error);

    void resolve_node_tree(PathView root, Error* error);

private:
    Builder(std::unique_ptr<SourceFile> dotfile_file, std::unique_ptr<BaseNode> dotfile_body)
        : m_dotfile_file(std::move(dotfile_file)),
          m_dotfile_body(std::move(dotfile_body))
    {}

    std::unique_ptr<SourceFile> m_dotfile_file;
    std::unique_ptr<BaseNode> m_dotfile_body;
};

}

#endif // GNARL_BUILDER_H_
