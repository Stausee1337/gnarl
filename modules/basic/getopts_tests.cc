#include "basic/getopts.h"
#include "basic/test.h"

#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace {

using basic::Argument;
using basic::OptionSpec;
using basic::Options;
using basic::ParseError;

}

TEST(GetoptsFlagsAndAliases) {
    Options options;
    options.optflag("v", "verbose", "enable verbose output");
    options.optflagmulti("q", "quiet", "repeatable quiet flag");

    auto matches = options.parse({"-v", "-qq"});
    ASSERT(matches.has_value());
    ASSERT(matches->present("v"));
    ASSERT(matches->present("verbose"));
    ASSERT_EQ(matches->occurrences("verbose"), 1u);
    ASSERT_EQ(matches->occurrences("q"), 2u);
    ASSERT_EQ(matches->occurrences("quiet"), 2u);
    ASSERT(!matches->value("verbose").has_value());
    ASSERT_EQ(matches->values("q"), std::vector<std::string> {});
    return true;
}

TEST(GetoptsArgumentsAndLongEquals) {
    Options options;
    options.optopt("o", "output", "FILE", "output file");
    options.optflagopt("c", "color", "WHEN", "color mode");

    auto matches = options.parse({"--output=result.txt", "--color=always"});
    ASSERT(matches.has_value());
    ASSERT_EQ(matches->value("o"), std::optional<std::string>("result.txt"));
    ASSERT_EQ(matches->value("output"), std::optional<std::string>("result.txt"));
    ASSERT_EQ(matches->value("color"), std::optional<std::string>("always"));

    matches = options.parse({"-o", "next.txt", "-c", "auto"});
    ASSERT(matches.has_value());
    ASSERT_EQ(matches->value("output"), std::optional<std::string>("next.txt"));
    ASSERT_EQ(matches->value("c"), std::optional<std::string>("auto"));
    return true;
}

TEST(GetoptsShortClusters) {
    Options options;
    options.optflag("a");
    options.optflag("b");
    options.optopt("n", "NAME", "name");

    auto matches = options.parse({"-abnvalue"});
    ASSERT(matches.has_value());
    ASSERT(matches->present("a"));
    ASSERT(matches->present("b"));
    ASSERT_EQ(matches->value("n"), std::optional<std::string>("value"));

    matches = options.parse({"-ab", "-n=value"});
    ASSERT(matches.has_value());
    ASSERT_EQ(matches->value("n"), std::optional<std::string>("value"));
    return true;
}

TEST(GetoptsPositionalAndTermination) {
    Options options;
    options.optflag("v");

    auto matches = options.parse({"before", "-v", "--", "-v", "after", "-"});
    ASSERT(matches.has_value());
    ASSERT(matches->present("v"));
    ASSERT_EQ(matches->occurrences("v"), 1u);
    const std::vector<std::string> expected_free {"before", "-v", "after", "-"};
    ASSERT_EQ(matches->free(), expected_free);

    matches = options.parse({"", "-"});
    ASSERT(matches.has_value());
    const std::vector<std::string> expected_empty_free {"", "-"};
    ASSERT_EQ(matches->free(), expected_empty_free);
    return true;
}

TEST(GetoptsOptionalArguments) {
    Options options;
    options.optflagopt("d", "define", "VALUE", "optional definition");

    auto matches = options.parse({"--define"});
    ASSERT(matches.has_value());
    ASSERT(matches->present("define"));
    ASSERT_EQ(matches->occurrences("define"), 1u);
    ASSERT(!matches->value("define").has_value());

    matches = options.parse({"--define", "value"});
    ASSERT(matches.has_value());
    ASSERT_EQ(matches->value("d"), std::optional<std::string>("value"));

    matches = options.parse({"-dvalue"});
    ASSERT(matches.has_value());
    ASSERT_EQ(matches->value("define"), std::optional<std::string>("value"));
    return true;
}

TEST(GetoptsParseErrors) {
    {
        Options options;
        options.optflag("v");
        ParseError error;
        auto matches = options.parse({"-v", "--v"}, &error);
        ASSERT(!matches.has_value());
        ASSERT_EQ(error.kind, ParseError::Kind::DuplicateOption);
        ASSERT_EQ(error.option, "v");
    }

    {
        Options options;
        ParseError error;
        auto matches = options.parse({"--unknown"}, &error);
        ASSERT(!matches.has_value());
        ASSERT_EQ(error.kind, ParseError::Kind::UnknownOption);
        ASSERT_EQ(error.option, "unknown");
        ASSERT_EQ(error.token, "--unknown");
    }

    {
        Options options;
        options.optopt("o", "output", "FILE", "output file");
        ParseError error;
        auto matches = options.parse({"--output"}, &error);
        ASSERT(!matches.has_value());
        ASSERT_EQ(error.kind, ParseError::Kind::MissingArgument);
        ASSERT_EQ(error.option, "output");
    }

    {
        Options options;
        options.reqopt("c", "config", "FILE");
        ParseError error;
        auto matches = options.parse({}, &error);
        ASSERT(!matches.has_value());
        ASSERT_EQ(error.kind, ParseError::Kind::MissingRequiredOption);
        ASSERT_EQ(error.option, "c");
    }

    {
        Options options;
        options.optflag("v");
        ParseError error;
        auto matches = options.parse({"--v=yes"}, &error);
        ASSERT(!matches.has_value());
        ASSERT_EQ(error.kind, ParseError::Kind::UnexpectedArgument);
        ASSERT_EQ(error.option, "v");
    }
    return true;
}

TEST(GetoptsSpecificationErrors) {
    Options options;
    ParseError error;
    ASSERT(!options.add(OptionSpec::flag("bad=name"), &error));
    ASSERT_EQ(error.kind, ParseError::Kind::InvalidSpecification);
    ASSERT_EQ(error.option, "bad=name");

    auto matches = options.parse({}, &error);
    ASSERT(!matches.has_value());
    ASSERT_EQ(error.kind, ParseError::Kind::InvalidSpecification);
    return true;
}

TEST(GetoptsRepeatableValuesAndEdgeCases) {
    Options options;
    options.optmulti("I", "include", "PATH", "include path");

    auto matches = options.parse({"-Ione", "--include=two", "-I", "-leading"});
    ASSERT(matches.has_value());
    ASSERT_EQ(matches->occurrences("include"), 3u);
    const std::vector<std::string> expected_values {"one", "two", "-leading"};
    ASSERT_EQ(matches->values("I"), expected_values);
    ASSERT_EQ(matches->value("include"), std::optional<std::string>("-leading"));
    ASSERT(!matches->present("missing"));
    ASSERT_EQ(matches->occurrences("missing"), 0u);
    ASSERT(!matches->value("missing").has_value());
    ASSERT(matches->values("missing").empty());
    return true;
}
