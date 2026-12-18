#ifndef GNARL_CONVERSIONS_H_
#define GNARL_CONVERSIONS_H_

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

template <typename T>
struct ValueParsingTraits;

template <typename T>
struct ScopeParsingTraits;

template <typename T>
bool parse_optional(T* out, const Value* value, Span origin, Error* error) {
    if (value == nullptr)
        return true;
    *out = ValueParsingTraits<T>::parse(*value, origin, error);
    return !error->has_error();
}

template <typename T>
bool parse_from_scope(T* out, Scope* scope, Span origin, Error* error) {
    *out = ScopeParsingTraits<T>::parse(scope, origin, error);
    return !error->has_error();
}

template <>
struct ValueParsingTraits<bool> {
    static bool parse(Value value, Span, Error* error) {
        if (!value.typeck(Value::Kind::Boolean, error))
            return false;
        return value.as_boolean();
    }
};

template <>
struct ValueParsingTraits<std::string> {
    static std::string parse(Value value, Span, Error* error) {
        if (!value.typeck(Value::Kind::String, error))
            return {};
        return value.as_string();
    }
};

template <typename T>
struct ValueParsingTraits<LabelPointer<T>> {
    static LabelPointer<T> parse(Value value, Span call_span, Error* error) {
        if (!value.typeck(Value::Kind::String, error))
            return {};
        const std::string& name = value.as_string();

        std::optional<Label> label = Label::parse(
            name,
            value.origin() ? *value.origin() : call_span,
            error
        );
        if (error->has_error())
            return {};

        return LabelPointer<T>(*label);
    }
};

template <typename T>
struct ValueParsingTraits<std::vector<T>> {
    static std::vector<T> parse(Value value, Span origin, Error* error) {
        std::vector<T> result;

        if (!value.typeck(Value::Kind::List, error))
            return result;

        for (const auto& item : value.as_list()) {
            result.push_back(ValueParsingTraits<T>::parse(item, origin, error));
            if (error->has_error())
                return {};
        }

        return result;
    }
};

template <>
struct ScopeParsingTraits<ActionVars> {
    static ActionVars parse(Scope*, Span, Error*);
};

template <>
struct ScopeParsingTraits<BinaryVars> {
    static BinaryVars parse(Scope*, Span, Error*);
};

template <>
struct ScopeParsingTraits<CommonDeps> {
    static CommonDeps parse(Scope*, Span, Error*);
};

template <>
struct ScopeParsingTraits<CommonFlags> {
    static CommonFlags parse(Scope*, Span, Error*);
};

template <>
struct ScopeParsingTraits<CopyVars> {
    static CopyVars parse(Scope*, Span, Error*);
};

template <>
struct ScopeParsingTraits<DependentConfigs> {
    static DependentConfigs parse(Scope*, Span, Error*);
};

template <>
struct ScopeParsingTraits<GeneralVars> {
    static GeneralVars parse(Scope*, Span, Error*);
};

template <>
struct ScopeParsingTraits<GeneratedFileVars> {
    static GeneratedFileVars parse(Scope*, Span, Error*);
};

template <>
struct ScopeParsingTraits<GroupVars> {
    static GroupVars parse(Scope*, Span, Error*);
};

}

#endif // GNARL_CONVERSIONS_H_
