#include <algorithm>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <string_view>

#include "basic/test.h"
#include "gnarl/builder.h"
#include "gnarl/effective_configs.h"
#include "gnarl/error.h"
#include "gnarl/workspace.h"

namespace {

std::filesystem::path fixture_path() {
    return (std::filesystem::absolute(__FILE__).parent_path()
            / "fixtures" / "effective_configs")
        .lexically_normal();
}

class EffectiveConfigFixture final {
public:
    explicit EffectiveConfigFixture(std::string_view root) {
        m_workspace = gnarl::Workspace::create({
            .source_dir = fixture_path().string(),
        });
        m_context = std::make_unique<gnarl::Workspace::Context>(m_workspace);
        m_builder = gnarl::Builder::initialize(&m_error);
        if (m_builder)
            m_builder->resolve_node_tree(root, &m_error);
    }

    ~EffectiveConfigFixture() {
        m_context.reset();
        gnarl::Workspace::destroy(m_workspace);
    }

    bool succeeded() const {
        return m_builder.has_value() && !m_error.has_error();
    }

    const gnarl::Error& error() const { return m_error; }
    const gnarl::Builder& builder() const { return *m_builder; }
    const gnarl::Workspace& workspace() const { return *m_workspace; }

private:
    gnarl::Workspace* m_workspace = nullptr;
    std::unique_ptr<gnarl::Workspace::Context> m_context;
    gnarl::Error m_error;
    std::optional<gnarl::Builder> m_builder;
};

const gnarl::EffectiveTargetSettings* find_settings(
    const gnarl::Builder& builder,
    std::string_view canonical_label) {
    const gnarl::EffectiveConfigPlan* plan = builder.effective_configs();
    if (!plan)
        return nullptr;
    for (const gnarl::EffectiveTargetSettings& settings : plan->targets()) {
        if (settings.target->identity().canonical_label == canonical_label)
            return &settings;
    }
    return nullptr;
}

}

TEST(EffectiveConfigsExpandDepthFirstAndPreserveDuplicates) {
    EffectiveConfigFixture fixture("//consumer");
    ASSERT(fixture.succeeded());
    const gnarl::EffectiveTargetSettings* settings =
        find_settings(fixture.builder(), "//consumer:app");
    ASSERT(settings != nullptr);
    ASSERT_EQ(settings->cflags.size(), 10u);
    ASSERT_EQ(settings->cflags[0], "base");
    ASSERT_EQ(settings->cflags[1], "repeat");
    ASSERT_EQ(settings->cflags[2], "inner");
    ASSERT_EQ(settings->cflags[3], "repeat");
    ASSERT_EQ(settings->cflags[4], "shared");
    ASSERT_EQ(settings->cflags[5], "outer");
    ASSERT_EQ(settings->cflags[6], "middle-public");
    ASSERT_EQ(settings->cflags[7], "leaf-public");
    ASSERT_EQ(settings->cflags[8], "local");
    ASSERT_EQ(settings->cflags[9], "local");
    ASSERT_EQ(settings->config_labels.size(), 6u);
    ASSERT_EQ(settings->config_labels[0], "//config_defs:base");
    ASSERT_EQ(settings->config_labels[1], "//config_defs:inner");
    ASSERT_EQ(settings->config_labels[2], "//config_defs:shared");
    ASSERT_EQ(settings->config_labels[3], "//config_defs:outer");
    ASSERT_EQ(settings->config_labels[4], "//config_defs:middle_public");
    ASSERT_EQ(settings->config_labels[5], "//config_defs:leaf_public");
    return true;
}

TEST(EffectiveConfigsPropagateDependenciesButExcludeDataDependencies) {
    EffectiveConfigFixture fixture("//consumer");
    ASSERT(fixture.succeeded());
    const gnarl::EffectiveTargetSettings* settings =
        find_settings(fixture.builder(), "//consumer:app");
    ASSERT(settings != nullptr);
    ASSERT_EQ(settings->config_labels.size(), 6u);
    ASSERT_EQ(settings->cflags.size(), 10u);
    ASSERT_EQ(settings->cflags[6], "middle-public");
    ASSERT_EQ(settings->cflags[7], "leaf-public");
    ASSERT(std::find(settings->cflags.begin(), settings->cflags.end(), "private-config")
           == settings->cflags.end());
    ASSERT(std::find(settings->cflags.begin(), settings->cflags.end(), "middle-local")
           == settings->cflags.end());
    ASSERT(std::find(settings->cflags.begin(), settings->cflags.end(), "leaf-local")
           == settings->cflags.end());
    ASSERT(std::find(settings->cflags.begin(), settings->cflags.end(), "data-public")
           == settings->cflags.end());
    ASSERT(std::find(settings->cflags.begin(), settings->cflags.end(), "data-local")
           == settings->cflags.end());
    return true;
}

TEST(EffectiveConfigsResolveDeclaredPathsAndSelectLanguageFlags) {
    EffectiveConfigFixture fixture("//consumer");
    ASSERT(fixture.succeeded());
    const gnarl::EffectiveTargetSettings* settings =
        find_settings(fixture.builder(), "//consumer:app");
    ASSERT(settings != nullptr);

    const std::filesystem::path source_root(fixture.workspace().source_dir().string());
    ASSERT_EQ(settings->include_dirs.size(), 3u);
    ASSERT_EQ(
        settings->include_dirs[0],
        std::filesystem::weakly_canonical(source_root / "config_defs/include").string());
    ASSERT_EQ(
        settings->include_dirs[1],
        std::filesystem::weakly_canonical(source_root / "global_include").string());
    ASSERT_EQ(
        settings->include_dirs[2],
        std::filesystem::weakly_canonical(source_root / "consumer/local_include").string());
    ASSERT_EQ(settings->lib_dirs.size(), 2u);
    ASSERT_EQ(
        settings->lib_dirs[0],
        std::filesystem::weakly_canonical(source_root / "config_defs/lib").string());
    ASSERT_EQ(
        settings->lib_dirs[1],
        std::filesystem::weakly_canonical(source_root / "consumer/local_lib").string());

    gnarl::CompileSettings c_settings =
        settings->compile_settings(gnarl::SourceLanguage::C);
    gnarl::CompileSettings cxx_settings =
        settings->compile_settings(gnarl::SourceLanguage::Cxx);
    ASSERT_EQ(c_settings.cflags[c_settings.cflags.size() - 2], "base-c");
    ASSERT_EQ(c_settings.cflags.back(), "local-c");
    ASSERT_EQ(cxx_settings.cflags[cxx_settings.cflags.size() - 2], "base-cxx");
    ASSERT_EQ(cxx_settings.cflags.back(), "local-cxx");
    return true;
}

TEST(EffectiveConfigRejectsInapplicableFieldsWithSourceDiagnostic) {
    EffectiveConfigFixture fixture("//invalid_config");
    ASSERT(!fixture.succeeded());
    ASSERT_EQ(fixture.error().message(), "Unsupported variable 'sources'");
    ASSERT(fixture.error().position().file() != nullptr);
    ASSERT_EQ(fixture.error().position().lineno(), 2u);
    ASSERT(fixture.builder().effective_configs() == nullptr);
    return true;
}
