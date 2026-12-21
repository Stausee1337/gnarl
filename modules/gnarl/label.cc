#include "basic/string.h"
#include "gnarl/build_root.h"
#include "gnarl/error.h"
#include "gnarl/label.h"
#include "gnarl/scope.h"

namespace gnarl {

Path Label::declaration_root(const Scope& scope) {
    if (BuildRoot* build_root = scope.get_build_root())
        return resolve_unique(build_root->path(), "");

    return resolve_unique(scope.file().path().parent(), "");
}

std::optional<Label> Label::parse(
    std::string_view path,
    Span origin,
    PathView declaration_root,
    Error* error) {
    std::vector<std::string> split_result = basic::split(path, ":");

    if (split_result.size() > 2) {
        *error = Error(origin,
                       "Invalid label '" + std::string(path) + "'",
                       "A valid label can contain at most one ':' character");
        return std::nullopt;
    }

    Path parsed_path;
    std::string name;
    bool is_local = false;
    if (split_result.size() == 1) {
        parsed_path = Path(split_result[0]);
        std::optional<PathParser::Component> last = parsed_path.components().last();
        if (!last.has_value()) {
            *error = Error(origin,
                           "Invalid label '" + std::string(path) + "'",
                           "A valid label must not be empty");
            return std::nullopt;
        }
        name = std::string(last->data);
    } else {
        if (split_result[1].empty()) {
            *error = Error(origin,
                           "Invalid label '" + std::string(path) + "'",
                           "A valid label must contain a name after the ':' character");
            return std::nullopt;
        }
        parsed_path = Path(split_result[0]);
        name = std::string(split_result[1]);
        is_local = split_result[0].empty();
    }

    Path normalized_declaration_root = resolve_unique(declaration_root, "");
    Path target_root = is_local
        ? normalized_declaration_root
        : resolve_unique(parsed_path, normalized_declaration_root);

    return Label(
        origin,
        std::move(parsed_path),
        std::move(target_root),
        std::move(name),
        std::string(path),
        is_local);
}

}
