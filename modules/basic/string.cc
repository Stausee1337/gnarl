#include <algorithm>
#include <sstream>

#include "basic/string.h"

namespace basic {

std::string join(std::string_view delimiter, const std::vector<std::string_view>& values) {
    std::stringstream result;
    for (auto iterator = values.begin(); iterator != values.end(); ++iterator) {
        if (iterator != values.begin())
            result << delimiter;
        result << *iterator;
    }
    return result.str();
}

std::string replace(std::string_view string,
                    std::string_view old_value,
                    std::string_view new_value,
                    uint64_t max_replacements) {
    if (string.size() <= old_value.size()) {
        if (string == old_value)
            return std::string(new_value);
        return std::string(string);
    }
    if (old_value.empty())
        return std::string(string);

    std::stringstream result;
    uint64_t replacement_count = 0;
    auto current = string.begin();
    while (current != string.end() && replacement_count < max_replacements) {
        auto match = std::search(
            current, string.end(), old_value.begin(), old_value.end());
        if (match == string.end())
            break;

        result << std::string(current, match);
        result << new_value;
        current = match + old_value.size();
        replacement_count++;
    }

    result << std::string(current, string.end());
    return result.str();
}

static std::string_view chop_by_delimiter(std::string_view* string,
                                          std::string_view delimiter) {
    std::string_view original = *string;
    auto match = std::search(
        original.begin(), original.end(),
        delimiter.begin(), delimiter.end());

    if (match == original.end()) {
        *string = "";
        return original;
    }

    size_t segment_size = match - original.begin();
    *string = original.substr(segment_size + delimiter.size());
    return original.substr(0, segment_size);
}

std::vector<std::string> split(std::string_view string, std::string_view delimiter) {
    std::vector<std::string> result;
    while (string.length()) {
        std::string_view segment = chop_by_delimiter(&string, delimiter);
        result.emplace_back(segment);
    }
    return result;
}

}
