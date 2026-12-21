#include "gnarl/build_nodes.h"

namespace gnarl {

ConfigNode* DependencyNode::as_config_node() {
    return nullptr;
}

TargetNode* DependencyNode::as_target_node() {
    return nullptr;
}

ConfigNode* ConfigNode::as_config_node() {
    return this;
}

TargetNode* TargetNode::as_target_node() {
    return this;
}

std::unique_ptr<ConfigNode> parse_config_node(
    std::string_view label,
    Scope* scope,
    Span origin,
    Error* error) {
    auto node = std::make_unique<ConfigNode>(std::string(label), origin);

    if (!parse_from_scope(&node->m_flags, scope, origin, error))
        return nullptr;
    if (!parse_optional(&node->m_configs, scope->get_value("configs"), origin, error, scope))
        return nullptr;
    if (!parse_optional(&node->m_visibility, scope->get_value("visibility"), origin, error))
        return nullptr;

    return node;
}

std::unique_ptr<TargetNode> parse_target_node(
    TargetNode::Type type,
    std::string_view label,
    Scope* scope,
    Span origin,
    Error* error) {
    auto node = std::make_unique<TargetNode>(type, std::string(label), origin);

    if (!parse_from_scope(&node->m_deps, scope, origin, error))
        return nullptr;
    if (!parse_from_scope(&node->m_dependent_configs, scope, origin, error))
        return nullptr;
    if (!parse_from_scope(&node->m_general, scope, origin, error))
        return nullptr;

    switch (type) {
        case TargetNode::Action:
        case TargetNode::ActionForeach:
            if (!parse_from_scope(&node->m_flags, scope, origin, error))
                return nullptr;
            if (!parse_from_scope(&node->m_action, scope, origin, error))
                return nullptr;
            if (scope->get_value("outputs") == nullptr) {
                *error = Error(origin, "Action has no outputs",
                               "If you have no outputs, the build system cannot tell when your script needs to be run");
                return nullptr;
            }
            if (scope->get_value("script") == nullptr) {
                *error = Error(origin, "This target requires a 'script'");
                return nullptr;
            }
            break;
        case TargetNode::Copy:
            if (!parse_from_scope(&node->m_copy, scope, origin, error))
                return nullptr;
            if (scope->get_value("sources") == nullptr) {
                *error = Error(origin, "Copy target has no sources");
                return nullptr;
            }
            if (scope->get_value("outputs") == nullptr) {
                *error = Error(origin, "Copy target has no outputs");
                return nullptr;
            }
            break;
        case TargetNode::Executable:
        case TargetNode::LoadableModule:
        case TargetNode::SharedLibrary:
        case TargetNode::SourceSet:
        case TargetNode::StaticLibrary:
            if (!parse_from_scope(&node->m_flags, scope, origin, error))
                return nullptr;
            if (!parse_from_scope(&node->m_binary, scope, origin, error))
                return nullptr;
            break;
        case TargetNode::GeneratedFile:
            if (!parse_from_scope(&node->m_generated_file, scope, origin, error))
                return nullptr;
            if (scope->get_value("outputs") == nullptr) {
                *error = Error(origin, "Generated file has no outputs");
                return nullptr;
            }
            if (scope->get_value("contents") == nullptr && scope->get_value("data_keys") == nullptr) {
                *error = Error(origin,
                               "Generated file has no contents or data keys",
                               "Specify either 'contents' or 'data_keys'");
                return nullptr;
            }
            break;
        case TargetNode::Group:
            if (!parse_from_scope(&node->m_group, scope, origin, error))
                return nullptr;
            break;
    }

    return node;
}

}
