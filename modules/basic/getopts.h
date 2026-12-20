#ifndef BASIC_GETOPTS_H_
#define BASIC_GETOPTS_H_

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace basic {

enum class Argument {
    None,
    Required,
    Optional,
};

struct OptionSpec final {
    static OptionSpec flag(std::string name, std::string description = {});
    static OptionSpec required_argument(std::string name,
                                        std::string hint = {},
                                        std::string description = {});
    static OptionSpec optional_argument(std::string name,
                                        std::string hint = {},
                                        std::string description = {});

    OptionSpec& alias(std::string name);
    OptionSpec& required_option(bool value = true);
    OptionSpec& repeatable(bool value = true);

    std::vector<std::string> names;
    Argument argument = Argument::None;
    bool required = false;
    bool multiple = false;
    std::string hint;
    std::string description;
};

struct ParseError final {
    enum class Kind {
        InvalidSpecification,
        UnknownOption,
        MissingArgument,
        UnexpectedArgument,
        DuplicateOption,
        MissingRequiredOption,
    };

    Kind kind;
    std::string option;
    std::string token;
    std::string message;

    std::string to_string() const;
};

class Matches final {
public:
    bool present(std::string_view name) const;
    size_t occurrences(std::string_view name) const;
    std::optional<std::string> value(std::string_view name) const;
    std::vector<std::string> values(std::string_view name) const;

    bool opt_present(std::string_view name) const { return present(name); }
    std::optional<std::string> opt_str(std::string_view name) const {
        return value(name);
    }
    std::vector<std::string> opt_strs(std::string_view name) const {
        return values(name);
    }
    size_t opt_count(std::string_view name) const {
        return occurrences(name);
    }

    const std::vector<std::string>& free() const { return m_free; }

private:
    struct Entry {
        size_t count = 0;
        std::vector<std::string> values;
    };

    friend class Options;

    std::unordered_map<std::string, Entry> m_options;
    std::unordered_map<std::string, std::string> m_aliases;
    std::vector<std::string> m_free;
};

class Options final {
public:
    bool add(OptionSpec spec, ParseError* error = nullptr);

    Options& optflag(std::string name, std::string description = {});
    Options& optflag(std::string short_name,
                     std::string long_name,
                     std::string description);
    Options& optflagmulti(std::string name, std::string description = {});
    Options& optflagmulti(std::string short_name,
                          std::string long_name,
                          std::string description);

    Options& optopt(std::string name,
                    std::string hint = {},
                    std::string description = {});
    Options& optopt(std::string short_name,
                    std::string long_name,
                    std::string hint,
                    std::string description);
    Options& optmulti(std::string name,
                      std::string hint = {},
                      std::string description = {});
    Options& optmulti(std::string short_name,
                      std::string long_name,
                      std::string hint,
                      std::string description);
    Options& optflagopt(std::string name,
                        std::string hint = {},
                        std::string description = {});
    Options& optflagopt(std::string short_name,
                        std::string long_name,
                        std::string hint,
                        std::string description);

    Options& reqopt(std::string name,
                    std::string hint = {},
                    std::string description = {});
    Options& reqopt(std::string short_name,
                    std::string long_name,
                    std::string hint,
                    std::string description);

    std::optional<Matches> parse(
        int argc, const char* const argv[], ParseError* error = nullptr) const;
    std::optional<Matches> parse(
        const std::vector<std::string_view>& arguments,
        ParseError* error = nullptr) const;

    const std::vector<OptionSpec>& specs() const { return m_specs; }

private:
    Options& add_spec(OptionSpec spec);

    std::vector<OptionSpec> m_specs;
    std::optional<ParseError> m_configuration_error;
};

}

#endif // BASIC_GETOPTS_H_
