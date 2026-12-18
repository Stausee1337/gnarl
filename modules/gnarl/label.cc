#include "gnarl/label.h"
#include "gnarl/error.h"

namespace gnarl {

std::optional<Label> Label::parse(std::string_view name, Span origin, Error* error) {
    // TODO: label parsing
    return Label(origin, name);
}

}
