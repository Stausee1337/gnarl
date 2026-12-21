#ifndef GNARL_CONVERSIONS_H_
#define GNARL_CONVERSIONS_H_

#include <concepts>
#include <string>
#include <vector>

#include "gnarl/error.h"
#include "gnarl/label_pointer.h"
#include "gnarl/scope.h"
#include "gnarl/value.h"

namespace gnarl {

struct ActionVars;
struct BinaryVars;
struct CommonDeps;
struct CommonFlags;
struct CopyVars;
struct DependentConfigs;
struct GeneralVars;
struct GeneratedFileVars;
struct GroupVars;

namespace conversion {

template <typename T>
struct Parser;

template <typename T>
concept ValueParseable = requires(T* out, const Value* value, Scope* context, Span span, Error* error) {
    { Parser<T>::parse(out, value, context, span, error) } -> std::same_as<bool>;
};

template <typename T>
concept ScopeParseable = requires(T* out, Scope* scope, Span span, Error* error) {
    { Parser<T>::parse(out, scope, span, error) } -> std::same_as<bool>;
};

template <typename T>
    requires ValueParseable<T> && (!Parser<T>::needs_context)
bool parse_optional(T* out, const Value* value, Span origin, Error* error);

template <typename T>
    requires ValueParseable<T>
bool parse_optional(T* out, const Value* value, Span origin, Error* error, Scope* context);

template <>
struct Parser<bool> {
    static constexpr bool needs_context = false;

    static bool parse(bool* out, const Value* value, Scope*, Span, Error* error) {
        if (!value->typeck(Value::Kind::Boolean, error))
            return false;
        *out = value->as_boolean();
        return true;
    }
};

template <>
struct Parser<std::string> {
    static constexpr bool needs_context = false;

    static bool parse(std::string* out, const Value* value, Scope*, Span, Error* error) {
        if (!value->typeck(Value::Kind::String, error))
            return false;
        *out = value->as_string();
        return true;
    }
};

template <typename T>
struct Parser<LabelPointer<T>> {
    static constexpr bool needs_context = true;

    static bool parse(
        LabelPointer<T>* out,
        const Value* value,
        Scope* context,
        Span call_span,
        Error* error) {
        if (!value->typeck(Value::Kind::String, error))
            return false;

        Span label_span = value->origin() ? *value->origin() : call_span;
        Path declaring_root = value->declaration_root()
            ? *value->declaration_root()
            : Label::declaration_root(*context);
        std::optional<Label> label = Label::parse(
            value->as_string(), label_span, declaring_root, error);
        if (!label)
            return false;

        *out = LabelPointer<T>(std::move(*label));
        return true;
    }
};

template <typename T>
struct Parser<std::vector<T>> {
    static constexpr bool needs_context = Parser<T>::needs_context;

    static bool parse(
        std::vector<T>* out,
        const Value* value,
        Scope* context,
        Span origin,
        Error* error) requires ValueParseable<T> {
        if (!value->typeck(Value::Kind::List, error))
            return false;

        std::vector<T> result;
        result.reserve(value->as_list().size());
        for (const Value& item : value->as_list()) {
            T parsed{};
            if (!parse_optional(&parsed, &item, origin, error, context))
                return false;
            result.push_back(std::move(parsed));
        }
        *out = std::move(result);
        return true;
    }
};

template <typename T>
struct Parser<UniqueLabelList<T>> {
    static constexpr bool needs_context = true;

    static bool parse(
        UniqueLabelList<T>* out,
        const Value* value,
        Scope* context,
        Span origin,
        Error* error) requires ValueParseable<LabelPointer<T>> {
        if (!value->typeck(Value::Kind::List, error))
            return false;

        UniqueLabelList<T> result;
        for (const Value& item : value->as_list()) {
            LabelPointer<T> parsed;
            if (!parse_optional(&parsed, &item, origin, error, context))
                return false;
            if (result.contains(parsed.label())) {
                *error = Error(
                    parsed.label().span(),
                    "Duplicate label '" + parsed.label().spelling() + "'",
                    "Labels in this list must have unique canonical identities");
                return false;
            }
            result.push_back(std::move(parsed));
        }
        *out = std::move(result);
        return true;
    }
};

template <>
struct Parser<ActionVars> {
    static bool parse(ActionVars*, Scope*, Span, Error*);
};
template <>
struct Parser<BinaryVars> {
    static bool parse(BinaryVars*, Scope*, Span, Error*);
};
template <>
struct Parser<CommonDeps> {
    static bool parse(CommonDeps*, Scope*, Span, Error*);
};
template <>
struct Parser<CommonFlags> {
    static bool parse(CommonFlags*, Scope*, Span, Error*);
};
template <>
struct Parser<CopyVars> {
    static bool parse(CopyVars*, Scope*, Span, Error*);
};
template <>
struct Parser<DependentConfigs> {
    static bool parse(DependentConfigs*, Scope*, Span, Error*);
};
template <>
struct Parser<GeneralVars> {
    static bool parse(GeneralVars*, Scope*, Span, Error*);
};
template <>
struct Parser<GeneratedFileVars> {
    static bool parse(GeneratedFileVars*, Scope*, Span, Error*);
};
template <>
struct Parser<GroupVars> {
    static bool parse(GroupVars*, Scope*, Span, Error*);
};

template <typename T>
    requires ValueParseable<T> && (!Parser<T>::needs_context)
bool parse_optional(T* out, const Value* value, Span origin, Error* error) {
    if (!value)
        return true;
    *out = T{};
    return Parser<T>::parse(out, value, nullptr, origin, error);
}

template <typename T>
    requires ValueParseable<T>
bool parse_optional(T* out, const Value* value, Span origin, Error* error, Scope* context) {
    if (!value)
        return true;
    *out = T{};
    return Parser<T>::parse(out, value, context, origin, error);
}

template <typename T>
    requires ScopeParseable<T>
bool parse_from_scope(T* out, Scope* scope, Span origin, Error* error) {
    return Parser<T>::parse(out, scope, origin, error);
}

}

using conversion::parse_from_scope;
using conversion::parse_optional;

}

#endif // GNARL_CONVERSIONS_H_
