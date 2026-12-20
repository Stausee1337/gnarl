#include "basic/getopts.h"

#include <algorithm>
#include <unordered_map>

namespace basic {
namespace {

std::string normalize_name(std::string name) {
    if (name.starts_with("--"))
        return name.substr(2);
    if (name.starts_with("-"))
        return name.substr(1);
    return name;
}

bool valid_name(std::string_view name) {
    return !name.empty() && !name.starts_with("-") &&
        name.find('=') == std::string_view::npos;
}

OptionSpec make_spec(std::string name, Argument argument, std::string hint,
                     std::string description) {
    OptionSpec result;
    result.names.push_back(normalize_name(std::move(name)));
    result.argument = argument;
    result.hint = std::move(hint);
    result.description = std::move(description);
    return result;
}

void set_error(ParseError* error, ParseError::Kind kind, std::string option,
               std::string token, std::string message) {
    if (error == nullptr)
        return;
    *error = ParseError {
        .kind = kind,
        .option = std::move(option),
        .token = std::move(token),
        .message = std::move(message),
    };
}

struct IndexedSpecs final {
    std::unordered_map<std::string, const OptionSpec*> by_name;
};

std::optional<IndexedSpecs> index_specs(
    const std::vector<OptionSpec>& specs, ParseError* error) {
    IndexedSpecs result;
    for (const OptionSpec& spec : specs) {
        if (spec.names.empty()) {
            set_error(error, ParseError::Kind::InvalidSpecification, {}, {},
                      "an option must have at least one name");
            return std::nullopt;
        }
        for (const std::string& raw_name : spec.names) {
            std::string name = normalize_name(raw_name);
            if (!valid_name(name)) {
                set_error(error, ParseError::Kind::InvalidSpecification, name, {},
                          "option names must not be empty, start with '-' or contain '='");
                return std::nullopt;
            }
            if (result.by_name.contains(name)) {
                set_error(error, ParseError::Kind::InvalidSpecification, name, {},
                          "option name is registered more than once");
                return std::nullopt;
            }
            result.by_name.emplace(std::move(name), &spec);
        }
    }
    return result;
}

std::string option_display(std::string_view name) {
    return name.size() == 1 ? "-" + std::string(name) : "--" + std::string(name);
}

}

OptionSpec OptionSpec::flag(std::string name, std::string description) {
    return make_spec(std::move(name), Argument::None, {}, std::move(description));
}

OptionSpec OptionSpec::required_argument(std::string name, std::string hint,
                                         std::string description) {
    return make_spec(std::move(name), Argument::Required, std::move(hint),
                     std::move(description));
}

OptionSpec OptionSpec::optional_argument(std::string name, std::string hint,
                                         std::string description) {
    return make_spec(std::move(name), Argument::Optional, std::move(hint),
                     std::move(description));
}

OptionSpec& OptionSpec::alias(std::string name) {
    names.push_back(normalize_name(std::move(name)));
    return *this;
}

OptionSpec& OptionSpec::required_option(bool value) {
    required = value;
    return *this;
}

OptionSpec& OptionSpec::repeatable(bool value) {
    multiple = value;
    return *this;
}

std::string ParseError::to_string() const {
    return message;
}

bool Matches::present(std::string_view name) const {
    return occurrences(name) != 0;
}

size_t Matches::occurrences(std::string_view name) const {
    auto alias = m_aliases.find(normalize_name(std::string(name)));
    if (alias == m_aliases.end())
        return 0;
    auto option = m_options.find(alias->second);
    return option == m_options.end() ? 0 : option->second.count;
}

std::optional<std::string> Matches::value(std::string_view name) const {
    auto alias = m_aliases.find(normalize_name(std::string(name)));
    if (alias == m_aliases.end())
        return std::nullopt;
    auto option = m_options.find(alias->second);
    if (option == m_options.end() || option->second.values.empty())
        return std::nullopt;
    return option->second.values.back();
}

std::vector<std::string> Matches::values(std::string_view name) const {
    auto alias = m_aliases.find(normalize_name(std::string(name)));
    if (alias == m_aliases.end())
        return {};
    auto option = m_options.find(alias->second);
    if (option == m_options.end())
        return {};
    return option->second.values;
}

bool Options::add(OptionSpec spec, ParseError* error) {
    ParseError validation;
    if (spec.names.empty()) {
        validation = {
            .kind = ParseError::Kind::InvalidSpecification,
            .option = {},
            .token = {},
            .message = "an option must have at least one name",
        };
    } else {
        for (std::string& name : spec.names)
            name = normalize_name(std::move(name));
        for (const std::string& name : spec.names) {
            if (!valid_name(name)) {
                validation = {
                    .kind = ParseError::Kind::InvalidSpecification,
                    .option = name,
                    .token = {},
                    .message = "option names must not be empty, start with '-' or contain '='",
                };
                break;
            }
            bool duplicate = std::any_of(
                m_specs.begin(), m_specs.end(), [&](const OptionSpec& existing) {
                    return std::find(existing.names.begin(), existing.names.end(), name) !=
                        existing.names.end();
                });
            if (duplicate || std::count(spec.names.begin(), spec.names.end(), name) > 1) {
                validation = {
                    .kind = ParseError::Kind::InvalidSpecification,
                    .option = name,
                    .token = {},
                    .message = "option name is registered more than once",
                };
                break;
            }
        }
    }

    if (!validation.message.empty()) {
        if (error != nullptr)
            *error = validation;
        if (!m_configuration_error.has_value())
            m_configuration_error = validation;
        return false;
    }

    m_specs.push_back(std::move(spec));
    return true;
}

Options& Options::add_spec(OptionSpec spec) {
    add(std::move(spec));
    return *this;
}

Options& Options::optflag(std::string name, std::string description) {
    return add_spec(OptionSpec::flag(std::move(name), std::move(description)));
}

Options& Options::optflag(std::string short_name, std::string long_name,
                          std::string description) {
    return add_spec(OptionSpec::flag(std::move(short_name), std::move(description))
                        .alias(std::move(long_name)));
}

Options& Options::optflagmulti(std::string name, std::string description) {
    return add_spec(OptionSpec::flag(std::move(name), std::move(description))
                        .repeatable());
}

Options& Options::optflagmulti(std::string short_name, std::string long_name,
                               std::string description) {
    return add_spec(OptionSpec::flag(std::move(short_name), std::move(description))
                        .alias(std::move(long_name))
                        .repeatable());
}

Options& Options::optopt(std::string name, std::string hint,
                         std::string description) {
    return add_spec(OptionSpec::required_argument(
        std::move(name), std::move(hint), std::move(description)));
}

Options& Options::optopt(std::string short_name, std::string long_name,
                         std::string hint, std::string description) {
    return add_spec(OptionSpec::required_argument(
                        std::move(short_name), std::move(hint), std::move(description))
                        .alias(std::move(long_name)));
}

Options& Options::optmulti(std::string name, std::string hint,
                           std::string description) {
    return add_spec(OptionSpec::required_argument(
                        std::move(name), std::move(hint), std::move(description))
                        .repeatable());
}

Options& Options::optmulti(std::string short_name, std::string long_name,
                           std::string hint, std::string description) {
    return add_spec(OptionSpec::required_argument(
                        std::move(short_name), std::move(hint), std::move(description))
                        .alias(std::move(long_name))
                        .repeatable());
}

Options& Options::optflagopt(std::string name, std::string hint,
                             std::string description) {
    return add_spec(OptionSpec::optional_argument(
        std::move(name), std::move(hint), std::move(description)));
}

Options& Options::optflagopt(std::string short_name, std::string long_name,
                             std::string hint, std::string description) {
    return add_spec(OptionSpec::optional_argument(
                        std::move(short_name), std::move(hint), std::move(description))
                        .alias(std::move(long_name)));
}

Options& Options::reqopt(std::string name, std::string hint,
                         std::string description) {
    return add_spec(OptionSpec::required_argument(
                        std::move(name), std::move(hint), std::move(description))
                        .required_option());
}

Options& Options::reqopt(std::string short_name, std::string long_name,
                         std::string hint, std::string description) {
    return add_spec(OptionSpec::required_argument(
                        std::move(short_name), std::move(hint), std::move(description))
                        .alias(std::move(long_name))
                        .required_option());
}

std::optional<Matches> Options::parse(
    int argc, const char* const argv[], ParseError* error) const {
    std::vector<std::string_view> arguments;
    arguments.reserve(argc > 1 ? argc - 1 : 0);
    for (int index = 1; index < argc; ++index)
        arguments.emplace_back(argv[index]);
    return parse(arguments, error);
}

std::optional<Matches> Options::parse(
    const std::vector<std::string_view>& arguments, ParseError* error) const {
    if (m_configuration_error.has_value()) {
        if (error != nullptr)
            *error = *m_configuration_error;
        return std::nullopt;
    }

    std::optional<IndexedSpecs> indexed = index_specs(m_specs, error);
    if (!indexed.has_value())
        return std::nullopt;

    Matches result;
    for (const OptionSpec& spec : m_specs) {
        const std::string& canonical = spec.names.front();
        result.m_aliases.emplace(canonical, canonical);
        result.m_options.emplace(canonical, Matches::Entry {});
        for (const std::string& name : spec.names)
            result.m_aliases.emplace(name, canonical);
    }

    auto add_option = [&](const OptionSpec& spec, std::string value,
                          bool has_value) {
        const std::string& canonical = spec.names.front();
        Matches::Entry& entry = result.m_options[canonical];
        if (!spec.multiple && entry.count != 0) {
            set_error(error, ParseError::Kind::DuplicateOption, canonical, {},
                      "option " + option_display(canonical) +
                          " was provided more than once");
            return false;
        }
        entry.count++;
        if (has_value)
            entry.values.push_back(std::move(value));
        return true;
    };

    auto fail = [&](ParseError::Kind kind, std::string option,
                    std::string token, std::string message) {
        set_error(error, kind, std::move(option), std::move(token),
                  std::move(message));
        return std::optional<Matches> {};
    };

    bool end_of_options = false;
    for (size_t index = 0; index < arguments.size(); ++index) {
        std::string token(arguments[index]);
        if (end_of_options || token == "-" || token.empty() ||
            !token.starts_with("-")) {
            result.m_free.push_back(std::move(token));
            continue;
        }
        if (token == "--") {
            end_of_options = true;
            continue;
        }

        if (token.starts_with("--")) {
            std::string body = token.substr(2);
            size_t equals = body.find('=');
            std::string name = body.substr(0, equals);
            auto found = indexed->by_name.find(name);
            if (found == indexed->by_name.end()) {
                return fail(ParseError::Kind::UnknownOption, name, token,
                            "unknown option " + option_display(name));
            }

            const OptionSpec& spec = *found->second;
            bool has_value = spec.argument != Argument::None;
            std::string value;
            if (equals != std::string::npos) {
                if (spec.argument == Argument::None) {
                    return fail(ParseError::Kind::UnexpectedArgument, name, token,
                                "option " + option_display(name) +
                                    " does not take an argument");
                }
                value = body.substr(equals + 1);
            } else if (spec.argument == Argument::Required) {
                if (index + 1 >= arguments.size()) {
                    return fail(ParseError::Kind::MissingArgument, name, token,
                                "missing argument for " + option_display(name));
                }
                value = std::string(arguments[++index]);
            } else if (spec.argument == Argument::Optional &&
                       index + 1 < arguments.size() &&
                       !arguments[index + 1].starts_with("-")) {
                value = std::string(arguments[++index]);
            } else {
                has_value = false;
            }
            if (!add_option(spec, std::move(value), has_value))
                return std::nullopt;
            continue;
        }

        std::string body = token.substr(1);
        auto exact = indexed->by_name.find(body);
        if (exact != indexed->by_name.end() && body.size() != 1) {
            const OptionSpec& spec = *exact->second;
            if (spec.argument == Argument::None) {
                if (!add_option(spec, {}, false))
                    return std::nullopt;
            } else if (index + 1 >= arguments.size()) {
                return fail(ParseError::Kind::MissingArgument, body, token,
                            "missing argument for " + option_display(body));
            } else {
                if (!add_option(spec, std::string(arguments[++index]), true))
                    return std::nullopt;
            }
            continue;
        }

        for (size_t character = 0; character < body.size(); ++character) {
            std::string name(1, body[character]);
            auto found = indexed->by_name.find(name);
            if (found == indexed->by_name.end()) {
                return fail(ParseError::Kind::UnknownOption, name, token,
                            "unknown option " + option_display(name));
            }

            const OptionSpec& spec = *found->second;
            if (spec.argument == Argument::None) {
                if (!add_option(spec, {}, false))
                    return std::nullopt;
                continue;
            }

            std::string value;
            bool has_value = true;
            std::string remainder = body.substr(character + 1);
            if (remainder.starts_with("="))
                remainder.erase(0, 1);
            if (!remainder.empty()) {
                value = std::move(remainder);
            } else if (index + 1 < arguments.size() &&
                       (spec.argument == Argument::Required ||
                        !arguments[index + 1].starts_with("-"))) {
                value = std::string(arguments[++index]);
            } else if (spec.argument == Argument::Required) {
                return fail(ParseError::Kind::MissingArgument, name, token,
                            "missing argument for " + option_display(name));
            } else {
                has_value = false;
            }
            if (!add_option(spec, std::move(value), has_value))
                return std::nullopt;
            break;
        }
    }

    for (const OptionSpec& spec : m_specs) {
        if (spec.required && !result.present(spec.names.front())) {
            return fail(ParseError::Kind::MissingRequiredOption, spec.names.front(), {},
                        "missing required option " + option_display(spec.names.front()));
        }
    }
    return result;
}

}
