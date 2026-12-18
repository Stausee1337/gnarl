#include "basic/string.h"
#include "gnarl/label.h"
#include "gnarl/error.h"

namespace gnarl {

std::optional<Label> Label::parse(std::string_view path, Span origin, Error* error) {
    // TODO: label parsing

    // FIXME: this probably won't work for windows paths, but we don't support windows yet anyway
    std::vector<std::string> split_result = basic::split(path, ":");

    if (split_result.size() > 2) {
        *error = Error(origin,
                       "Invalid label '" + std::string(path) + "'",
                       "A valid label can contain at most one ':' character");
        return std::nullopt;
    }

    if (split_result.size() == 1) {
        Path path = Path(split_result[0]);
        std::optional<PathParser::Component> last = path.components().last();
        if (!last.has_value()) {
            *error = Error(origin,
                           "Invalid label '" + std::string(path.string()) + "'",
                           "A valid label must not be empty");
            return std::nullopt;
        }

        return Label(origin, path, std::string(last->data));
    }

    if (split_result[1].empty()) {
        *error = Error(origin,
                       "Invalid label '" + std::string(path) + "'",
                       "A valid label must contain a name after the ':' character");
        return std::nullopt;
    }

    return Label(origin, Path(split_result[0]), std::string(split_result[1]));
}

}
