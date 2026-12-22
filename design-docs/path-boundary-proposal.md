# Gnarl logical paths and host filesystem boundary

## Status and scope

This proposal defines the path contract to use before migrating production
callers. It complements
[`logical-path-filesystem-review.md`](logical-path-filesystem-review.md), which inventories
the current APIs and call sites. This is a design document only; it does not
change the implementation or promise that current behavior already satisfies
the proposed contract.

The boundary is between:

1. **Logical Gnarl paths**: `Path`/`PathView`, labels, `//`, and paths resolved
   using a declaration or build-root context.
2. **Host filesystem paths**: `std::filesystem::path`, host path operations,
   filesystem queries, canonicalization, file I/O, and build/output locations.

The two representations must not be used interchangeably, even though both
currently have string constructors and several operations happen to look
similar.

## Contract

### Logical paths

`Path` remains the owning, string-backed Gnarl path value; `PathView` remains a
non-owning view for parsing and lookup. Logical paths preserve Gnarl spelling
and component rules, including the special `//` source-root marker. They are
used for labels, imports, build-root identities, declaration-relative paths,
and user-visible path builtins.

Logical operations include parsing, joining, parent/file extraction, label
identity, and source-root-aware lexical normalization. They do not inspect the
host filesystem, resolve symlinks, open files, or query existence. In
particular, `normalize` is not a filesystem canonicalization operation.

The path-facing API must always receive its resolution context explicitly:

```cpp
struct PathContext {
    Path declaration_dir;  // Owning, normalized logical directory.
};
```

The context is `//` for the source root or a normalized logical directory for a
build file/import. It is not inferred from the current process directory or an
implicit global `Workspace::current()`. The `Path` member owns its bytes;
callers must not retain `PathView`s into a temporary context.

### Host paths

Host paths use `std::filesystem::path` from the moment a value denotes a host
location. This includes the canonical source root, command-line build
directory, build/output directories, canonical source files, generated
artifacts, and paths passed to C++ or C filesystem APIs.

Only the filesystem boundary performs host operations: canonicalization,
symlink-aware containment checks, existence/type queries, directory creation,
reading, and writing. Code that only manipulates labels or `Path` values does
not include or manufacture host paths.

### Boundary API

Expose one workspace-owned `PathAccess` facade. Its implementation can use a
private host-filesystem backend; callers should not reimplement conversion or
string round-trips:

```cpp
struct ResolvedPath {
    Path logical;                    // Owning, normalized Gnarl identity.
    std::filesystem::path host;      // Owning host location.
};

class PathAccess {
public:
    std::optional<ResolvedPath> resolve(
        PathView input,
        const PathContext& context,
        Span origin,
        Error* error) const;

    std::optional<Path> from_host(
        const std::filesystem::path& host,
        Span origin,
        Error* error) const;

    std::optional<std::string> read_file(
        const ResolvedPath& path,
        Span origin,
        Error* error) const;

    bool exists(
        const ResolvedPath& path,
        bool* result,
        Span origin,
        Error* error) const;

    bool write_host_file(
        const std::filesystem::path& path,
        std::string_view contents,
        Span origin,
        Error* error) const;
};
```

This is the API shape, not a required spelling for every method. A regular-file
query can follow the same result/error convention when needed. `PathAccess` is
owned by `Workspace` and holds an immutable canonical `std::filesystem::path`
source root. It receives declaration context per resolution, so it does not
need to find a scope or current workspace behind the caller's back.

`resolve` accepts relative logical paths (resolved against
`context.declaration_dir`) and `//` paths (resolved against the source root).
It returns both representations once, avoiding repeated `string()` /
`std::filesystem::path(...)` conversions. A host-rooted path such as `/a/b` is
not a logical path input; callers with a host path use host-path APIs or
`from_host`. This explicit rule prevents `/a/b`, `//a/b`, and `a/b` from
silently changing meaning at a conversion.

`from_host` returns a `//` logical path only for a host path that can be
represented under the source root. A path outside that root is not converted
to a logical path; it remains a host path. Callers must not encode an arbitrary
external host path into a label or cache key.

### Ownership and lifetime

- `Path` and both fields of `ResolvedPath` own their contents.
- `PathView` is borrowed and valid only while its source `Path`, string, or
  parser component remains alive. Do not store it in a cache, `SourceFile`, or
  `ResolvedPath`.
- `resolve` copies the input and context-derived spelling into its returned
  `Path`; no returned object refers to the input view.
- `PathAccess` and its source-root path live at least as long as the
  `Workspace`. The root is fixed at workspace construction.
- `BuildConfig` stores its build, output, and generated directories as
  `std::filesystem::path`, not serialized strings. A `ResolvedPath` is a
  value, not a view into the workspace or a temporary conversion buffer.

### Context and normalization rules

1. Resolve relative paths against their explicit declaration directory.
   Imports use the importing file's parent; labels use the declaring
   `BuildRoot`; `//` always denotes the workspace source root.
2. Inspect components before discarding traversal information. Reject a
   logical path that attempts to move above `//`; do not normalize away
   evidence of an escape and then accept it.
3. Normalize logical separators and `.` components using Gnarl's established
   `Path` rules. Do not apply host `lexically_normal()` to `//` paths.
4. For source-file access, map the normalized source-relative components under
   the canonical source root. For existing files, canonicalize the candidate
   and verify the resolved result remains within the canonical source root;
   this second check rejects symlink escapes as well as lexical escapes.
5. Filesystem canonicalization is policy-specific: use `canonical` when an
   existing source file is required; use `weakly_canonical` for configured
   build/output locations where final components may not yet exist. Use
   error-code overloads and retain the operation's context in diagnostics.
6. Host output paths are normalized and checked with host-path component
   semantics. They are not passed through `Path::normalize`, source-root
   containment, or label conversion unless the operation explicitly concerns
   a source file.
7. Preserve the existing policy that build directories must be absolute and
   must not equal the source root. The build directory may otherwise be
   outside the source root.

### Errors

Boundary methods use the existing `Error*` propagation style and attach the
provided source `Span` when the operation originated in Gnarl input. They
return `std::nullopt` or `false` on failure and set `Error`; they do not throw
filesystem exceptions or return a partially converted path.

The backend uses `std::error_code` overloads for filesystem operations and
translates errors at the boundary into Gnarl diagnostics. `exists` reports
`false` without an error for an ordinary not-found result, but reports
permission and other query failures as errors. Higher layers retain
domain-specific messages such as “source path escapes the canonical source
root” and “source path is not a regular file” rather than exposing an
uncontextualized OS error. Missing build roots/imports continue to include the
originating label/import span.

## Current call sites at the boundary

| Existing code | Boundary classification and intended use |
| --- | --- |
| `gnarl.cc::main` and `resolve_build_config` | Host-only. `current_path`, `canonical`, and `weakly_canonical` stay in the CLI/filesystem layer. Pass canonical `std::filesystem::path` values into `Workspace`; keep `BuildConfig` directories as filesystem paths. Avoid converting them to strings and reparsing in `Workspace` or `target_output`. |
| `Workspace::import_from` | Logical input plus declaration context. Resolve the import against the importing `SourceFile`'s logical parent via `PathAccess`; use the returned logical path as its cache identity and the returned host path to read. |
| `Workspace::get_or_load_build_root` and `Label::parse` | Logical only until file access. Validate `//` and source-root traversal using logical components; derive labels/build-root identity from normalized logical paths. Resolve `BUILD.gn` with that root context only at the load boundary. |
| `SourceFile::load` / `read_entire_file` | Boundary transition. `SourceFile` stores the normalized logical source identity; the filesystem backend reads the host path from `ResolvedPath`. The low-level read/write helpers should accept `std::filesystem::path`, not `const char*` produced by `Path::c_str()`. |
| `Builder::initialize` (`//.gnarl`) | Logical path. Resolve through the workspace path facade before checking/reading; do not call `pathexists` on a logical string. |
| `functions.cc` path builtins, `rebase_path`, and `builtin_write_file` | Language-facing operations start with logical paths and the calling file's declaration directory. Preserve logical rebasing behavior and source spans. For filesystem reads/writes, use `PathAccess`; outputs that are explicitly host paths stay `std::filesystem::path`. |
| `build_nodes.cc` declared source paths | Keep declaration-relative resolution and source span on the logical side. Produce `ResolvedPath` for validation/consumption; canonical file identity and source-relative compiler input should be derived once under the source-root policy. |
| `effective_configs.cc` and `target_output.cc` | Host filesystem operations. Canonical source-root checks, regular-file checks, output mapping, lexical relative paths, and collision checks use `std::filesystem::path`. Declared paths cross through `PathAccess` once; canonical source results remain host paths, with a logical identity retained only where needed for diagnostics/cache keys. |
| `ninja_writer.cc` | Host output paths end-to-end. Directory creation and manifest writes use filesystem paths. Serialization to Ninja/shell syntax happens only when emitting the manifest, with the appropriate escaping. |
| Test fixtures and fixture setup | Use host paths for temporary fixture creation and filesystem expectations; use logical `Path` values only when asserting labels, imports, normalization, or source-root semantics. |

`logical_path.cc` currently defines lexical Gnarl behavior. POSIX filesystem
operations are handled separately by the filesystem boundary.
After migration, `Path`, `PathView`, parser, join, and label-related helpers
remain logical; `pathexists` and any other filesystem operation move behind
`PathAccess`. `resolve_unique` is replaced by explicit context-aware resolve
and host-to-logical conversion. Do not retain a helper whose name hides
whether its argument is a logical or host path.

## Migration invariants

Migrate incrementally, with the boundary API available before changing
callers. Preserve these behaviors and verify them with focused regression
tests during implementation:

- `//` remains source-root-relative, while relative imports and labels remain
  declaration/build-root-relative.
- Labels retain their canonical logical identity and existing textual spelling
  where spelling is user-visible; cache keys use owned, normalized logical
  identities rather than borrowed views or host canonical strings.
- Traversal above the source root is rejected before normalization, and
  symlink-resolved source files cannot escape the canonical source root.
- Existing-source checks continue to require a regular file; missing files,
  invalid build roots, and duplicate or conflicting outputs retain
  source-aware diagnostics.
- Host absolute paths are never accidentally interpreted as `//` paths, and
  source-root conversion never changes an arbitrary external host path into a
  Gnarl label.
- Build/output locations remain host paths, may be outside the source tree,
  and preserve the existing “build directory is not the source root” rule.
- Filesystem errors remain explicit and error-code-based; filesystem
  exceptions and `errno`-only failures do not leak across the boundary.
- `PathView` remains a transient convenience only. Persisted state and API
  results own their path data.
- Ninja and compiler command serialization is unchanged by the in-memory type
  migration; escaping remains at the output-format boundary.
- Path spelling, separators, dotfiles, root handling, and cache equality are
  not silently changed by adopting `std::filesystem::path` semantics for
  logical paths.

The first implementation step should add this contract and tests around
conversion/escape behavior, then migrate source loading and build-root/import
resolution. Host-only output code can remain on `std::filesystem::path`
throughout; no wholesale replacement of either path model is intended.
