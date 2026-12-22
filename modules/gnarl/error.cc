
#include <algorithm>
#include <memory>

#include "basic/format.h"
#include "gnarl/error.h"
#include "gnarl/nodes.h"
#include "gnarl/source_file.h"

namespace gnarl {

Error::Error(const Position& position, std::string message, std::string help)
    : data(std::make_unique<Data>(position, message, help))
{
    capture_source_context();
}

Error::Error(const Span& span, std::string message, std::string help)
    : data(std::make_unique<Data>(span.start(), message, help)) {
    append_span(span);
}

Error::Error(const BaseNode* node, std::string message, std::string help)
    : data(std::make_unique<Data>(Position(), message, help)) {
    if (node) {
        const Span& span = node->get_span();
        data->position = span.start();
        append_span(span);
    }
}

Error::Error(const Error& other) {
    if (other.has_error())
        data = std::make_unique<Data>(*other.data);
}

void Error::capture_source_context() {
    const SourceFile* file = data->position.file();
    if (file == nullptr)
        return;

    data->source_path = file->path().string();
    data->source_line = file->get_line(data->position.lineno());
}

void Error::print_to_stdout() const {
    print(stdout);
}

void Error::print_to_stderr() const {
    print(stderr);
}

void Error::print(FILE* stream) const {
    DCHECK(has_error());
    basic::Formatter formatter(stream);

    if (data->source_path.empty()) {
        basic::format(formatter, "ERROR: {}\n", message());
        if (help().size())
            basic::format(formatter, "{}\n", help());
        return;
    }

    basic::format(formatter, "ERROR at {}:{}:{}: {}\n",
            data->source_path,
            position().lineno(),
            position().column(),
            message()
    );

    std::string_view source = data->source_line;
    basic::format(formatter, "{}\n", source);

    size_t offset = position().column() - 1;
    if (data->spans.size()) {
        size_t length = data->spans.size() && data->spans[0].end().lineno() == position().lineno()
            ? data->spans[0].end().column() - position().column() - 1
            : source.length() - position().column();

        basic::format(formatter, "{:>$}{:->$}\n", "^", offset, "", length);
    } else {
        basic::format(formatter, "{:>$}\n", "^", offset);
    }

    if (help().size())
        basic::format(formatter, "{}\n", help());

    // TODO: print suberrors
}

}

