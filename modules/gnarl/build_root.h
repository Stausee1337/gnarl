
#ifndef GNARL_BUILD_ROOT_H_
#define GNARL_BUILD_ROOT_H_

#include <string_view>
#include <string>
#include <memory>
#include <unordered_map>
#include "gnarl/build_nodes.h"
#include "gnarl/workspace.h"

namespace gnarl {

class BuildRoot final {
public:
    using NodeMap = std::unordered_map<std::string, std::unique_ptr<DependencyNode>>;

    void add_node(std::unique_ptr<DependencyNode> node, Error* error) {
        const std::string& name = node->label().name();
        auto found = m_nodes.find(name);
        if (found != m_nodes.end()) {
            *error = Error(node->span(),
                           "Duplicate node label '" + name + "'",
                           "The label '" + name + "' is already defined in this build root. Node labels must be unique within a build root.");
            return;
        }

        m_nodes.emplace(name, std::move(node));
    }

    DependencyNode* get_node(std::string_view label) {
        auto found = m_nodes.find(std::string(label));
        return found == m_nodes.end() ? nullptr : found->second.get();
    }

    const DependencyNode* get_node(std::string_view label) const {
        auto found = m_nodes.find(std::string(label));
        return found == m_nodes.end() ? nullptr : found->second.get();
    }

    const NodeMap& nodes() const { return m_nodes; }
    const Path& path() const { return m_path; }

    Scope& owned_scope() { return *m_file_data.scope; }

    explicit BuildRoot(Path path, EvaluatedSourceFile file_data)
        : m_path(std::move(path)),
        m_file_data(std::move(file_data))
    {}

private:
    friend class Workspace;

    Path m_path;
    EvaluatedSourceFile m_file_data;
    NodeMap m_nodes;
};

}

#endif // GNARL_BUILD_ROOT_H_

