#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>
#include <optional>
#include <string>
#include <string_view>

#include "basic/test.h"
#include "gnarl/builder.h"
#include "gnarl/ninja_writer.h"
#include "gnarl/target_output.h"
#include "gnarl/workspace.h"

namespace {

namespace fs = std::filesystem;

fs::path fixture_path() {
    return (fs::absolute(__FILE__).parent_path() / "fixtures" / "ninja_writer")
        .lexically_normal();
}

std::string read_file(const fs::path& path) {
    std::ifstream input(path);
    return std::string(std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>());
}

class NinjaWriterFixture final {
public:
    NinjaWriterFixture() {
        const fs::path source_root = fixture_path();
        m_build_dir = source_root.parent_path() / "task7 writer build $#";
        fs::remove_all(m_build_dir);
        m_workspace = gnarl::Workspace::create({
            .source_dir = source_root.string(),
            .build_config = {
                .root_build_dir = m_build_dir.string(),
                .root_out_dir = (m_build_dir / "out").string(),
                .root_gen_dir = (m_build_dir / "gen").string(),
            },
        });
        m_context = std::make_unique<gnarl::Workspace::Context>(m_workspace);
        m_builder = gnarl::Builder::initialize(&m_error);
        if (!m_builder)
            return;
        m_builder->resolve_node_tree("//", &m_error);
        if (m_error.has_error())
            return;
        std::optional<gnarl::TargetOutputPlan> outputs =
            gnarl::map_target_outputs(*m_builder, &m_error);
        if (!outputs)
            return;
        std::optional<gnarl::TypedDependencyPlan> dependencies =
            gnarl::create_typed_dependency_plan(*m_builder, *outputs, &m_error);
        if (!dependencies)
            return;
        m_plan = gnarl::create_ninja_writer_plan(
            *outputs, *m_builder->effective_configs(), *dependencies,
            *m_workspace, "/usr/bin/gnarl");
    }

    ~NinjaWriterFixture() {
        m_context.reset();
        gnarl::Workspace::destroy(m_workspace);
        fs::remove_all(m_build_dir);
    }

    bool succeeded() const {
        return m_builder.has_value() && m_plan.has_value() && !m_error.has_error();
    }

    const gnarl::NinjaWriterPlan& plan() const { return *m_plan; }
    const fs::path& build_dir() const { return m_build_dir; }

private:
    fs::path m_build_dir;
    gnarl::Workspace* m_workspace = nullptr;
    std::unique_ptr<gnarl::Workspace::Context> m_context;
    gnarl::Error m_error;
    std::optional<gnarl::Builder> m_builder;
    std::optional<gnarl::NinjaWriterPlan> m_plan;
};

}

TEST(NinjaWriterEmitsValidatedTargetTopologyAndStablePlans) {
    NinjaWriterFixture fixture;
    ASSERT(fixture.succeeded());
    fs::create_directories(fixture.build_dir() / "out");
    {
        std::ofstream stale(fixture.build_dir() / "out/stale.ninja");
        stale << "preserve this generated Ninja file\n";
    }
    gnarl::write_ninja_files(fixture.plan());

    const fs::path manifest_path = fixture.build_dir() / "build.ninja";
    const std::string manifest = read_file(manifest_path);
    std::string escaped_build_dir = fixture.build_dir().string();
    escaped_build_dir.replace(escaped_build_dir.find('$'), 1, "$$");
    ASSERT(manifest.find("rule gnarl_cc\n") != std::string::npos);
    ASSERT(manifest.find("rule gnarl_cxx\n") != std::string::npos);
    ASSERT(manifest.find("rule gnarl_archive\n") != std::string::npos);
    ASSERT(manifest.find("rule gnarl_link\n") != std::string::npos);
    ASSERT(manifest.find("rule gnarl_regen\n") != std::string::npos);
    ASSERT(manifest.find("  command = cd '") != std::string::npos);
    ASSERT(manifest.find("' gen '" + escaped_build_dir + "'\n")
           != std::string::npos);
    ASSERT(manifest.find("build build.ninja: gnarl_regen") != std::string::npos);
    ASSERT(manifest.find("generator = 1\n") != std::string::npos);
    ASSERT(manifest.find("../ninja_writer/.gnarl") != std::string::npos);
    ASSERT(manifest.find("../ninja_writer/BUILD.gn") != std::string::npos);
    ASSERT(manifest.find("../ninja_writer/sub/BUILD.gn") != std::string::npos);
    ASSERT(manifest.find("command = cc $flags -MMD -MF $out.d -MQ $out -c $in -o $out")
           != std::string::npos);
    ASSERT(manifest.find("command = c++ $flags -MMD -MF $out.d -MQ $out -c $in -o $out")
           != std::string::npos);
    ASSERT(manifest.find("depfile = $out.d") != std::string::npos);
    ASSERT(manifest.find("command = ar rcs $out $in") != std::string::npos);
    ASSERT(manifest.find("command = c++ $ldflags $in $libs -o $out")
           != std::string::npos);
    for (const std::string_view binding :
         {"object_arg =", "source_arg =", "depfile_arg =", "output_arg =", "input_args ="})
        ASSERT(manifest.find(binding) == std::string::npos);
    ASSERT(manifest.find("subninja out/app.ninja\n") != std::string::npos);
    ASSERT(manifest.find("subninja out/archive.ninja\n") != std::string::npos);
    ASSERT(manifest.find("subninja out/data_tool.ninja\n") != std::string::npos);
    ASSERT(manifest.find("subninja out/objects.ninja\n") != std::string::npos);
    ASSERT(manifest.find("subninja out/sub/nested.ninja\n") != std::string::npos);
    ASSERT(manifest.find("default all\n") != std::string::npos);
    ASSERT_EQ(read_file(fixture.build_dir() / "out/stale.ninja"),
              "preserve this generated Ninja file\n");

    const std::string archive = read_file(fixture.build_dir() / "out/archive.ninja");
    ASSERT(archive.find("build out/archive.archive.o: gnarl_cc ../ninja_writer/archive.c")
           != std::string::npos);
    ASSERT(archive.find("build out/libarchive.a: gnarl_archive out/archive.archive.o || "
                        "out/source$ space/objects.odd$$#colon$:name'file.o")
           != std::string::npos);
    ASSERT(archive.find("input_args =") == std::string::npos);
    ASSERT(archive.find("output_arg =") == std::string::npos);
    const std::string app = read_file(fixture.build_dir() / "out/app.ninja");
    ASSERT(app.find("build out/app: gnarl_link out/app.main.o "
                    "out/source$ space/objects.odd$$#colon$:name'file.o "
                    "out/libarchive.a out/sub/nested.nested.o || "
                    "out/data_tool.data_tool.o out/data_tool")
           != std::string::npos);
    ASSERT(app.find("  ldflags = '-Wl,flag;literal$$HOME'") != std::string::npos);
    ASSERT(app.find("  libs = '-lm'") != std::string::npos);
    ASSERT(app.find("  input_args =") == std::string::npos);
    ASSERT(app.find("  output_arg =") == std::string::npos);

    const fs::path fragment_path = fixture.build_dir() / "out/objects.ninja";
    const std::string first_fragment = read_file(fragment_path);
    ASSERT(first_fragment.find("build out/source$ space/objects.odd$$#colon$:name'file.o: "
                               "gnarl_cxx ../ninja_writer/source$ space/"
                               "odd$$#colon$:name'file.cc")
           != std::string::npos);
    ASSERT(first_fragment.find("  source_arg =") == std::string::npos);
    ASSERT(first_fragment.find("  object_arg =") == std::string::npos);
    ASSERT(first_fragment.find("  depfile_arg =") == std::string::npos);
    ASSERT(first_fragment.find("'-DVALUE=one two;$$HOME:literal'\\'''")
           != std::string::npos);
    ASSERT(first_fragment.find("'-DFEATURE=space value'") != std::string::npos);
    ASSERT(first_fragment.find("'-I") != std::string::npos);
    gnarl::write_ninja_files(fixture.plan());
    ASSERT_EQ(read_file(manifest_path), manifest);
    ASSERT_EQ(read_file(fragment_path), first_fragment);
    ASSERT(read_file(fixture.build_dir() / "out/sub/nested.ninja")
               .find("build out/sub/nested.nested.o: gnarl_cc ../ninja_writer/sub/nested.c")
           != std::string::npos);
    return true;
}

TEST(NinjaWriterKeepsCompilerDepfilesSeparateFromGeneratorInputs) {
    NinjaWriterFixture fixture;
    ASSERT(fixture.succeeded());
    gnarl::write_ninja_files(fixture.plan());

    const std::string manifest = read_file(fixture.build_dir() / "build.ninja");
    ASSERT(manifest.find("build.ninja.d") == std::string::npos);
    ASSERT(manifest.find("deps = gcc") != std::string::npos);

    const std::string objects = read_file(fixture.build_dir() / "out/objects.ninja");
    ASSERT(objects.find("depfile = out/source$ space/objects.odd$$#colon$:name'file.o.d")
           == std::string::npos);
    ASSERT(objects.find("depfile_arg =") == std::string::npos);
    ASSERT(objects.find("command = clang++ $flags -MMD -MF $out.d -MQ $out -c $in -o $out")
           == std::string::npos);
    ASSERT(manifest.find("depfile = $out.d") != std::string::npos);
    return true;
}
