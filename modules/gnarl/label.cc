#include "basic/string.h"
#include "gnarl/build_root.h"
#include "gnarl/error.h"
#include "gnarl/label.h"
#include "gnarl/scope.h"

namespace gnarl {
namespace {

bool source_root_depth(PathView path, size_t* depth) {
    PathParser parser = path.components();
    PathParser::Component component;
    if (!parser.advance(component) || component.kind != PathParser::Component::SourceDir)
        return false;
    size_t result = 0;
    while (parser.advance(component)) {
        if (component.kind == PathParser::Component::ParentDir) {
            if (result == 0)
                return false;
            --result;
        } else if (component.kind == PathParser::Component::Normal) {
            ++result;
        } else {
            return false;
        }
    }
    *depth = result;
    return true;
}

bool label_path_escapes_source_root(PathView path, PathView declaration_root) {
    size_t depth = 0;
    if (path.is_absolute() && !path.is_source_absolute()) {
        return false;
    }
    if (!path.is_source_absolute() && !source_root_depth(declaration_root, &depth)) {
        return true;
    }

    PathParser parser = path.components();
    PathParser::Component component;
    if (path.is_source_absolute())
        parser.advance(component);
    while (parser.advance(component)) {
        if (component.kind == PathParser::Component::ParentDir) {
            if (depth == 0)
                return true;
            --depth;
        } else if (component.kind == PathParser::Component::Normal) {
            ++depth;
        }
    }
    return false;
}

}

Path Label::declaration_root(const Scope& scope) {
    BuildRoot* build_root = scope.get_build_root();
    DCHECK(build_root);

    return resolve_unique(build_root->path(), "");
}

Label Label::declaration(Path target_root, std::string name) {
    return Label(
        Span(),
        resolve_unique(target_root, ""),
        std::move(name),
        {},
        false);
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
    if (label_path_escapes_source_root(parsed_path, normalized_declaration_root)) {
        *error = Error(origin,
                       "Invalid label '" + std::string(path) + "'",
                       "The build root escapes the source root");
        return std::nullopt;
    }
    Path target_root = is_local
        ? normalized_declaration_root
        : resolve_unique(parsed_path, normalized_declaration_root);
    if (!target_root.is_source_absolute()) {
        *error = Error(origin,
                       "Invalid label '" + std::string(path) + "'",
                       "The build root must be within the source root");
        return std::nullopt;
    }

    return Label(
        origin,
        std::move(target_root),
        std::move(name),
        std::string(path),
        is_local);
}

}
