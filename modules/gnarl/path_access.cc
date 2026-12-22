#include "gnarl/path_access.h"

#include <cerrno>
#include <fstream>
#include <system_error>
#include <vector>

#include "gnarl/error.h"

namespace gnarl {
namespace {

bool is_within(const std::filesystem::path& parent, const std::filesystem::path& path) {
    auto parent_part = parent.begin();
    auto path_part = path.begin();
    for (; parent_part != parent.end(); ++parent_part, ++path_part) {
        if (path_part == path.end() || *parent_part != *path_part)
            return false;
    }
    return true;
}

std::optional<Path> normalize_logical(
    PathView input,
    PathView context,
    const Span& origin,
    Error* error) {
    Path base;
    if (input.is_source_absolute()) {
        base = Path("//");
    } else {
        if (input.is_absolute()) {
            *error = Error(origin, "Host paths are not valid logical paths");
            return std::nullopt;
        }
        base = Path(context);
        if (!base.is_source_absolute())
            base = Path("//");
    }

    std::vector<std::string> components;
    PathParser base_parser = base.components();
    PathParser::Component component;
    if (!base_parser.advance(component)
        || component.kind != PathParser::Component::SourceDir) {
        *error = Error(origin, "Invalid logical path context");
        return std::nullopt;
    }
    while (base_parser.advance(component)) {
        if (component.kind != PathParser::Component::Normal) {
            *error = Error(origin, "Invalid logical path context");
            return std::nullopt;
        }
        components.emplace_back(component.data);
    }

    PathParser input_parser = input.components();
    if (input.is_source_absolute())
        input_parser.advance(component);
    while (input_parser.advance(component)) {
        if (component.kind == PathParser::Component::Normal) {
            components.emplace_back(component.data);
            continue;
        }
        if (component.kind != PathParser::Component::ParentDir) {
            *error = Error(origin, "Invalid logical path");
            return std::nullopt;
        }
        if (components.empty()) {
            *error = Error(origin, "Path escapes the source root");
            return std::nullopt;
        }
        components.pop_back();
    }

    Path result("//");
    for (const std::string& value : components)
        result += value;
    return result;
}

void set_filesystem_error(
    std::string_view operation,
    const std::filesystem::path& path,
    const std::error_code& error,
    const Span& origin,
    Error* output) {
    *output = Error(
        origin,
        std::string(operation) + " '" + path.string() + "': " + error.message());
}

}

PathAccess::PathAccess(std::filesystem::path source_root)
    : m_source_root(std::move(source_root)) {
    std::error_code ec;
    m_source_root = std::filesystem::weakly_canonical(m_source_root, ec);
    if (ec)
        m_source_root = m_source_root.lexically_normal();
}

std::optional<ResolvedPath> PathAccess::resolve(
    PathView input,
    PathView context,
    const Span& origin,
    Error* error) const {
    std::optional<Path> logical = normalize_logical(input, context, origin, error);
    if (!logical)
        return std::nullopt;

    std::optional<std::filesystem::path> host = host_path(*logical, origin, error);
    if (!host)
        return std::nullopt;

    std::filesystem::path resolved;
    if (!resolve_host_path(*host, origin, &resolved, error))
        return std::nullopt;
    return ResolvedPath{.logical = std::move(*logical), .host = std::move(resolved)};
}

std::optional<Path> PathAccess::from_host(
    const std::filesystem::path& host,
    const Span& origin,
    Error* error) const {
    std::error_code ec;
    std::filesystem::path resolved = std::filesystem::weakly_canonical(host, ec);
    if (ec) {
        set_filesystem_error("Could not resolve path", host, ec, origin, error);
        return std::nullopt;
    }
    if (!is_within(m_source_root, resolved))
        return std::nullopt;

    std::filesystem::path relative = resolved.lexically_relative(m_source_root);
    Path result("//");
    if (!relative.empty())
        result += relative.generic_string();
    return result;
}

std::optional<std::filesystem::path> PathAccess::host_path(
    PathView logical,
    const Span& origin,
    Error* error) const {
    if (!logical.is_source_absolute()) {
        *error = Error(origin, "Expected a source-root-relative logical path");
        return std::nullopt;
    }
    std::string_view relative = logical.string().substr(2);
    return (m_source_root / std::filesystem::path(std::string(relative))).lexically_normal();
}

std::optional<std::string> PathAccess::read_file(
    const ResolvedPath& path,
    const Span& origin,
    Error* error) const {
    std::ifstream input(path.host, std::ios::binary);
    if (!input) {
        std::error_code ec(errno, std::generic_category());
        set_filesystem_error("Could not read file", path.host, ec, origin, error);
        return std::nullopt;
    }

    return std::string(
        std::istreambuf_iterator<char>(input),
        std::istreambuf_iterator<char>());
}

bool PathAccess::exists(
    const ResolvedPath& path,
    bool* result,
    const Span& origin,
    Error* error) const {
    std::error_code ec;
    std::filesystem::file_status status = std::filesystem::status(path.host, ec);
    if (ec == std::errc::no_such_file_or_directory) {
        *result = false;
        return true;
    }
    if (ec) {
        set_filesystem_error("Could not query path", path.host, ec, origin, error);
        return false;
    }
    *result = std::filesystem::exists(status);
    return true;
}

bool PathAccess::is_directory(
    const ResolvedPath& path,
    bool* result,
    const Span& origin,
    Error* error) const {
    std::error_code ec;
    std::filesystem::file_status status = std::filesystem::status(path.host, ec);
    if (ec == std::errc::no_such_file_or_directory) {
        *result = false;
        return true;
    }
    if (ec) {
        set_filesystem_error("Could not query path", path.host, ec, origin, error);
        return false;
    }
    *result = std::filesystem::is_directory(status);
    return true;
}

bool PathAccess::write_host_file(
    const std::filesystem::path& path,
    std::string_view contents,
    const Span& origin,
    Error* error) const {
    std::ofstream output(path, std::ios::binary);
    if (!output) {
        std::error_code ec(errno, std::generic_category());
        set_filesystem_error("Could not write file", path, ec, origin, error);
        return false;
    }
    output.write(contents.data(), static_cast<std::streamsize>(contents.size()));
    if (!output) {
        std::error_code ec(errno, std::generic_category());
        set_filesystem_error("Could not write file", path, ec, origin, error);
        return false;
    }
    return true;
}

bool PathAccess::resolve_host_path(
    const std::filesystem::path& host,
    const Span& origin,
    std::filesystem::path* resolved,
    Error* error) const {
    std::error_code ec;
    *resolved = std::filesystem::weakly_canonical(host, ec);
    if (ec) {
        set_filesystem_error("Could not resolve path", host, ec, origin, error);
        return false;
    }
    if (!is_within(m_source_root, *resolved)) {
        *error = Error(origin, "Path escapes the canonical source root");
        return false;
    }
    return true;
}

}
