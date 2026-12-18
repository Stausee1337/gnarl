#ifndef BASIC_STRING_H_
#define BASIC_STRING_H_

#include <stdint.h>
#include <string>
#include <string_view>
#include <vector>

namespace gnarl {

std::string join(std::string_view delimiter, const std::vector<std::string_view>& values);

std::string replace(std::string_view string,
                    std::string_view old_value,
                    std::string_view new_value,
                    uint64_t max_replacements);

std::vector<std::string> split(std::string_view string, std::string_view delimiter);

}

#endif // BASIC_STRING_H_
