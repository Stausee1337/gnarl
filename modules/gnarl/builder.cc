#include <type_traits>

#include "gnarl/builder.h"
#include "gnarl/build_nodes.h"
#include "gnarl/build_root.h"
#include "gnarl/workspace.h"

namespace gnarl {

std::optional<Builder> Builder::initialize(Error* error) {
    Path gnarlfile = normalize("//.gnarl");
    if (!pathexists(gnarlfile)) {
        *error = Error(Span(), "Missing .gnarl file in source directory", "Please create a .gnarl file in the source directory");
        return std::nullopt;
    }

    std::unique_ptr<SourceFile> source_file = SourceFile::load(SourceFile::Other, gnarlfile, error);
    if (error->has_error())
        return std::nullopt;
    DCHECK(source_file);

    std::unique_ptr<BaseNode> body = source_file->parse(error);
    if (error->has_error())
        return std::nullopt;

    Scope& globals = Workspace::current()->globals();
    std::unique_ptr<Scope> owned_scope = std::make_unique<Scope>(globals , *source_file.get(), nullptr);

    body->evaluate(owned_scope.get(), error);
    if (error->has_error())
        return std::nullopt;

    owned_scope->merge_into(globals, Scope::MergeOptions{}, Span(), error);

    return Builder(std::move(source_file), std::move(body));
}


template<typename T>
bool Builder::resolve_pointer(LabelPointer<T>& pointer, BuildRoot* current_root, Error* error) {
    Workspace* workspace = Workspace::current();
    using Node = std::remove_pointer_t<decltype(pointer.ptr())>;

    if (pointer.initialized())
        return true;

    const Label& label = pointer.label();
    Path current_path(current_root->owned_scope().file().path().parent());
    Path target_path = label.is_local()
        ? current_path
        : normalize(resolve_unique(label.path(), current_path));

    BuildRoot* target_root = current_root;
    if (!label.is_local()) {
        Path build_file(target_path);
        build_file += "BUILD.gn";
        if (!pathexists(build_file)) {
            *error = Error(label.span(),
                           "Missing build root '" + std::string(target_path.string()) + "'",
                           "The label refers to a directory without a BUILD.gn file");
            return false;
        }

        target_root = workspace->get_cached_build_root(target_path);
        if (target_root == nullptr) {
            target_root = workspace->get_or_load_build_root(target_path, error);
            if (error->has_error()) {
                error->append_span(label.span());
                return false;
            }
        }

        if (m_queued.insert(target_root).second)
            m_pending.push_back(target_root);
    }

    DependencyNode* dependency = target_root->get_node(label.name());
    if (dependency == nullptr) {
        *error = Error(label.span(),
                       "Missing node '" + label.name() + "'",
                       "The label does not name a node in the referenced build root");
        return false;
    }

    constexpr bool is_config_node = std::is_same_v<Node, ConfigNode>;
    if (dependency->as_config_node() && !is_config_node) {
        *error = Error(label.span(),
                       "Node '" + label.name() + "' has the wrong type",
                       "The label is used where a different node type is required");
        return false;
    }

    pointer.initialize(static_cast<Node*>(dependency));
    return true;
}

bool Builder::resolve_config(ConfigNode* node, BuildRoot* current_root, Error* error) {
    for (auto& pointer : node->configs()) {
        if (!resolve_pointer(pointer, current_root, error))
            return false;
    }
    return true;
}

bool Builder::resolve_target(TargetNode* node, BuildRoot* current_root, Error* error) {
    auto resolve_target_pointers = [&](auto& pointers) {
        for (auto& pointer : pointers) {
            if (!resolve_pointer(pointer, current_root, error))
                return false;
        }
        return true;
    };

    if (!resolve_target_pointers(node->deps().data_deps)
        || !resolve_target_pointers(node->deps().deps)
        || !resolve_target_pointers(node->deps().public_deps)
        || !resolve_target_pointers(node->dependent_configs().all_dependent_configs)
        || !resolve_target_pointers(node->dependent_configs().public_configs)
        || !resolve_target_pointers(node->general().configs)
        || !resolve_target_pointers(node->generated_file().walk_deps))
        return false;
    return true;
}

void Builder::resolve_node_tree(PathView root, Error* error) {
    Workspace* workspace = Workspace::current();
    DCHECK(workspace);

    BuildRoot* initial_root = workspace->get_or_load_build_root(root, error);
    if (error->has_error())
        return;

    m_pending.push_back(initial_root);
    m_queued.insert(initial_root);

    while (!m_pending.empty() && !error->has_error()) {
        BuildRoot* current_root = m_pending.front();
        m_pending.pop_front();

        for (const auto& entry : current_root->nodes()) {
            DependencyNode* node = entry.second.get();
            ConfigNode* config_node = node->as_config_node();
            TargetNode* target_node = node->as_target_node();
            if (config_node) {
                if (!resolve_config(node->as_config_node(), current_root, error))
                    return;
            } else if (target_node) {
                if (!resolve_target(target_node, current_root, error))
                    return;
            } else {
                DCHECK(false);
            }
        }
    }

    basic::print("Resolved {} build roots\n", m_queued.size());
}

}
