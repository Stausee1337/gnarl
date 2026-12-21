
#ifndef GNARL_SCOPE_H_
#define GNARL_SCOPE_H_

#include <string_view>
#include <map>
#include <unordered_map>

#include "gnarl/source_file.h"
#include "gnarl/value.h"

namespace gnarl {

class Workspace;
class Template;
class BuildRoot;

class Scope final {
public:
    using ValueMap = std::map<std::string_view, Value>;

    template<typename T = void>
    struct AttributeKey {};

    struct MergeOptions {
        bool mark_as_used;
        bool skip_private_variables;
        std::string_view disallow_clobbering{};
        std::vector<std::string> exclude_list{};
    };

    Scope(const Scope& globals, const SourceFile& file, BuildRoot* build_root);

    Scope(Scope* parent);
    Scope(const Scope* parent, Scope* base_scope = nullptr);

    Scope(const Scope&) = default;
    Scope& operator=(const Scope&) = default;

    const Scope* parent() const;
    // NOTE: detatch_from_parent must not be used with `FileScope`s
    void detatch_from_parent();

    void merge_into(Scope& scope, MergeOptions options, const Span& error_span, Error* error) const;
    std::unique_ptr<Scope> make_closure() const;

    bool has_value(std::string_view name) const;
    const Value* get_value(std::string_view name, bool counts_as_used = true) const;
    Value* get_value_mutable(std::string_view name);
    void mark_as_used(std::string_view name) const;

    void set_value(std::string_view name, Value&& value);

    ValueMap get_values() const;

    bool equals_current_values(const Scope& other) const;

    const Template* get_template(std::string_view name) const;
    void add_template(std::unique_ptr<Template> templ);
    std::unordered_map<std::string_view, const Template*> templates() const {
        return m_templates;
    }

    BuildRoot* build_root() const { return m_build_root; }
    BuildRoot* get_build_root() const;
    bool is_build_root() const { return get_build_root() != nullptr; }

    void add_attribute(const AttributeKey<>* key);

    template<typename T>
        requires(!std::is_same_v<T, void>)
    void set_attribute(const AttributeKey<T>* key, const T& value);

    template<typename T>
    void delete_attribute(const AttributeKey<T>* key);

    template<typename T>
        requires(!std::is_same_v<T, void>)
    const T* query_attribute(const AttributeKey<T>* key) const;

    bool query_attribute(const AttributeKey<>* key) const;

    const SourceFile& file() const;
    Scope* base_scope() const { return m_base_scope; }

private:
    Path declaration_root() const;
    void delete_attribute(uintptr_t key);
    void set_attribute(uintptr_t key, const void* value);
    const void* query_attribute(uintptr_t key) const;
    friend class Workspace;

    Scope() = default;

    struct ValueInfo {
        Value value;
        bool used;
    };
    using ValueInfoMap = std::map<std::string_view, ValueInfo>;

    const SourceFile* m_file = nullptr;

    BuildRoot* m_build_root = nullptr;
    Scope* m_mutable_parent = nullptr;
    const Scope* m_const_parent = nullptr;

    Scope* m_base_scope = nullptr;

    ValueInfoMap m_values;

    using TemplateMap = std::unordered_map<std::string_view, const Template*>;
    TemplateMap m_templates;

    using AttributeMap = std::unordered_map<uintptr_t, const void*>;
    AttributeMap m_attrs;
};


template<typename T>
    requires(!std::is_same_v<T, void>)
void Scope::set_attribute(const Scope::AttributeKey<T>* key, const T& value) {
    set_attribute((uintptr_t)key, (const void*)&value);
}

template<typename T>
void Scope::delete_attribute(const Scope::AttributeKey<T>* key) {
    delete_attribute((uintptr_t)key);
}

template<typename T>
    requires(!std::is_same_v<T, void>)
const T* Scope::query_attribute(const AttributeKey<T>* key) const {
    return (const T*)query_attribute((uintptr_t)key);
}

}


#endif // GNARL_SCOPE_H_

