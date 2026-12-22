#include <type_traits>
#include <unordered_set>
#include <algorithm>

#include "gnarl/builder.h"
#include "gnarl/build_nodes.h"
#include "gnarl/build_root.h"
#include "gnarl/workspace.h"

namespace gnarl {

std::optional<Builder> Builder::initialize(Error* error) {
    Path gnarlfile("//.gnarl");
    std::optional<ResolvedPath> resolved =
        Workspace::current()->path_access().resolve(gnarlfile, "//", Span(), error);
    if (!resolved)
        return std::nullopt;

    bool exists = false;
    if (!Workspace::current()->path_access().exists(
            *resolved, &exists, Span(), error))
        return std::nullopt;
    if (!exists) {
        *error = Error(Span(), "Missing .gnarl file in source directory", "Please create a .gnarl file in the source directory");
        return std::nullopt;
    }

    std::unique_ptr<SourceFile> source_file = SourceFile::load(SourceFile::Other, gnarlfile, error);
    if (error->has_error())
        return std::nullopt;
    DCHECK(source_file);
    Workspace::current()->record_input_file(source_file->path());

    std::unique_ptr<BaseNode> body = source_file->parse(error);
    if (error->has_error())
        return std::nullopt;

    Scope& globals = Workspace::current()->globals();
    std::unique_ptr<Scope> owned_scope = std::make_unique<Scope>(globals , *source_file.get(), nullptr);

    body->evaluate(owned_scope.get(), error);
    if (error->has_error())
        return std::nullopt;

    owned_scope->merge_into(globals, Scope::MergeOptions{}, Span(), error);

    return Builder(
        Workspace::current(), std::move(source_file), std::move(body));
}

std::vector<const TargetNode*> Builder::target_nodes() const {
    std::vector<const TargetNode*> targets;
    for (const auto& [root_path, root] : m_workspace->build_roots()) {
        (void)root_path;
        for (const auto& [name, node] : root->nodes()) {
            (void)name;
            if (const TargetNode* target = node->as_target_node())
                targets.push_back(target);
        }
    }
    std::sort(targets.begin(), targets.end(), [](const auto* lhs, const auto* rhs) {
        return lhs->identity().canonical_label < rhs->identity().canonical_label;
    });
    return targets;
}

std::vector<const ConfigNode*> Builder::config_nodes() const {
    std::vector<const ConfigNode*> configs;
    for (const auto& [root_path, root] : m_workspace->build_roots()) {
        (void)root_path;
        for (const auto& [name, node] : root->nodes()) {
            (void)name;
            if (const ConfigNode* config = node->as_config_node())
                configs.push_back(config);
        }
    }
    std::sort(configs.begin(), configs.end(), [](const auto* lhs, const auto* rhs) {
        return lhs->identity().canonical_label < rhs->identity().canonical_label;
    });
    return configs;
}

template<typename T>
bool Builder::resolve_pointer(LabelPointer<T>& pointer, BuildRoot& root, Error* error) {
    using Node = std::remove_pointer_t<decltype(pointer.ptr())>;

    if (pointer.initialized())
        return true;

    const Label& label = pointer.label();
    DependencyNode* dependency = root.get_node(label.name());
    if (dependency == nullptr) {
        *error = Error(label.span(),
                       "Missing node '" + label.name() + "'",
                       "The label does not name a node in the referenced build root");
        return false;
    }

    constexpr bool is_config_node = std::is_same_v<Node, ConfigNode>;
    if ((bool)(dependency->as_config_node()) != is_config_node) {
        *error = Error(label.span(),
                       "Node '" + label.name() + "' has the wrong type",
                       "The label is used where a different node type is required");
        return false;
    }

    pointer.initialize(static_cast<Node*>(dependency));
    return true;
}

template<typename T>
bool Builder::resolve_or_defer(
    LabelPointer<T>& pointer,
    BuildRoot& root,
    std::deque<DeferredLabelPointer>& deferred,
    Error* error) {
    if (pointer.initialized())
        return true;

    if (PathEq{}(pointer.label().target_root(), root.path()))
        return resolve_pointer(pointer, root, error);

    // Workspace owns each loaded root, so these slots remain stable until resolution ends.
    deferred.emplace_back(&pointer);
    return true;
}

bool Builder::resolve_config(
    ConfigNode* node,
    BuildRoot& root,
    std::deque<DeferredLabelPointer>& deferred,
    Error* error) {
    for (auto& pointer : node->configs()) {
        if (!resolve_or_defer(pointer, root, deferred, error))
            return false;
    }
    return true;
}

bool Builder::resolve_target(
    TargetNode* node,
    BuildRoot& root,
    std::deque<DeferredLabelPointer>& deferred,
    Error* error) {
    auto resolve_target_pointers = [&](auto& pointers) {
        for (auto& pointer : pointers) {
            if (!resolve_or_defer(pointer, root, deferred, error))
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
    m_graph.reset();
    m_effective_configs.reset();

    BuildRoot* initial_root = workspace->get_or_load_build_root(root, error);
    if (error->has_error())
        return;
    if (initial_root == nullptr)
        return;

    std::deque<BuildRoot*> pending_roots;
    std::unordered_set<BuildRoot*> queued_roots;
    std::deque<DeferredLabelPointer> deferred_pointers;
    pending_roots.push_back(initial_root);
    queued_roots.insert(initial_root);

    while ((!pending_roots.empty() || !deferred_pointers.empty()) && !error->has_error()) {
        while (!pending_roots.empty() && !error->has_error()) {
            BuildRoot* current_root = pending_roots.front();
            pending_roots.pop_front();

            for (const auto& entry : current_root->nodes()) {
                DependencyNode* node = entry.second.get();
                ConfigNode* config_node = node->as_config_node();
                TargetNode* target_node = node->as_target_node();
                if (config_node) {
                    if (!resolve_config(config_node, *current_root, deferred_pointers, error))
                        return;
                } else if (target_node) {
                    if (!resolve_target(target_node, *current_root, deferred_pointers, error))
                        return;
                } else {
                    DCHECK(false);
                }
            }

        }

        while (!deferred_pointers.empty() && !error->has_error()) {
            DeferredLabelPointer deferred = deferred_pointers.front();
            deferred_pointers.pop_front();
            bool resolved = std::visit([&](auto* pointer) {
                const Label& label = pointer->label();
                BuildRoot* target_root = workspace->get_or_load_build_root(
                    label.target_root(), label.span(), error);
                if (target_root == nullptr || error->has_error())
                    return false;

                if (queued_roots.insert(target_root).second)
                    pending_roots.push_back(target_root);

                return resolve_pointer(*pointer, *target_root, error);
            }, deferred);
            if (!resolved)
                return;
        }
    }

    if (error->has_error())
        return;
    std::optional<ResolvedBuildGraph> graph =
        ResolvedBuildGraph::create(target_nodes(), config_nodes(), error);
    if (!graph)
        return;

    std::optional<EffectiveConfigPlan> effective_configs =
        EffectiveConfigPlan::create(*graph, *workspace, error);
    if (!effective_configs)
        return;

    m_graph = std::move(graph);
    m_effective_configs = std::move(effective_configs);
}

}
