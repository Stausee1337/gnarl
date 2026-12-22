#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <stdint.h>

#include "basic/test.h"
#include "gnarl/builder.h"
#include "gnarl/error.h"
#include "gnarl/graph_resolution.h"
#include "gnarl/workspace.h"

namespace {

std::filesystem::path fixture_path() {
    return (std::filesystem::absolute(__FILE__).parent_path()
            / "fixtures" / "graph_validation")
        .lexically_normal();
}

class GraphFixture final {
public:
    explicit GraphFixture(std::string_view root) {
        m_workspace = gnarl::Workspace::create({
            .source_dir = fixture_path().string(),
        });
        m_context = std::make_unique<gnarl::Workspace::Context>(m_workspace);
        m_builder = gnarl::Builder::initialize(&m_error);
        if (m_builder)
            m_builder->resolve_node_tree(root, &m_error);
    }

    ~GraphFixture() {
        m_context.reset();
        gnarl::Workspace::destroy(m_workspace);
    }

    bool succeeded() const {
        return m_builder.has_value() && !m_error.has_error();
    }

    const gnarl::Error& error() const { return m_error; }
    const gnarl::Builder& builder() const { return *m_builder; }

private:
    gnarl::Workspace* m_workspace = nullptr;
    std::unique_ptr<gnarl::Workspace::Context> m_context;
    gnarl::Error m_error;
    std::optional<gnarl::Builder> m_builder;
};

}

TEST(GraphValidationDetectsDirectTargetCycle) {
    GraphFixture fixture("//direct_cycle");
    ASSERT(!fixture.succeeded());
    ASSERT_EQ(
        fixture.error().message(),
        "Target dependency cycle: //direct_cycle:a -> //direct_cycle:a");
    ASSERT(fixture.error().position().file() != nullptr);
    ASSERT_EQ(fixture.error().position().lineno(), 2u);
    ASSERT(fixture.builder().graph() == nullptr);
    return true;
}

TEST(GraphValidationDetectsIndirectTargetCycle) {
    GraphFixture fixture("//indirect_cycle");
    ASSERT(!fixture.succeeded());
    ASSERT_EQ(
        fixture.error().message(),
        "Target dependency cycle: //indirect_cycle:a -> //indirect_cycle:b "
        "-> //indirect_cycle:a");
    ASSERT(fixture.error().position().file() != nullptr);
    ASSERT_EQ(fixture.error().position().lineno(), 2u);
    return true;
}

TEST(GraphValidationDetectsDataDependencyCycle) {
    GraphFixture fixture("//data_cycle");
    ASSERT(!fixture.succeeded());
    ASSERT_EQ(
        fixture.error().message(),
        "Target dependency cycle: //data_cycle:a -> //data_cycle:b -> //data_cycle:a");
    ASSERT(fixture.error().position().file() != nullptr);
    return true;
}

TEST(GraphValidationReportsMissingTargetSeparatelyFromCycles) {
    GraphFixture fixture("//missing_label");
    ASSERT(!fixture.succeeded());
    ASSERT_EQ(fixture.error().message(), "Missing node 'absent'");
    ASSERT(fixture.error().position().file() != nullptr);
    ASSERT(fixture.builder().graph() == nullptr);
    return true;
}

TEST(GraphCycleDiagnosticsAreDeterministic) {
    std::string first_message;
    std::string first_help;
    uint32_t first_line = 0;
    {
        GraphFixture first("//cross_root");
        ASSERT(!first.succeeded());
        first_message = first.error().message();
        first_help = first.error().help();
        first_line = first.error().position().lineno();
    }

    GraphFixture second("//cross_root");
    ASSERT(!second.succeeded());
    ASSERT_EQ(first_message, second.error().message());
    ASSERT_EQ(first_line, second.error().position().lineno());
    ASSERT_EQ(first_help, second.error().help());
    return true;
}

TEST(GraphValidationDetectsCrossRootTargetCycle) {
    GraphFixture fixture("//cross_root");
    ASSERT(!fixture.succeeded());
    ASSERT_EQ(
        fixture.error().message(),
        "Target dependency cycle: //cross_root:app -> //cross_root_dep:dep "
        "-> //cross_root:app");
    ASSERT(fixture.error().position().file() != nullptr);
    return true;
}

TEST(GraphValidationRetainsAcyclicTypedEdges) {
    GraphFixture fixture("//acyclic");
    ASSERT(fixture.succeeded());
    const gnarl::ResolvedBuildGraph* graph = fixture.builder().graph();
    ASSERT(graph != nullptr);
    ASSERT_EQ(graph->targets().size(), 3u);
    ASSERT_EQ(graph->configs().size(), 2u);
    ASSERT_EQ(
        graph->targets()[0].target->identity().canonical_label,
        "//acyclic:app");
    ASSERT_EQ(graph->targets()[0].dependencies.size(), 2u);
    ASSERT_EQ(
        graph->targets()[0].dependencies[0].kind,
        gnarl::ResolvedBuildGraph::TargetEdgeKind::Deps);
    ASSERT_EQ(
        graph->targets()[0].dependencies[0].target->identity().canonical_label,
        "//acyclic:middle");
    ASSERT_EQ(
        graph->targets()[0].dependencies[1].kind,
        gnarl::ResolvedBuildGraph::TargetEdgeKind::DataDeps);
    ASSERT_EQ(
        graph->targets()[0].dependencies[1].target->identity().canonical_label,
        "//acyclic:leaf");
    ASSERT_EQ(graph->targets()[1].configs.size(), 1u);
    ASSERT_EQ(
        graph->targets()[1].configs[0].kind,
        gnarl::ResolvedBuildGraph::TargetConfigEdgeKind::Configs);
    ASSERT_EQ(
        graph->targets()[1].configs[0].config->identity().canonical_label,
        "//acyclic:flags");
    ASSERT_EQ(graph->configs()[1].configs.size(), 1u);
    ASSERT_EQ(
        graph->configs()[1].configs[0].config->identity().canonical_label,
        "//acyclic:base");
    return true;
}

TEST(GraphValidationDetectsConfigCompositionCycles) {
    GraphFixture fixture("//config_cycle");
    ASSERT(!fixture.succeeded());
    ASSERT_EQ(
        fixture.error().message(),
        "Config composition cycle: //config_cycle:a -> //config_cycle:b "
        "-> //config_cycle:a");
    ASSERT(fixture.error().position().file() != nullptr);
    return true;
}

TEST(GraphValidationRejectsInvalidLinkDependencyKinds) {
    GraphFixture fixture("//invalid_link_edge");
    ASSERT(!fixture.succeeded());
    ASSERT_EQ(
        fixture.error().message(),
        "Invalid deps edge from '//invalid_link_edge:consumer' to "
        "'//invalid_link_edge:tool'");
    ASSERT(fixture.error().position().file() != nullptr);
    return true;
}

TEST(GraphValidationRejectsUnsupportedTargetKinds) {
    GraphFixture fixture("//unsupported_target");
    ASSERT(!fixture.succeeded());
    ASSERT_EQ(fixture.error().message(), "Unsupported target kind");
    ASSERT(fixture.error().position().file() != nullptr);
    return true;
}
