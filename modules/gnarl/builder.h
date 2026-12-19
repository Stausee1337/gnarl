#ifndef GNARL_BUILDER_H_
#define GNARL_BUILDER_H_

#include <unordered_set>
#include <deque>

#include "gnarl/error.h"
#include "gnarl/scope.h"
#include "gnarl/label_pointer.h"
#include "gnarl/build_nodes.h"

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


    template<typename T>
    bool resolve_pointer(LabelPointer<T>& pointer, BuildRoot* current_root, Error* error);
    bool resolve_config(ConfigNode* node, BuildRoot* current_root, Error* error);
    bool resolve_target(TargetNode* node, BuildRoot* current_root, Error* error);

    std::unique_ptr<SourceFile> m_dotfile_file;
    std::unique_ptr<BaseNode> m_dotfile_body;

    std::deque<BuildRoot*> m_pending;
    std::unordered_set<BuildRoot*> m_resolved_roots;
};

}

#endif // GNARL_BUILDER_H_
