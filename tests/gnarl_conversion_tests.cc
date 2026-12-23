#include <filesystem>
#include <optional>
#include <string>
#include <tuple>
#include <vector>

#include "basic/test.h"
#include "gnarl/builder.h"
#include "gnarl/build_nodes.h"
#include "gnarl/build_root.h"
#include "gnarl/conversions.h"
#include "gnarl/error.h"
#include "gnarl/label.h"
#include "gnarl/scope.h"
#include "gnarl/source_file.h"
#include "gnarl/workspace.h"

namespace gnarl {
namespace {

Value make_string(const SourceFile& file, std::string value, uint32_t line) {
    Value result(nullptr, std::move(value));
    result.set_origin(Span(
        Position(&file, line, 1),
        Position(&file, line, 2)));
    return result;
}

Value make_list(std::vector<Value> values, const SourceFile& file) {
    Value result(nullptr, std::move(values));
    result.set_origin(Span(
        Position(&file, 1, 1),
        Position(&file, 1, 2)));
    return result;
}

}
}

static_assert(gnarl::conversion::ValueParseable<bool>);
static_assert(gnarl::conversion::ValueParseable<std::string>);
static_assert(gnarl::conversion::ValueParseable<std::vector<std::string>>);
static_assert(gnarl::conversion::ScopeParseable<gnarl::CommonDeps>);
static_assert(!gnarl::conversion::ValueParseable<gnarl::CommonDeps>);
static_assert(!gnarl::conversion::ValueParseable<std::vector<gnarl::CommonDeps>>);
static_assert(!gnarl::conversion::ScopeParseable<bool>);

TEST(ConversionParserDispatch) {
    gnarl::Workspace* workspace = gnarl::Workspace::create({
        .source_dir = std::filesystem::current_path().string(),
    });
    {
        gnarl::Workspace::Context context(workspace);
        gnarl::SourceFile file(
            gnarl::SourceFile::BuildRoot,
            gnarl::Path("//dispatch/BUILD.gn"),
            "true\nnot a bool\n");
        gnarl::BuildRoot root(gnarl::Path("//dispatch"), {});
        gnarl::Scope scope(workspace->globals(), file, &root);
        gnarl::Error error;

        gnarl::Value boolean(nullptr, true);
        bool parsed_boolean = false;
        ASSERT(gnarl::parse_optional(&parsed_boolean, &boolean, gnarl::Span(), &error, &scope));
        ASSERT(parsed_boolean);

        std::vector<gnarl::Value> dep_values;
        dep_values.push_back(gnarl::make_string(file, ":dep", 1));
        scope.set_value("deps", gnarl::make_list(std::move(dep_values), file));
        bool default_boolean = true;
        ASSERT(gnarl::parse_optional(&default_boolean, nullptr, gnarl::Span(), &error, &scope));
        ASSERT(default_boolean);

        gnarl::CommonDeps deps;
        ASSERT(gnarl::parse_from_scope(&deps, &scope, gnarl::Span(), &error));
        ASSERT_EQ(deps.deps.size(), 1u);
        ASSERT_EQ(deps.deps[0].label().target_root().string(), "//dispatch");

        gnarl::Value wrong_type = gnarl::make_string(file, "not bool", 2);
        ASSERT(!gnarl::parse_optional(&parsed_boolean, &wrong_type, gnarl::Span(), &error, &scope));
        ASSERT(error.has_error());
        ASSERT_EQ(error.position().lineno(), 2u);
    }
    gnarl::Workspace::destroy(workspace);
    return true;
}

TEST(LabelDeclarationContextAndIdentity) {
    gnarl::Workspace* workspace = gnarl::Workspace::create({
        .source_dir = std::filesystem::current_path().string(),
    });
    {
        gnarl::Workspace::Context context(workspace);
        gnarl::SourceFile first_file(
            gnarl::SourceFile::BuildRoot,
            gnarl::Path("//first/BUILD.gn"),
            ":local\nsub/../nested:target\n//shared:target\n");
        gnarl::SourceFile second_file(
            gnarl::SourceFile::BuildRoot,
            gnarl::Path("//second/BUILD.gn"),
            ":local\n");
        gnarl::BuildRoot first_root(gnarl::Path("//first"), {});
        gnarl::BuildRoot second_root(gnarl::Path("//second"), {});
        gnarl::Scope first_scope(workspace->globals(), first_file, &first_root);
        gnarl::Scope second_scope(workspace->globals(), second_file, &second_root);
        gnarl::Error error;

        gnarl::LabelPointer<gnarl::TargetNode> local;
        gnarl::Value local_value = gnarl::make_string(first_file, ":local", 1);
        ASSERT(gnarl::parse_optional(
            &local, &local_value, gnarl::Span(), &error, &first_scope));
        ASSERT(local.label().is_local());
        ASSERT_EQ(local.label().target_root().string(), "//first");

        gnarl::LabelPointer<gnarl::TargetNode> relative;
        gnarl::Value relative_value = gnarl::make_string(first_file, "sub/../nested:target", 2);
        ASSERT(gnarl::parse_optional(
            &relative, &relative_value, gnarl::Span(), &error, &first_scope));
        ASSERT(!relative.label().is_local());
        ASSERT_EQ(relative.label().target_root().string(), "//first/nested");

        gnarl::LabelPointer<gnarl::TargetNode> absolute;
        gnarl::Value absolute_value = gnarl::make_string(first_file, "//shared:target", 3);
        ASSERT(gnarl::parse_optional(
            &absolute, &absolute_value, gnarl::Span(), &error, &first_scope));
        ASSERT_EQ(absolute.label().target_root().string(), "//shared");

        gnarl::LabelPointer<gnarl::TargetNode> other_local;
        gnarl::Value other_value = gnarl::make_string(second_file, ":local", 1);
        ASSERT(gnarl::parse_optional(
            &other_local, &other_value, gnarl::Span(), &error, &second_scope));
        ASSERT(!local.label().same_identity(other_local.label()));

        std::vector<gnarl::Value> nested_values;
        nested_values.push_back(gnarl::make_string(first_file, "sibling:target", 2));
        gnarl::Value nested_list = gnarl::make_list(std::move(nested_values), first_file);
        std::vector<gnarl::LabelPointer<gnarl::TargetNode>> nested_labels;
        ASSERT(gnarl::parse_optional(
            &nested_labels, &nested_list, gnarl::Span(), &error, &first_scope));
        ASSERT_EQ(nested_labels.size(), 1u);
        ASSERT_EQ(nested_labels[0].label().target_root().string(), "//first/sibling");
    }
    gnarl::Workspace::destroy(workspace);
    return true;
}

TEST(DeclarationNodesExposeCanonicalLabelIdentity) {
    gnarl::Workspace* workspace = gnarl::Workspace::create({
        .source_dir = std::filesystem::current_path().string(),
    });
    {
        gnarl::Workspace::Context context(workspace);
        gnarl::SourceFile file(
            gnarl::SourceFile::BuildRoot,
            gnarl::Path("//normalized/BUILD.gn"),
            "group(\"shared\") {}\n"
            "config(\"flags\") {}\n");
        gnarl::BuildRoot root(gnarl::Path("//declarations/../normalized"), {});
        gnarl::Scope scope(workspace->globals(), file, &root);
        gnarl::Span target_span(
            gnarl::Position(&file, 1, 1),
            gnarl::Position(&file, 1, 21));
        gnarl::Span config_span(
            gnarl::Position(&file, 2, 1),
            gnarl::Position(&file, 2, 20));
        gnarl::Error error;

        std::unique_ptr<gnarl::TargetNode> target = gnarl::parse_target_node(
            gnarl::TargetNode::Group, "shared", &scope, target_span, &error);
        ASSERT(target != nullptr);
        ASSERT(!error.has_error());
        ASSERT_EQ(target->label().canonical(), "//normalized:shared");
        ASSERT_EQ(target->label().target_root().string(), "//normalized");
        ASSERT_EQ(target->label().name(), "shared");
        ASSERT(target->label().spelling().empty());
        ASSERT(!target->label().is_local());
        ASSERT(target->label().same_identity(target->label()));
        ASSERT_EQ(target->span().start().file(), &file);
        ASSERT_EQ(target->span().start().lineno(), 1u);

        std::unique_ptr<gnarl::ConfigNode> config = gnarl::parse_config_node(
            "flags", &scope, config_span, &error);
        ASSERT(config != nullptr);
        ASSERT(!error.has_error());
        ASSERT_EQ(config->label().canonical(), "//normalized:flags");
        ASSERT(config->label().same_identity(config->label()));
        ASSERT_EQ(config->span().start().lineno(), 2u);

        const gnarl::Label aliased =
            gnarl::Label::declaration(gnarl::Path("//a/../shared"), "node");
        const gnarl::Label canonical =
            gnarl::Label::declaration(gnarl::Path("//shared"), "node");
        ASSERT(aliased.same_identity(canonical));
        ASSERT_EQ(aliased.canonical(), canonical.canonical());
    }
    gnarl::Workspace::destroy(workspace);
    return true;
}

TEST(MergedValuesUseActiveBuildRootForLabels) {
    gnarl::Workspace* workspace = gnarl::Workspace::create({
        .source_dir = std::filesystem::current_path().string(),
    });
    {
        gnarl::Workspace::Context context(workspace);
        gnarl::SourceFile owner_file(
            gnarl::SourceFile::BuildRoot,
            gnarl::Path("//owner/BUILD.gn"),
            ":owned\n");
        gnarl::SourceFile receiving_file(
            gnarl::SourceFile::BuildRoot,
            gnarl::Path("//receiving/BUILD.gn"),
            ":owned\n");
        gnarl::SourceFile import_file(
            gnarl::SourceFile::Import,
            gnarl::Path("//import/build_defs.gn"),
            ":imported\n");
        gnarl::BuildRoot owner_root(gnarl::Path("//owner"), {});
        gnarl::BuildRoot receiving_root(gnarl::Path("//receiving"), {});
        gnarl::Scope owner_scope(workspace->globals(), owner_file, &owner_root);
        gnarl::Scope receiving_scope(workspace->globals(), receiving_file, &receiving_root);
        gnarl::Scope import_scope(workspace->globals(), import_file, nullptr);
        std::vector<gnarl::Value> values;
        values.push_back(gnarl::make_string(owner_file, ":owned", 1));
        owner_scope.set_value("deps", gnarl::make_list(std::move(values), owner_file));
        std::vector<gnarl::Value> imported_values;
        imported_values.push_back(gnarl::make_string(import_file, ":imported", 1));
        import_scope.set_value(
            "data_deps", gnarl::make_list(std::move(imported_values), import_file));

        gnarl::Error error;
        owner_scope.merge_into(
            receiving_scope,
            {.mark_as_used = false, .skip_private_variables = false},
            gnarl::Span(),
            &error);
        ASSERT(!error.has_error());
        import_scope.merge_into(
            receiving_scope,
            {.mark_as_used = false, .skip_private_variables = false},
            gnarl::Span(),
            &error);
        ASSERT(!error.has_error());

        gnarl::CommonDeps deps;
        ASSERT(gnarl::parse_from_scope(&deps, &receiving_scope, gnarl::Span(), &error));
        ASSERT_EQ(deps.deps.size(), 1u);
        ASSERT_EQ(deps.deps[0].label().target_root().string(), "//receiving");
        ASSERT_EQ(deps.data_deps.size(), 1u);
        ASSERT_EQ(deps.data_deps[0].label().target_root().string(), "//receiving");
    }
    gnarl::Workspace::destroy(workspace);
    return true;
}

TEST(DetachedNodeScopesRetainContextAndOnlyParseLocalFields) {
    gnarl::Workspace* workspace = gnarl::Workspace::create({
        .source_dir = std::filesystem::current_path().string(),
    });
    {
        gnarl::Workspace::Context context(workspace);
        gnarl::SourceFile file(
            gnarl::SourceFile::BuildRoot,
            gnarl::Path("//scope-context/BUILD.gn"),
            "group(\"dep\") {}\n"
            "static_library(\"target\") {\n"
            "  assert(sources == \"parent sources\")\n"
            "  assert(cflags == 7)\n"
            "  deps = [\":dep\"]\n"
            "}\n"
            "config(\"cfg\") {\n"
            "  assert(cflags == 7)\n"
            "}\n");
        gnarl::BuildRoot root(gnarl::Path("//scope-context"), {});
        gnarl::Scope scope(workspace->globals(), file, &root);
        scope.set_value("sources", gnarl::Value(nullptr, std::string("parent sources")));
        scope.set_value("cflags", gnarl::Value(nullptr, int64_t{7}));

        gnarl::Scope detached(&scope);
        detached.detatch_from_parent();
        ASSERT_EQ(&detached.file(), &file);
        ASSERT_EQ(detached.get_build_root(), &root);

        gnarl::Error error;
        std::unique_ptr<gnarl::BaseNode> body = file.parse(&error);
        ASSERT(!error.has_error());
        body->evaluate(&scope, &error);
        ASSERT(!error.has_error());

        gnarl::DependencyNode* target_node = root.get_node("target");
        ASSERT(target_node != nullptr);
        auto* target = target_node->as_target_node();
        ASSERT(target != nullptr);
        ASSERT(target->general().sources.empty());
        ASSERT(target->flags().cflags.empty());
        ASSERT_EQ(target->deps().deps.size(), 1u);
        ASSERT_EQ(target->deps().deps[0].label().target_root().string(), "//scope-context");

        gnarl::DependencyNode* config_node = root.get_node("cfg");
        ASSERT(config_node != nullptr);
        auto* config = config_node->as_config_node();
        ASSERT(config != nullptr);
        ASSERT(config->flags().cflags.empty());
    }
    gnarl::Workspace::destroy(workspace);
    return true;
}

TEST(TemplateInvocationUsesBuildRootAndImportsCannotDeclareNodes) {
    gnarl::Workspace* workspace = gnarl::Workspace::create({
        .source_dir = std::filesystem::current_path().string(),
    });
    {
        gnarl::Workspace::Context context(workspace);
        gnarl::SourceFile import_file(
            gnarl::SourceFile::Import,
            gnarl::Path("//defs/build_defs.gn"),
            "template(\"wrapped_target\") {\n"
            "  static_library(target_name) {\n"
            "    deps = [\":dependency\"]\n"
            "  }\n"
            "}\n");
        gnarl::SourceFile build_file(
            gnarl::SourceFile::BuildRoot,
            gnarl::Path("//invoking/BUILD.gn"),
            "wrapped_target(\"target\") {}\n");
        gnarl::Scope import_scope(workspace->globals(), import_file, nullptr);
        gnarl::Error error;

        std::unique_ptr<gnarl::BaseNode> import_body = import_file.parse(&error);
        ASSERT(!error.has_error());
        import_body->evaluate(&import_scope, &error);
        ASSERT(!error.has_error());

        gnarl::BuildRoot root(gnarl::Path("//invoking"), {});
        gnarl::Scope build_scope(workspace->globals(), build_file, &root);
        import_scope.merge_into(
            build_scope,
            {.mark_as_used = false, .skip_private_variables = false},
            gnarl::Span(),
            &error);
        ASSERT(!error.has_error());

        std::unique_ptr<gnarl::BaseNode> build_body = build_file.parse(&error);
        ASSERT(!error.has_error());
        build_body->evaluate(&build_scope, &error);
        ASSERT(!error.has_error());

        gnarl::DependencyNode* target_node = root.get_node("target");
        ASSERT(target_node != nullptr);
        auto* target = target_node->as_target_node();
        ASSERT(target != nullptr);
        ASSERT_EQ(target->deps().deps.size(), 1u);
        ASSERT_EQ(target->deps().deps[0].label().target_root().string(), "//invoking");

        gnarl::SourceFile invalid_import_file(
            gnarl::SourceFile::Import,
            gnarl::Path("//defs/invalid.gn"),
            "group(\"invalid\") {}\n");
        gnarl::Scope invalid_import_scope(
            workspace->globals(), invalid_import_file, nullptr);
        std::unique_ptr<gnarl::BaseNode> invalid_import_body =
            invalid_import_file.parse(&error);
        ASSERT(!error.has_error());
        invalid_import_body->evaluate(&invalid_import_scope, &error);
        ASSERT(error.has_error());
        ASSERT_EQ(error.message(), "Not valid from an import");
    }
    gnarl::Workspace::destroy(workspace);
    return true;
}

TEST(TemplatesOverrideBuiltinTargetsAndCanCallTheBuiltins) {
    gnarl::Workspace* workspace = gnarl::Workspace::create({
        .source_dir = std::filesystem::current_path().string(),
    });
    {
        gnarl::Workspace::Context context(workspace);
        gnarl::SourceFile file(
            gnarl::SourceFile::BuildRoot,
            gnarl::Path("//template-overrides/BUILD.gn"),
            "template(\"executable\") {\n"
            "  executable(target_name) {\n"
            "    sources = invoker.sources + [\"wrapper.cc\"]\n"
            "  }\n"
            "}\n"
            "template(\"shared_library\") {\n"
            "  shared_library(target_name) {\n"
            "    sources = invoker.sources + [\"wrapper.cc\"]\n"
            "  }\n"
            "}\n"
            "executable(\"app\") { sources = [\"app.cc\"] }\n"
            "shared_library(\"lib\") { sources = [\"lib.cc\"] }\n"
            "target(\"executable\", \"via_target\") { sources = [\"target.cc\"] }\n"
            "source_set(\"plain\") { sources = [\"plain.cc\"] }\n");
        gnarl::BuildRoot root(gnarl::Path("//template-overrides"), {});
        gnarl::Scope scope(workspace->globals(), file, &root);
        gnarl::Error error;

        std::unique_ptr<gnarl::BaseNode> body = file.parse(&error);
        ASSERT(!error.has_error());
        body->evaluate(&scope, &error);
        ASSERT(!error.has_error());

        for (const auto& [name, type, source] : {
                 std::tuple{"app", gnarl::TargetNode::Type::Executable, "app.cc"},
                 std::tuple{"lib", gnarl::TargetNode::Type::SharedLibrary, "lib.cc"},
                 std::tuple{"via_target", gnarl::TargetNode::Type::Executable, "target.cc"},
             }) {
            gnarl::DependencyNode* node = root.get_node(name);
            ASSERT(node != nullptr);
            gnarl::TargetNode* target = node->as_target_node();
            ASSERT(target != nullptr);
            ASSERT_EQ(target->type(), type);
            ASSERT_EQ(target->general().sources.size(), 2u);
            ASSERT_EQ(target->general().sources[0], source);
            ASSERT_EQ(target->general().sources[1], "wrapper.cc");
        }

        gnarl::DependencyNode* plain_node = root.get_node("plain");
        ASSERT(plain_node != nullptr);
        gnarl::TargetNode* plain_target = plain_node->as_target_node();
        ASSERT(plain_target != nullptr);
        ASSERT_EQ(plain_target->type(), gnarl::TargetNode::Type::SourceSet);
        ASSERT_EQ(plain_target->general().sources.size(), 1u);
        ASSERT_EQ(plain_target->general().sources[0], "plain.cc");
    }
    gnarl::Workspace::destroy(workspace);
    return true;
}

TEST(TemplateCallWithoutBlockReportsDiagnostic) {
    gnarl::Workspace* workspace = gnarl::Workspace::create({
        .source_dir = std::filesystem::current_path().string(),
    });
    {
        gnarl::Workspace::Context context(workspace);
        gnarl::SourceFile file(
            gnarl::SourceFile::BuildRoot,
            gnarl::Path("//template-no-block/BUILD.gn"),
            "template(\"executable\") {\n"
            "  executable(target_name) {}\n"
            "}\n"
            "executable(\"app\")\n");
        gnarl::BuildRoot root(gnarl::Path("//template-no-block"), {});
        gnarl::Scope scope(workspace->globals(), file, &root);
        gnarl::Error error;

        std::unique_ptr<gnarl::BaseNode> body = file.parse(&error);
        ASSERT(!error.has_error());
        body->evaluate(&scope, &error);
        ASSERT(error.has_error());
        ASSERT_EQ(error.message(), "This template call requires a block");
    }
    gnarl::Workspace::destroy(workspace);
    return true;
}

TEST(UniqueLabelListOrderAndDuplicateDiagnostics) {
    gnarl::Workspace* workspace = gnarl::Workspace::create({
        .source_dir = std::filesystem::current_path().string(),
    });
    {
        gnarl::Workspace::Context context(workspace);
        gnarl::SourceFile file(
            gnarl::SourceFile::BuildRoot,
            gnarl::Path("//lists/BUILD.gn"),
            "first\nsecond\n");
        gnarl::BuildRoot root(gnarl::Path("//lists"), {});
        gnarl::Scope scope(workspace->globals(), file, &root);

        std::vector<gnarl::Value> ordered_values;
        ordered_values.push_back(gnarl::make_string(file, ":second", 1));
        ordered_values.push_back(gnarl::make_string(file, ":first", 2));
        gnarl::Value ordered = gnarl::make_list(std::move(ordered_values), file);
        gnarl::UniqueLabelList<gnarl::ConfigNode> parsed;
        gnarl::Error error;
        ASSERT(gnarl::parse_optional(&parsed, &ordered, gnarl::Span(), &error, &scope));
        ASSERT_EQ(parsed.size(), 2u);
        ASSERT_EQ(parsed[0].label().name(), "second");
        ASSERT_EQ(parsed[1].label().name(), "first");

        std::vector<gnarl::Value> duplicate_values;
        duplicate_values.push_back(gnarl::make_string(file, "//a/../common:cfg", 1));
        duplicate_values.push_back(gnarl::make_string(file, "//common/../common:cfg", 2));
        gnarl::Value duplicate = gnarl::make_list(std::move(duplicate_values), file);
        gnarl::UniqueLabelList<gnarl::ConfigNode> rejected;
        ASSERT(!gnarl::parse_optional(&rejected, &duplicate, gnarl::Span(), &error, &scope));
        ASSERT(error.has_error());
        ASSERT_EQ(error.position().file(), &file);
        ASSERT_EQ(error.position().lineno(), 2u);
        ASSERT_EQ(error.message(), "Duplicate label '//common/../common:cfg'");
        ASSERT_EQ(error.help(), "Labels in this list must have unique canonical identities");
        ASSERT(rejected.empty());

        error = gnarl::Error();
        std::vector<gnarl::Value> local_duplicate_values;
        local_duplicate_values.push_back(gnarl::make_string(file, ":same", 1));
        local_duplicate_values.push_back(gnarl::make_string(file, "//lists:same", 2));
        gnarl::Value local_duplicate = gnarl::make_list(
            std::move(local_duplicate_values), file);
        ASSERT(!gnarl::parse_optional(
            &rejected, &local_duplicate, gnarl::Span(), &error, &scope));
        ASSERT(error.has_error());
        ASSERT_EQ(error.position().lineno(), 2u);
    }
    gnarl::Workspace::destroy(workspace);
    return true;
}

TEST(ReferenceLabelMetadataSurvivesIdentityResolution) {
    gnarl::Workspace* workspace = gnarl::Workspace::create({
        .source_dir = std::filesystem::current_path().string(),
    });
    {
        gnarl::Workspace::Context context(workspace);
        gnarl::SourceFile file(
            gnarl::SourceFile::BuildRoot,
            gnarl::Path("//consumer/BUILD.gn"),
            "//alias/../root:target\n");
        const gnarl::Span reference_span(
            gnarl::Position(&file, 1, 1),
            gnarl::Position(&file, 1, 23));
        gnarl::Error error;
        std::optional<gnarl::Label> alias = gnarl::Label::parse(
            "//alias/../root:target", reference_span, "//consumer", &error);
        ASSERT(alias.has_value());
        ASSERT(!error.has_error());

        std::optional<gnarl::Label> canonical = gnarl::Label::parse(
            "//root:target", gnarl::Span(), "//consumer", &error);
        ASSERT(canonical.has_value());
        ASSERT(alias->same_identity(*canonical));
        ASSERT_EQ(alias->canonical(), canonical->canonical());
        ASSERT_EQ(alias->spelling(), "//alias/../root:target");
        ASSERT_EQ(canonical->spelling(), "//root:target");
        ASSERT_EQ(alias->span().start().file(), &file);
        ASSERT_EQ(alias->span().start().lineno(), 1u);

        gnarl::TargetNode declaration(
            gnarl::TargetNode::Group,
            gnarl::Label::declaration(gnarl::Path("//root"), "target"),
            gnarl::Span());
        gnarl::LabelPointer<gnarl::TargetNode> pointer(std::move(*alias));
        pointer.initialize(&declaration);
        ASSERT(pointer.label().same_identity(declaration.label()));
        ASSERT_EQ(pointer.label().spelling(), "//alias/../root:target");
        ASSERT_EQ(pointer.label().span().start().file(), &file);
        ASSERT_EQ(pointer.label().span().start().lineno(), 1u);
    }
    gnarl::Workspace::destroy(workspace);
    return true;
}

TEST(LocalLabelsResolveBeforeNonlocalBuildRoots) {
    const std::filesystem::path fixture_dir =
        std::filesystem::absolute(__FILE__).parent_path() / "fixtures/lazy_resolution";
    gnarl::Workspace* workspace = gnarl::Workspace::create({
        .source_dir = fixture_dir.string(),
    });
    {
        gnarl::Workspace::Context context(workspace);
        gnarl::Error error;
        std::optional<gnarl::Builder> builder = gnarl::Builder::initialize(&error);
        ASSERT(builder.has_value());
        ASSERT(!error.has_error());

        builder->resolve_node_tree("//local_before_remote", &error);
        ASSERT(error.has_error());
        ASSERT_EQ(error.message(), "Assertion failed");

        const auto& roots = workspace->build_roots();
        auto initial_root = roots.find(gnarl::Path("//local_before_remote"));
        ASSERT(initial_root != roots.end());
        auto* consumer = initial_root->second->get_node("consumer")->as_target_node();
        ASSERT(consumer != nullptr);
        ASSERT_EQ(consumer->deps().deps.size(), 1u);
        ASSERT(consumer->deps().deps[0].initialized());
    }
    gnarl::Workspace::destroy(workspace);
    return true;
}

TEST(MissingLocalLabelDoesNotLoadNonlocalBuildRoot) {
    const std::filesystem::path fixture_dir =
        std::filesystem::absolute(__FILE__).parent_path() / "fixtures/lazy_resolution";
    gnarl::Workspace* workspace = gnarl::Workspace::create({
        .source_dir = fixture_dir.string(),
    });
    {
        gnarl::Workspace::Context context(workspace);
        gnarl::Error error;
        std::optional<gnarl::Builder> builder = gnarl::Builder::initialize(&error);
        ASSERT(builder.has_value());
        ASSERT(!error.has_error());

        builder->resolve_node_tree("//missing_local_before_remote", &error);
        ASSERT(error.has_error());
        ASSERT_EQ(error.message(), "Missing node 'missing'");

        const auto& roots = workspace->build_roots();
        ASSERT(roots.find(gnarl::Path("//remote_broken")) == roots.end());
    }
    gnarl::Workspace::destroy(workspace);
    return true;
}
