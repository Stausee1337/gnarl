#include <algorithm>
#include <filesystem>
#include <memory>
#include <optional>
#include <string_view>

#include "basic/test.h"
#include "gnarl/builder.h"
#include "gnarl/link_plan.h"
#include "gnarl/target_output.h"
#include "gnarl/workspace.h"

namespace {

std::filesystem::path fixture_path(std::string_view name) {
    return (std::filesystem::absolute(__FILE__).parent_path() / "fixtures" / name)
        .lexically_normal();
}

class LinkPlanFixture final {
public:
    explicit LinkPlanFixture(std::string_view name, std::string_view root = "//") {
        const std::filesystem::path fixture = fixture_path(name);
        const std::filesystem::path build_dir = fixture.parent_path() / "task6-build";
        m_workspace = gnarl::Workspace::create({
            .source_dir = fixture.string(),
            .build_config = {
                .root_build_dir = build_dir.string(),
                .root_out_dir = (build_dir / "out").string(),
                .root_gen_dir = (build_dir / "gen").string(),
            },
        });
        m_context = std::make_unique<gnarl::Workspace::Context>(m_workspace);
        m_builder = gnarl::Builder::initialize(&m_error);
        if (!m_builder)
            return;
        m_builder->resolve_node_tree(root, &m_error);
        if (m_error.has_error())
            return;
        auto outputs = gnarl::map_target_outputs(*m_builder, &m_error);
        if (!outputs)
            return;
        m_plan = gnarl::create_typed_dependency_plan(*m_builder, *outputs, &m_error);
    }

    ~LinkPlanFixture() {
        m_context.reset();
        gnarl::Workspace::destroy(m_workspace);
    }

    bool succeeded() const {
        return m_builder.has_value() && m_plan.has_value() && !m_error.has_error();
    }

    const gnarl::Error& error() const { return m_error; }
    const gnarl::TypedDependencyPlan& plan() const { return *m_plan; }

private:
    gnarl::Workspace* m_workspace = nullptr;
    std::unique_ptr<gnarl::Workspace::Context> m_context;
    gnarl::Error m_error;
    std::optional<gnarl::Builder> m_builder;
    std::optional<gnarl::TypedDependencyPlan> m_plan;
};

const gnarl::ExecutableLinkPlan* find_executable(
    const gnarl::TypedDependencyPlan& plan,
    std::string_view label) {
    for (const gnarl::ExecutableLinkPlan& executable : plan.executables) {
        if (executable.target_label == label)
            return &executable;
    }
    return nullptr;
}

const gnarl::PlannedTarget* find_target(
    const gnarl::TypedDependencyPlan& plan,
    std::string_view label) {
    for (const gnarl::PlannedTarget& target : plan.targets) {
        if (target.canonical_label == label)
            return &target;
    }
    return nullptr;
}

}

TEST(TypedLinkPlanOrdersOwnObjectsAndDependentClosure) {
    LinkPlanFixture fixture("link_plan");
    ASSERT(fixture.succeeded());
    const auto* app = find_executable(fixture.plan(), "//:app_deps");
    ASSERT(app != nullptr);
    ASSERT_EQ(app->ordered_inputs.size(), 4u);
    ASSERT_EQ(app->ordered_inputs[0].kind, gnarl::LinkInput::Kind::Object);
    ASSERT_EQ(app->ordered_inputs[0].target_label, "//:app_deps");
    ASSERT_EQ(app->ordered_inputs[1].kind, gnarl::LinkInput::Kind::Object);
    ASSERT_EQ(app->ordered_inputs[1].target_label, "//:ss");
    ASSERT_EQ(app->ordered_inputs[2].kind, gnarl::LinkInput::Kind::Archive);
    ASSERT_EQ(app->ordered_inputs[2].target_label, "//:a");
    ASSERT_EQ(app->ordered_inputs[3].kind, gnarl::LinkInput::Kind::Archive);
    ASSERT_EQ(app->ordered_inputs[3].target_label, "//:b");
    ASSERT_EQ(app->archive_paths.size(), 2u);
    ASSERT_EQ(app->ordered_inputs[3].path, app->archive_paths[1]);
    return true;
}

TEST(TypedLinkPlanTreatsDepsAndPublicDepsAsEquivalentAndDeduplicatesArchives) {
    LinkPlanFixture fixture("link_plan");
    ASSERT(fixture.succeeded());
    const auto* deps = find_executable(fixture.plan(), "//:app_deps");
    const auto* public_deps = find_executable(fixture.plan(), "//:app_public");
    ASSERT(deps != nullptr);
    ASSERT(public_deps != nullptr);
    ASSERT_EQ(deps->ordered_inputs.size(), public_deps->ordered_inputs.size());
    for (size_t i = 1; i < deps->ordered_inputs.size(); ++i) {
        ASSERT_EQ(deps->ordered_inputs[i].kind, public_deps->ordered_inputs[i].kind);
        ASSERT_EQ(deps->ordered_inputs[i].path, public_deps->ordered_inputs[i].path);
        ASSERT_EQ(
            deps->ordered_inputs[i].target_label,
            public_deps->ordered_inputs[i].target_label);
    }
    ASSERT_EQ(deps->archive_paths.size(), 2u);
    ASSERT(std::find(
               deps->archive_paths.begin(), deps->archive_paths.end(),
               deps->ordered_inputs[3].path)
           != deps->archive_paths.end());
    return true;
}

TEST(TypedLinkPlanCarriesCompileUnitsAndOutputIdentity) {
    LinkPlanFixture fixture("link_plan");
    ASSERT(fixture.succeeded());
    const auto* source_set = find_target(fixture.plan(), "//:ss");
    const auto* app = find_target(fixture.plan(), "//:app_deps");
    ASSERT(source_set != nullptr);
    ASSERT(app != nullptr);
    ASSERT_EQ(source_set->compile_units.size(), 1u);
    ASSERT_EQ(source_set->compile_units[0].language, gnarl::SourceLanguage::Cxx);
    ASSERT(source_set->compile_units[0].source_path.ends_with("/src/ss.cc"));
    ASSERT(source_set->compile_units[0].object_path.ends_with("/out/src/ss.ss.o"));
    ASSERT_EQ(app->canonical_label, "//:app_deps");
    ASSERT(app->artifact_path.has_value());
    ASSERT(app->artifact_path->ends_with("/out/app_deps"));
    return true;
}

TEST(TypedLinkPlanKeepsLinkSettingsAndExcludesDataDependencies) {
    LinkPlanFixture fixture("link_plan");
    ASSERT(fixture.succeeded());
    const auto* app = find_executable(fixture.plan(), "//:app_deps");
    const auto* planned_app = find_target(fixture.plan(), "//:app_deps");
    ASSERT(app != nullptr);
    ASSERT(planned_app != nullptr);
    ASSERT_EQ(app->ldflags.size(), 7u);
    ASSERT_EQ(app->ldflags[0], "shared-ld");
    ASSERT_EQ(app->ldflags[1], "nested-ld");
    ASSERT_EQ(app->ldflags[2], "app-ld");
    ASSERT_EQ(app->ldflags[3], "ss-ld");
    ASSERT_EQ(app->ldflags[4], "a-ld");
    ASSERT_EQ(app->ldflags[5], "private-ld");
    ASSERT_EQ(app->ldflags[6], "b-ld");
    ASSERT_EQ(app->libs.size(), 7u);
    ASSERT_EQ(app->libs[0], "shared");
    ASSERT_EQ(app->libs[1], "nested");
    ASSERT_EQ(app->libs[2], "app");
    ASSERT_EQ(app->libs[3], "ss");
    ASSERT_EQ(app->libs[4], "a");
    ASSERT_EQ(app->libs[5], "private");
    ASSERT_EQ(app->libs[6], "b");
    ASSERT_EQ(app->lib_dirs.size(), 7u);
    ASSERT(app->lib_dirs[0].ends_with("/shared_lib"));
    ASSERT(app->lib_dirs[1].ends_with("/nested_lib"));
    ASSERT(app->lib_dirs[2].ends_with("/app_lib"));
    ASSERT(app->lib_dirs[3].ends_with("/ss_lib"));
    ASSERT(app->lib_dirs[4].ends_with("/a_lib"));
    ASSERT(app->lib_dirs[5].ends_with("/private_lib"));
    ASSERT(app->lib_dirs[6].ends_with("/b_lib"));
    ASSERT_EQ(planned_app->dependencies.size(), 4u);
    ASSERT_EQ(
        planned_app->dependencies[3].kind,
        gnarl::ResolvedBuildGraph::TargetEdgeKind::DataDeps);
    ASSERT_EQ(planned_app->dependencies[3].canonical_label, "//:data_tool");
    ASSERT(std::find(app->object_paths.begin(), app->object_paths.end(), "data_tool")
           == app->object_paths.end());
    ASSERT(std::find(app->archive_paths.begin(), app->archive_paths.end(), "data_tool")
           == app->archive_paths.end());
    ASSERT(std::find(app->ldflags.begin(), app->ldflags.end(), "data-ld")
           == app->ldflags.end());
    ASSERT(std::find(app->libs.begin(), app->libs.end(), "data")
           == app->libs.end());
    return true;
}

TEST(TypedLinkPlanningRejectsInvalidAndUnsupportedDependencyKindsWithSpans) {
    {
        LinkPlanFixture fixture("graph_validation", "//invalid_public_edge");
        ASSERT(!fixture.succeeded());
        ASSERT_EQ(fixture.error().message(),
                  "Invalid public_deps edge from '//invalid_public_edge:consumer' to "
                  "'//invalid_public_edge:tool'");
        ASSERT(fixture.error().position().file() != nullptr);
    }
    {
        LinkPlanFixture fixture("graph_validation", "//unsupported_target");
        ASSERT(!fixture.succeeded());
        ASSERT_EQ(fixture.error().message(), "Unsupported target kind");
        ASSERT(fixture.error().position().file() != nullptr);
    }
    {
        LinkPlanFixture fixture("graph_validation", "//unsupported_dependency");
        ASSERT(!fixture.succeeded());
        ASSERT_EQ(fixture.error().message(), "Unsupported target kind");
        ASSERT(fixture.error().position().file() != nullptr);
        ASSERT_EQ(fixture.error().position().lineno(), 2u);
    }
    return true;
}
