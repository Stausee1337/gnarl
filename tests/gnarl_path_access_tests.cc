#include <filesystem>
#include <string>

#include "basic/test.h"
#include "gnarl/path_access.h"
#include "gnarl/workspace.h"

TEST(PathAccessResolvesLogicalPathsAndReadsFiles) {
    const std::filesystem::path source_root =
        std::filesystem::absolute(__FILE__).parent_path().parent_path();
    gnarl::Workspace* workspace = gnarl::Workspace::create({
        .source_dir = source_root.string(),
    });
    {
        gnarl::Workspace::Context context(workspace);
        gnarl::Error error;
        std::optional<gnarl::ResolvedPath> resolved =
            workspace->path_access().resolve("//Buildfile", "//", gnarl::Span(), &error);
        ASSERT(resolved.has_value());
        ASSERT(!error.has_error());
        ASSERT_EQ(resolved->logical.string(), "//Buildfile");
        ASSERT_EQ(resolved->host, workspace->path_access().source_root() / "Buildfile");

        std::optional<std::string> contents =
            workspace->path_access().read_file(*resolved, gnarl::Span(), &error);
        ASSERT(contents.has_value());
        ASSERT(!error.has_error());
        ASSERT(contents->find("gnarl_lib") != std::string::npos);
    }
    gnarl::Workspace::destroy(workspace);
    return true;
}

TEST(PathAccessRejectsLogicalEscapesAndSymlinkEscapes) {
    gnarl::Workspace* workspace = gnarl::Workspace::create({
        .source_dir = std::filesystem::current_path().string(),
    });
    {
        gnarl::Workspace::Context context(workspace);
        gnarl::Error error;
        ASSERT(!workspace->path_access().resolve(
            "//../outside", "//", gnarl::Span(), &error));
        ASSERT(error.has_error());
        ASSERT_EQ(error.message(), "Path escapes the source root");
    }
    gnarl::Workspace::destroy(workspace);

    const std::filesystem::path fixture =
        std::filesystem::absolute(__FILE__).parent_path()
        / "fixtures/target_output_bad_source";
    gnarl::Workspace* fixture_workspace = gnarl::Workspace::create({
        .source_dir = fixture.string(),
    });
    {
        gnarl::Workspace::Context fixture_context(fixture_workspace);
        gnarl::Error error;
        ASSERT(!fixture_workspace->path_access().resolve(
            "//escaped.h", "//", gnarl::Span(), &error));
        ASSERT(error.has_error());
        ASSERT_EQ(error.message(), "Path escapes the canonical source root");
    }
    gnarl::Workspace::destroy(fixture_workspace);
    return true;
}

TEST(PathAccessDistinguishesMissingPathsAndHostConversion) {
    const std::filesystem::path source_root =
        std::filesystem::absolute(__FILE__).parent_path().parent_path();
    gnarl::Workspace* workspace = gnarl::Workspace::create({
        .source_dir = source_root.string(),
    });
    {
        gnarl::Workspace::Context context(workspace);
        gnarl::Error error;
        std::optional<gnarl::ResolvedPath> missing =
            workspace->path_access().resolve("//does-not-exist", "//", gnarl::Span(), &error);
        ASSERT(missing.has_value());
        bool exists = true;
        ASSERT(workspace->path_access().exists(
            *missing, &exists, gnarl::Span(), &error));
        ASSERT(!exists);
        ASSERT(!error.has_error());

        std::optional<gnarl::Path> logical = workspace->path_access().from_host(
            workspace->path_access().source_root() / "Buildfile", gnarl::Span(), &error);
        ASSERT(logical.has_value());
        ASSERT_EQ(logical->string(), "//Buildfile");

        error = gnarl::Error();
        ASSERT(!workspace->path_access().from_host(
            std::filesystem::temp_directory_path(), gnarl::Span(), &error));
        ASSERT(!error.has_error());
    }
    gnarl::Workspace::destroy(workspace);
    return true;
}
