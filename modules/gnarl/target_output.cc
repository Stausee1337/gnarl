#include <filesystem>
#include <map>
#include <set>
#include <string>
#include <system_error>

#include "gnarl/builder.h"
#include "gnarl/target_output.h"
#include "gnarl/workspace.h"

namespace gnarl {
namespace {

namespace fs = std::filesystem;

struct CanonicalSource final {
    fs::path path;
    Span span;
};

bool is_within(const fs::path& parent, const fs::path& path) {
    auto parent_part = parent.begin();
    auto path_part = path.begin();
    for (; parent_part != parent.end(); ++parent_part, ++path_part) {
        if (path_part == path.end() || *parent_part != *path_part)
            return false;
    }
    return true;
}

bool build_root_relative_path(
    const Path& root,
    fs::path* relative,
    std::string* error_message) {
    PathParser parser = root.components();
    PathParser::Component component;
    if (!parser.advance(component) || component.kind != PathParser::Component::SourceDir) {
        *error_message = "Build root is not source-root-relative";
        return false;
    }

    fs::path result;
    while (parser.advance(component)) {
        if (component.kind != PathParser::Component::Normal) {
            *error_message = "Build root is not normalized";
            return false;
        }
        if (component.data.find(':') != std::string_view::npos) {
            *error_message = "Build root has an invalid path component";
            return false;
        }
        result /= std::string(component.data);
    }

    std::string canonical = "//";
    if (!result.empty())
        canonical += result.generic_string();
    if (canonical != root.string()) {
        *error_message = "Build root is not normalized";
        return false;
    }

    *relative = std::move(result);
    return true;
}

bool validate_source(
    const DeclaredPath& declared,
    const PathAccess& path_access,
    CanonicalSource* canonical,
    fs::path* relative,
    Error* error) {
    std::optional<ResolvedPath> resolved_path =
        path_access.resolve(declared.path, "//", declared.span, error);
    if (!resolved_path) {
        if (error->has_error() && error->message().find("escapes") != std::string::npos) {
            *error = Error(declared.span, "Source path escapes the canonical source root");
        }
        return false;
    }

    const fs::path source_root = path_access.source_root();
    const fs::path unresolved = resolved_path->host;
    std::error_code ec;
    fs::path resolved = fs::canonical(unresolved, ec);
    if (ec) {
        *error = Error(
            declared.span,
            "Source path does not exist: '" + std::string(declared.path.string()) + "'");
        return false;
    }

    if (!is_within(source_root, resolved)) {
        *error = Error(declared.span, "Source path escapes the canonical source root");
        return false;
    }

    if (!fs::is_regular_file(resolved, ec) || ec) {
        *error = Error(declared.span, "Source path is not a regular file");
        return false;
    }

    fs::path source_relative;
    if (declared.path.is_source_absolute()) {
        source_relative = fs::path(std::string(declared.path.string().substr(2)));
    } else if (unresolved.is_absolute()) {
        source_relative = unresolved.lexically_relative(source_root);
    } else {
        *error = Error(declared.span, "Source path is not source-root-relative");
        return false;
    }

    if (source_relative.empty() || source_relative.is_absolute()
        || source_relative.lexically_normal() != source_relative
        || source_relative.begin() == source_relative.end()
        || *source_relative.begin() == "..") {
        *error = Error(declared.span, "Source path is not normalized within the source root");
        return false;
    }

    canonical->path = std::move(resolved);
    canonical->span = declared.span;
    *relative = std::move(source_relative);
    return true;
}

bool is_header(std::string_view extension) {
    return extension == ".h" || extension == ".hh" || extension == ".hpp"
        || extension == ".hxx";
}

bool is_compilable_source(std::string_view extension) {
    return extension == ".c" || extension == ".cc" || extension == ".cpp";
}

bool valid_target_name(const std::string& name) {
    return !name.empty() && name.find('/') == std::string::npos
        && name.find('.') == std::string::npos && name.find(':') == std::string::npos
        && name.find('\0') == std::string::npos && name != "." && name != "..";
}

bool supported_target_kind(TargetNode::Type type) {
    return type == TargetNode::SourceSet || type == TargetNode::StaticLibrary
        || type == TargetNode::Executable;
}

std::string generated_path(const fs::path& root, const fs::path& relative) {
    return (root / relative).lexically_normal().string();
}

bool add_generated_file(
    const std::string& path_string,
    std::map<std::string, bool>* entries,
    const Span& span,
    Error* error) {
    fs::path path(path_string);
    path = path.lexically_normal();
    for (fs::path parent = path.parent_path(); !parent.empty(); parent = parent.parent_path()) {
        std::string key = parent.string();
        auto found = entries->find(key);
        if (found != entries->end() && !found->second) {
            *error = Error(span, "Generated file/directory path conflict at '" + key + "'");
            return false;
        }
        entries->insert_or_assign(std::move(key), true);
        if (parent == parent.root_path())
            break;
    }

    std::string key = path.string();
    auto found = entries->find(key);
    if (found != entries->end()) {
        *error = Error(span, found->second
            ? "Generated file/directory path conflict at '" + key + "'"
            : "Duplicate generated output '" + key + "'");
        return false;
    }
    entries->emplace(std::move(key), false);
    return true;
}

}

std::optional<TargetOutputPlan> map_target_outputs(const Builder& builder, Error* error) {
    const Workspace& workspace = builder.workspace();
    const BuildConfig& config = workspace.build_config();
    const fs::path root_build_dir = config.root_build_dir.lexically_normal();
    const fs::path root_out_dir = config.root_out_dir.lexically_normal();
    const fs::path root_gen_dir = config.root_gen_dir.lexically_normal();
    if (!root_build_dir.is_absolute() || !root_out_dir.is_absolute()
        || !root_gen_dir.is_absolute()) {
        *error = Error("Build output directories must be absolute paths");
        return std::nullopt;
    }

    TargetOutputPlan plan{
        .manifest_path = (root_build_dir / "build.ninja").string(),
        .reserved_gen_dir = root_gen_dir.string(),
        .targets = {},
    };
    if (is_within(root_gen_dir, fs::path(plan.manifest_path))) {
        *error = Error("The generated manifest may not use reserved root_gen_dir");
        return std::nullopt;
    }
    std::map<std::string, bool> generated_files;
    std::vector<CanonicalSource> sources;
    if (!add_generated_file(plan.manifest_path, &generated_files, Span(), error))
        return std::nullopt;

    for (const TargetNode* target : builder.target_nodes()) {
        const NodeIdentity& identity = target->identity();
        std::string expected_label = std::string(identity.build_root.string())
            + ":" + identity.name;
        if (identity.build_root.string() == "//")
            expected_label = "//:" + identity.name;
        if (identity.toolchain != NodeIdentity::kMvpToolchain
            || !valid_target_name(identity.name)
            || identity.name != target->label()
            || identity.canonical_label != expected_label) {
            *error = Error(
                target->span(),
                "Invalid target identity '" + identity.canonical_label + "'");
            return std::nullopt;
        }
        if (!supported_target_kind(target->type())) {
            *error = Error(target->span(), "Unsupported target kind");
            return std::nullopt;
        }

        fs::path build_root;
        std::string root_error;
        if (!build_root_relative_path(identity.build_root, &build_root, &root_error)) {
            *error = Error(target->span(), root_error);
            return std::nullopt;
        }
        MappedTargetOutputs mapped{
            .target = target,
            .canonical_label = identity.canonical_label,
            .fragment_path = generated_path(
                root_out_dir, build_root / (identity.name + ".ninja")),
            .compile_units = {},
            .object_paths = {},
            .artifact_path = std::nullopt,
        };
        if (!add_generated_file(mapped.fragment_path, &generated_files, target->span(), error))
            return std::nullopt;

        std::set<std::string> target_sources;
        for (const DeclaredPath& declared : target->general().resolved_sources) {
            CanonicalSource source;
            fs::path relative_source;
            if (!validate_source(
                    declared, workspace.path_access(), &source, &relative_source, error))
                return std::nullopt;
            if (!target_sources.insert(source.path.string()).second) {
                *error = Error(
                    declared.span,
                    "Source path resolves to a duplicate file in this target");
                return std::nullopt;
            }
            sources.push_back(source);

            const std::string extension = relative_source.extension().string();
            if (is_header(extension))
                continue;
            if (!is_compilable_source(extension)) {
                *error = Error(declared.span, "Unsupported source extension '" + extension + "'");
                return std::nullopt;
            }

            const std::string object_name = identity.name + "."
                + relative_source.stem().string() + ".o";
            const fs::path object_relative = relative_source.parent_path() / object_name;
            const std::string object_path = generated_path(root_out_dir, object_relative);
            if (!add_generated_file(object_path, &generated_files, declared.span, error))
                return std::nullopt;
            mapped.object_paths.push_back(object_path);
            mapped.compile_units.push_back({
                .source_path = source.path.string(),
                .object_path = object_path,
                .language = extension == ".c" ? SourceLanguage::C : SourceLanguage::Cxx,
            });
        }

        switch (target->type()) {
            case TargetNode::SourceSet:
                break;
            case TargetNode::StaticLibrary:
                mapped.artifact_path = generated_path(
                    root_out_dir, build_root / ("lib" + identity.name + ".a"));
                break;
            case TargetNode::Executable:
                mapped.artifact_path = generated_path(root_out_dir, build_root / identity.name);
                break;
            default:
                break;
        }
        if (mapped.artifact_path
            && !add_generated_file(*mapped.artifact_path, &generated_files, target->span(), error))
            return std::nullopt;

        if (is_within(root_gen_dir, fs::path(mapped.fragment_path))
            || (mapped.artifact_path
                && is_within(root_gen_dir, fs::path(*mapped.artifact_path)))) {
            *error = Error(
                target->span(), "MVP target outputs may not use reserved root_gen_dir");
            return std::nullopt;
        }
        for (const std::string& object_path : mapped.object_paths) {
            if (is_within(root_gen_dir, fs::path(object_path))) {
                *error = Error(
                    target->span(), "MVP target outputs may not use reserved root_gen_dir");
                return std::nullopt;
            }
        }
        plan.targets.push_back(std::move(mapped));
    }

    for (const auto& [path_string, is_directory] : generated_files) {
        if (is_directory)
            continue;
        std::error_code ec;
        fs::path generated = fs::weakly_canonical(path_string, ec);
        if (ec) {
            *error = Error("Could not normalize generated output path '" + path_string + "'");
            return std::nullopt;
        }
        for (const CanonicalSource& source : sources) {
            if (generated == source.path) {
                *error = Error(source.span, "Generated output collides with source file '"
                                + source.path.string() + "'");
                return std::nullopt;
            }
        }
    }

    return plan;
}

}
