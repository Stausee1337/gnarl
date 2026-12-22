#ifndef GNARL_PATH_ACCESS_H_
#define GNARL_PATH_ACCESS_H_

#include <filesystem>
#include <optional>
#include <string>
#include <string_view>

#include "gnarl/logical_path.h"

namespace gnarl {

class Error;
struct Span;

struct ResolvedPath final {
    Path logical;
    std::filesystem::path host;
};

class PathAccess final {
public:
    explicit PathAccess(std::filesystem::path source_root);

    std::optional<ResolvedPath> resolve(
        PathView input,
        PathView context,
        const Span& origin,
        Error* error) const;

    std::optional<Path> from_host(
        const std::filesystem::path& host,
        const Span& origin,
        Error* error) const;

    std::optional<std::filesystem::path> host_path(
        PathView logical,
        const Span& origin,
        Error* error) const;

    std::optional<std::string> read_file(
        const ResolvedPath& path,
        const Span& origin,
        Error* error) const;

    bool exists(
        const ResolvedPath& path,
        bool* result,
        const Span& origin,
        Error* error) const;

    bool is_directory(
        const ResolvedPath& path,
        bool* result,
        const Span& origin,
        Error* error) const;

    bool write_host_file(
        const std::filesystem::path& path,
        std::string_view contents,
        const Span& origin,
        Error* error) const;

    const std::filesystem::path& source_root() const { return m_source_root; }

private:
    bool resolve_host_path(
        const std::filesystem::path& host,
        const Span& origin,
        std::filesystem::path* resolved,
        Error* error) const;

    std::filesystem::path m_source_root;
};

}

#endif // GNARL_PATH_ACCESS_H_
