
#ifndef GNARL_BUILD_ROOT_H_
#define GNARL_BUILD_ROOT_H_

#include <string>
#include <memory>
#include <type_traits>
#include "gnarl/build_nodes.h"
#include "gnarl/workspace.h"

namespace gnarl {

class BuildRoot final {
public:
    static std::unique_ptr<BuildRoot> create(Workspace& workspace, PathView path, Error* error);

    template<typename T>
    requires std::is_base_of_v<DependencyNode, T>
    void add_node(DependencyNode::Type type, std::string_view label, Scope* scope, Span origin, Error* error) {
        auto found = m_nodes.find(std::string(label));
        if (found != m_nodes.end()) {
            *error = Error(origin, "Duplicate node label '" + std::string(label) + "'", "The label '" + std::string(label) + "' is already defined in this build root. Node labels must be unique within a build root.");
            return;
        }

        std::unique_ptr<T> node = T::create(type, label, scope, origin, error);
        if (error->has_error())
            return;
        m_nodes.emplace(std::string(label), std::move(node));
    }

    const Scope* import_from(PathView path,
                             const Scope* scope,
                             const Span& value_span,
                             const Span& call_span,
                             Error* error);

    Scope& owned_scope() { return *m_file_data.scope; }

    struct SourceFileData {
        const SourceFile& file;
        std::unique_ptr<Scope> scope;
        std::unique_ptr<BaseNode> body;
    };

    BuildRoot(Workspace& m_workspace, SourceFileData file_data)
        : m_workspace(m_workspace),
          m_file_data(std::move(file_data))
    {}

private:
    Workspace& m_workspace;
    SourceFileData m_file_data;

    std::unordered_map<Path, SourceFileData, PathHash, PathEq> m_import_cache;
    std::unordered_map<std::string, std::unique_ptr<DependencyNode>> m_nodes;
};

}

#endif // GNARL_BUILD_ROOT_H_

