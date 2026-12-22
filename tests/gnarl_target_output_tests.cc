#include <filesystem>
#include <string>
#include <vector>

#include "basic/test.h"
#include "gnarl/builder.h"
#include "gnarl/build_root.h"
#include "gnarl/label.h"
#include "gnarl/target_output.h"
#include "gnarl/workspace.h"

namespace {

std::filesystem::path fixture_path(std::string_view name) {
    return (std::filesystem::absolute(__FILE__).parent_path() / "fixtures" / name)
        .lexically_normal();
}

gnarl::BuildConfig build_config_for(const std::filesystem::path& fixture) {
    const std::filesystem::path build_dir = fixture.parent_path() / "task3-build";
    return {
        .root_build_dir = build_dir.string(),
        .root_out_dir = (build_dir / "out").string(),
        .root_gen_dir = (build_dir / "gen").string(),
    };
}

const gnarl::MappedTargetOutputs* find_target_output(
    const gnarl::TargetOutputPlan& plan,
    std::string_view label) {
    for (const auto& target : plan.targets) {
        if (target.target->label().canonical() == label)
            return &target;
    }
    return nullptr;
}

}

TEST(BuilderTargetIdentityOrderingAndOutputMapping) {
    const std::filesystem::path fixture = fixture_path("target_output");
    gnarl::Workspace* workspace = gnarl::Workspace::create({
        .source_dir = fixture.string(),
        .build_config = build_config_for(fixture),
    });
    {
        gnarl::Workspace::Context context(workspace);
        gnarl::Error error;
        std::optional<gnarl::Builder> builder = gnarl::Builder::initialize(&error);
        ASSERT(builder.has_value());
        builder->resolve_node_tree("//", &error);
        ASSERT(!error.has_error());

        const auto targets = builder->target_nodes();
        ASSERT_EQ(targets.size(), 4u);
        ASSERT_EQ(targets[0]->label().canonical(), "//:app");
        ASSERT_EQ(targets[1]->label().canonical(), "//:compile");
        ASSERT_EQ(targets[2]->label().canonical(), "//:lib");
        ASSERT_EQ(targets[3]->label().canonical(), "//sub:subbin");
        ASSERT_EQ(targets[3]->label().target_root().string(), "//sub");
        ASSERT_EQ(targets[3]->label().name(), "subbin");
        ASSERT_EQ(targets[0]->identity().toolchain, "mvp");
        ASSERT_EQ(builder->config_nodes().size(), 1u);
        ASSERT_EQ(builder->config_nodes()[0]->label().canonical(), "//:cfg");

        const auto& config = builder->config_nodes()[0]->flags();
        ASSERT_EQ(
            std::string(config.resolved_include_dirs[0].path.string()),
            "//include");
        ASSERT_EQ(
            std::string(config.resolved_lib_dirs[0].path.string()),
            "//lib");
        const auto& compile_flags = targets[1]->flags();
        ASSERT_EQ(
            std::string(compile_flags.resolved_include_dirs[0].path.string()),
            "//target_inc");
        ASSERT_EQ(
            std::string(compile_flags.resolved_lib_dirs[0].path.string()),
            "//target_lib");

        std::optional<gnarl::TargetOutputPlan> plan =
            gnarl::map_target_outputs(*builder, &error);
        ASSERT(plan.has_value());
        const std::filesystem::path root_out = build_config_for(fixture).root_out_dir;
        ASSERT_EQ(
            plan->manifest_path,
            (std::filesystem::path(build_config_for(fixture).root_build_dir)
             / "build.ninja").string());
        ASSERT_EQ(plan->reserved_gen_dir, build_config_for(fixture).root_gen_dir);

        const auto* app = find_target_output(*plan, "//:app");
        ASSERT(app != nullptr);
        ASSERT_EQ(app->fragment_path, (root_out / "app.ninja").string());
        ASSERT_EQ(*app->artifact_path, (root_out / "app").string());
        ASSERT_EQ(app->object_paths.size(), 1u);
        ASSERT_EQ(app->object_paths[0], (root_out / "src/app.main.o").string());

        const auto* compile = find_target_output(*plan, "//:compile");
        ASSERT(compile != nullptr);
        ASSERT_EQ(compile->object_paths.size(), 2u);
        ASSERT_EQ(compile->object_paths[0], (root_out / "src/compile.main.o").string());
        ASSERT_EQ(compile->object_paths[1], (root_out / "src/other/compile.main.o").string());

        const auto* archive = find_target_output(*plan, "//:lib");
        ASSERT(archive != nullptr);
        ASSERT_EQ(*archive->artifact_path, (root_out / "liblib.a").string());

        const auto* subtarget = find_target_output(*plan, "//sub:subbin");
        ASSERT(subtarget != nullptr);
        ASSERT_EQ(subtarget->fragment_path, (root_out / "sub/subbin.ninja").string());
        ASSERT_EQ(*subtarget->artifact_path, (root_out / "sub/subbin").string());
        ASSERT_EQ(subtarget->object_paths[0], (root_out / "nested/subbin.main.o").string());
    }
    gnarl::Workspace::destroy(workspace);
    return true;
}

TEST(TargetOutputRejectsSymlinkEscapeForHeaderSource) {
    const std::filesystem::path fixture = fixture_path("target_output_bad_source");
    gnarl::Workspace* workspace = gnarl::Workspace::create({
        .source_dir = fixture.string(),
        .build_config = build_config_for(fixture),
    });
    {
        gnarl::Workspace::Context context(workspace);
        gnarl::Error error;
        std::optional<gnarl::Builder> builder = gnarl::Builder::initialize(&error);
        ASSERT(builder.has_value());
        builder->resolve_node_tree("//", &error);
        ASSERT(!error.has_error());
        std::optional<gnarl::TargetOutputPlan> plan =
            gnarl::map_target_outputs(*builder, &error);
        ASSERT(!plan.has_value());
        ASSERT(error.has_error());
        ASSERT_EQ(error.message(), "Source path escapes the canonical source root");
    }
    gnarl::Workspace::destroy(workspace);
    return true;
}

TEST(TargetLabelsNormalizeBuildRootsAndRejectEscapes) {
    const std::filesystem::path fixture = fixture_path("target_output");
    gnarl::Workspace* workspace = gnarl::Workspace::create({
        .source_dir = fixture.string(),
    });
    {
        gnarl::Workspace::Context context(workspace);
        gnarl::Error error;
        std::optional<gnarl::Label> normalized = gnarl::Label::parse(
            "child/../nested:target", gnarl::Span(), "//root", &error);
        ASSERT(normalized.has_value());
        ASSERT_EQ(normalized->target_root().string(), "//root/nested");

        error = gnarl::Error();
        std::optional<gnarl::Label> escaping = gnarl::Label::parse(
            "../../outside:target", gnarl::Span(), "//root", &error);
        ASSERT(!escaping.has_value());
        ASSERT(error.has_error());
        ASSERT_EQ(error.help(), "The build root escapes the source root");

        error = gnarl::Error();
        gnarl::BuildRoot* root = workspace->get_or_load_build_root("//sub/../", &error);
        ASSERT(root != nullptr);
        ASSERT(!error.has_error());
        ASSERT_EQ(root->path().string(), "//");

        error = gnarl::Error();
        ASSERT(workspace->get_or_load_build_root("//../outside", &error) == nullptr);
        ASSERT_EQ(error.help(), "The build root escapes the source root");
    }
    gnarl::Workspace::destroy(workspace);
    return true;
}

TEST(TargetDeclarationsRejectInputsAtValidationBoundary) {
    const std::filesystem::path fixture = fixture_path("target_output_unsupported");
    gnarl::Workspace* workspace = gnarl::Workspace::create({
        .source_dir = fixture.string(),
    });
    {
        gnarl::Workspace::Context context(workspace);
        gnarl::Error error;
        std::optional<gnarl::Builder> builder = gnarl::Builder::initialize(&error);
        ASSERT(builder.has_value());
        builder->resolve_node_tree("//", &error);
        ASSERT(error.has_error());
        ASSERT_EQ(error.message(), "Unsupported variable 'inputs'");
    }
    gnarl::Workspace::destroy(workspace);
    return true;
}

TEST(TargetDeclarationsRejectOutputOverrides) {
    const std::filesystem::path fixture = fixture_path("target_output_override");
    gnarl::Workspace* workspace = gnarl::Workspace::create({
        .source_dir = fixture.string(),
    });
    {
        gnarl::Workspace::Context context(workspace);
        gnarl::Error error;
        std::optional<gnarl::Builder> builder = gnarl::Builder::initialize(&error);
        ASSERT(builder.has_value());
        builder->resolve_node_tree("//", &error);
        ASSERT(error.has_error());
        ASSERT_EQ(error.message(), "Unsupported variable 'output_name'");
    }
    gnarl::Workspace::destroy(workspace);
    return true;
}

TEST(TargetOutputRejectsInvalidTargetNames) {
    const std::filesystem::path fixture = fixture_path("target_output_invalid_name");
    gnarl::Workspace* workspace = gnarl::Workspace::create({
        .source_dir = fixture.string(),
        .build_config = build_config_for(fixture),
    });
    {
        gnarl::Workspace::Context context(workspace);
        gnarl::Error error;
        std::optional<gnarl::Builder> builder = gnarl::Builder::initialize(&error);
        ASSERT(builder.has_value());
        builder->resolve_node_tree("//", &error);
        ASSERT(!error.has_error());
        ASSERT(!gnarl::map_target_outputs(*builder, &error).has_value());
        ASSERT_EQ(error.message(), "Invalid target identity '//:bad.name'");
    }
    gnarl::Workspace::destroy(workspace);
    return true;
}

TEST(TargetOutputRejectsFileDirectoryPrefixConflicts) {
    const std::filesystem::path fixture = fixture_path("target_output_prefix");
    gnarl::Workspace* workspace = gnarl::Workspace::create({
        .source_dir = fixture.string(),
        .build_config = build_config_for(fixture),
    });
    {
        gnarl::Workspace::Context context(workspace);
        gnarl::Error error;
        std::optional<gnarl::Builder> builder = gnarl::Builder::initialize(&error);
        ASSERT(builder.has_value());
        builder->resolve_node_tree("//", &error);
        ASSERT(!error.has_error());
        ASSERT_EQ(builder->target_nodes().size(), 2u);
        ASSERT_EQ(builder->target_nodes()[0]->label().canonical(), "//:foo");
        ASSERT_EQ(builder->target_nodes()[1]->label().canonical(), "//foo:child");
        ASSERT(!gnarl::map_target_outputs(*builder, &error).has_value());
        ASSERT(error.message().find("Generated file/directory path conflict") == 0);
    }
    gnarl::Workspace::destroy(workspace);
    return true;
}

TEST(TargetOutputRejectsDuplicateObjectPathsAcrossRoots) {
    const std::filesystem::path fixture = fixture_path("target_output_collision");
    gnarl::Workspace* workspace = gnarl::Workspace::create({
        .source_dir = fixture.string(),
        .build_config = build_config_for(fixture),
    });
    {
        gnarl::Workspace::Context context(workspace);
        gnarl::Error error;
        std::optional<gnarl::Builder> builder = gnarl::Builder::initialize(&error);
        ASSERT(builder.has_value());
        builder->resolve_node_tree("//", &error);
        ASSERT(!error.has_error());
        ASSERT_EQ(builder->target_nodes().size(), 2u);
        ASSERT_EQ(builder->target_nodes()[0]->label().canonical(), "//:first");
        ASSERT_EQ(builder->target_nodes()[1]->label().canonical(), "//sub:first");
        ASSERT(!gnarl::map_target_outputs(*builder, &error).has_value());
        ASSERT(error.has_error());
        ASSERT(error.message().find("Duplicate generated output") == 0);
    }
    gnarl::Workspace::destroy(workspace);
    return true;
}
