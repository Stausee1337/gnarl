#include <filesystem>
#include <string>

#include "basic/test.h"
#include "gnarl/scope.h"
#include "gnarl/source_file.h"
#include "gnarl/workspace.h"

TEST(WorkspaceExposesBuildRootsToChildScopes) {
    gnarl::Workspace* workspace = gnarl::Workspace::create({
        .source_dir = std::filesystem::current_path().string(),
        .build_config = {
            .root_build_dir = "/workspace/build",
            .root_out_dir = "/workspace/build/out",
            .root_gen_dir = "/workspace/build/gen",
        },
    });

    {
        gnarl::Workspace::Context context(workspace);
        gnarl::SourceFile file(
            gnarl::SourceFile::BuildRoot, gnarl::Path("//BUILD.gn"), "");
        gnarl::Scope scope(workspace->globals(), file, nullptr);
        ASSERT_EQ(workspace->build_config().root_build_dir, "/workspace/build");
        ASSERT_EQ(workspace->build_config().root_out_dir, "/workspace/build/out");
        ASSERT_EQ(workspace->build_config().root_gen_dir, "/workspace/build/gen");

        const gnarl::Value* build_dir = scope.get_value("root_build_dir");
        const gnarl::Value* out_dir = scope.get_value("root_out_dir");
        const gnarl::Value* gen_dir = scope.get_value("root_gen_dir");
        ASSERT(build_dir != nullptr);
        ASSERT(out_dir != nullptr);
        ASSERT(gen_dir != nullptr);
        ASSERT_EQ(build_dir->as_string(), "/workspace/build");
        ASSERT_EQ(out_dir->as_string(), "/workspace/build/out");
        ASSERT_EQ(gen_dir->as_string(), "/workspace/build/gen");
    }

    gnarl::Workspace::destroy(workspace);
    return true;
}
