# `std::filesystem::path` and `logical_path` Review

## Executive conclusion

Gnarl currently uses both `std::filesystem::path` and a custom
`gnarl::Path`/`PathView` API, but they represent different concepts:

- `std::filesystem::path` is the appropriate representation for host
  filesystem paths, filesystem queries, canonicalization, directory creation,
  and interoperability with C++ and C filesystem APIs.
- `logical_path` carries Gnarl's logical path semantics, especially `//` as a
  source-root-relative path, source-root containment, declaration/build-root
  context, and conversion between host paths and Gnarl labels.

Neither API is currently a safe drop-in replacement for the other. The
strongest direction is to make the distinction explicit, use
`std::filesystem::path` for host paths, and retain a small Gnarl logical-path
adapter for labels and source-root-aware resolution.

## Current `std::filesystem::path` usage

Production use is concentrated in these areas:

| Area | Current operations |
| --- | --- |
| `modules/gnarl/gnarl.cc:70-100,166-186` | `current_path`, `weakly_canonical`, `canonical`, `lexically_normal`, path construction, parent handling |
| `modules/gnarl/effective_configs.cc:58-65,153` | host-path construction and `weakly_canonical`/`canonical` |
| `modules/gnarl/target_output.cc:81-110,144,153-154,183-193,264-274,323-329` | canonicalization, filesystem queries, lexical relative paths, normalization, iteration, containment, parent/stem/extension, and output collision checks |
| `modules/gnarl/ninja_writer.cc:26,113,122,234,337-338` | lexical relative paths, parent paths, and directory creation |

Tests also use filesystem paths for fixture setup and host-path expectations,
for example `tests/gnarl_target_output_tests.cc:14-16`,
`tests/gnarl_link_plan_tests.cc:15-17`, and
`tests/gnarl_effective_config_tests.cc:126-143`.

The current code relies on these standard-library semantics:

- host-path canonicalization and symlink resolution;
- error-code-aware filesystem operations;
- lexical normalization and relative-path computation;
- path component iteration and `parent_path`;
- `filename`, `stem`, and `extension`;
- `exists`, regular-file/directory checks, and directory creation;
- conversion to strings for C APIs and diagnostics.

## `logical_path` API and overlapping functionality

The custom API is a string-backed `Path` plus non-owning `PathView`, with
transparent string hashing and equality. Its declarations are in
`modules/gnarl/logical_path.h:16-28,55-172`; implementations are in
`modules/gnarl/logical_path.cc:19-299`.

| `logical_path` capability | Closest standard-library capability | Important difference |
| --- | --- | --- |
| Construction and string access | `std::filesystem::path` constructors and `string()` | `Path` preserves Gnarl spellings and logical markers |
| `parent()` and `file()` | `parent_path()` and `filename()` | Empty paths, trailing separators, and root handling need explicit compatibility tests |
| Component parsing and iteration | `path` iterators | `PathParser` recognizes Gnarl's `/`, `//`, ordinary components, `..`, and discards `.`/empty components |
| `/`-style concatenation | `operator/` and `append` | `Path::operator+=` inserts `/` based on stored text; standard root-name/root-directory replacement rules differ |
| `normalize` | `lexically_normal()` | Gnarl normalization uses the active workspace source root |
| `resolve_unique` | No direct equivalent | Maps host paths under the source root back to `//` logical paths |
| `splitext` | `extension()` and `stem()` | Leading-dot and multi-dot filename behavior is custom |
| `pathexists` | `exists()` | `pathexists` uses POSIX `access(F_OK)` and returns only `bool` |
| String equality/hash | `path` comparison and `std::hash<path>` | `Path` compares original text, not normalized or filesystem identity |

`logical_path` does not expose general relative/proximate operations,
canonicalization, filesystem-aware absolute-path conversion, regular-file or
directory queries, directory creation, or error-code overloads.

## Standard-library APIs used but not provided by `logical_path`

The following standard-library functionality is used by current production
code and has no complete `logical_path` equivalent:

- `std::filesystem::current_path`;
- `absolute`, `canonical`, and `weakly_canonical`;
- `lexically_relative` and related relative/proximate behavior;
- `path::stem`, `path::extension`, and the standard component model;
- `exists`, `is_regular_file`, and `is_directory`;
- `create_directories`;
- filesystem operations accepting `std::error_code`;
- filesystem iteration and containment checks with host-path semantics;
- standard path comparison and hashing behavior.

Some of these are superficially covered by custom functions, but not with the
same semantics. In particular, `normalize` is not a replacement for
`weakly_canonical`: it is a logical Gnarl operation, while weak canonicalization
accounts for the host filesystem and symlinks.

## Improvements required before `logical_path` could replace host paths

If `logical_path` were made a candidate replacement for current
`std::filesystem::path` usage, it would need clearly defined additions:

1. **Separate logical and host semantics.** A single string-backed type must not
   silently treat `//foo`, `/foo`, and a host-relative `foo` as interchangeable.
   Introduce an explicit tagged representation or separate conversion layer.
2. **Canonicalization and symlink policy.** Provide `absolute`,
   `canonical`, and `weakly_canonical` equivalents with documented behavior
   for missing components, symlinks, and error codes.
3. **Filesystem queries.** Add error-aware `exists`, regular-file, directory,
   and directory-creation operations, or keep those operations in a host-path
   utility rather than enlarging the logical API.
4. **Relative-path operations.** Provide `lexically_relative`/`relative`
   behavior with defined handling for different roots and source-root markers.
5. **Component compatibility.** Specify empty paths, trailing separators,
   repeated separators, dotfiles, root paths, `..`, `filename`, `stem`, and
   extension behavior. Current `splitext` deliberately treats a leading-dot
   filename as having no extension (`logical_path.cc:279-292`).
6. **Joining rules.** Decide whether root-name/root-directory operands replace
   the left side as they do for `std::filesystem::path`, or retain Gnarl's
   current text-based concatenation (`logical_path.cc:94-106`).
7. **Identity and hashing.** Define whether cache identity is textual,
   lexical-normalized, canonical, or source-root-relative. Current
   `PathHash`/`PathEq` use original strings (`logical_path.h:130-162`,
   `logical_path.cc:174-176`), while a filesystem-path replacement could change
   unordered-map behavior.
8. **Interoperability and diagnostics.** Provide explicit, consistent
   conversions to strings and C APIs while preserving Gnarl `Error` context
   and source spans.
9. **Cross-platform behavior.** Document separators, root names, encoding, and
   platform-specific absolute-path rules instead of assuming POSIX behavior.

Implementing all of these would largely recreate a second filesystem-path
library. That is not justified for the logical-path portion of Gnarl.

## Where Gnarl semantics are superior

The custom API is stronger than raw `std::filesystem::path` when the operation
is about Gnarl's language or workspace model:

- `//foo` is source-root-relative, whereas `std::filesystem::path` interprets
  double-leading separators according to host-platform rules.
  `logical_path.cc:178-181,184-200,262-276` implements the Gnarl-specific meaning.
- Labels and imports resolve relative to declaration/build-root context, not
  merely relative to the process working directory. See
  `modules/gnarl/workspace.cc:14-30,77-80,112-120` and
  `modules/gnarl/label.cc:10-53,58-63,104-118`.
- Source-root escape checks are semantic validation rules. Calling
  `lexically_normal()` alone can erase the traversal evidence that must be
  validated before normalization.
- `resolve_unique` can map a host path under the source root back to a stable
  `//` label, which has no standard-library equivalent.
- `functions.cc:627-658` deliberately refuses rebasing between source-root
  `//` paths and ordinary host `/` paths.

These behaviors should remain explicit even if the underlying host-path
storage changes to `std::filesystem::path`.

## Opposite migration: replacing `logical_path` with `std::filesystem::path`

Replacing `logical_path` everywhere would simplify host-only code:

- storage and component iteration could use `std::filesystem::path`;
- canonicalization and filesystem queries would no longer need parallel
  wrappers;
- relative paths and directory creation would use standard APIs;
- C++ filesystem error-code behavior could be centralized.

However, a wholesale replacement would create semantic regressions:

- `std::filesystem::path` does not encode Gnarl's source-root `//` marker;
- declaration/build-root context would disappear from ordinary path operations;
- source-root containment and label conversion would become scattered helpers;
- current textual cache identity could change;
- standard root replacement and normalization rules differ from `Path`;
- existing `Error` diagnostics could change if filesystem exceptions or
  `error_code` values are allowed to leak through.

The safe migration is staged:

1. Classify interfaces as logical Gnarl paths or host filesystem paths.
2. Introduce explicit conversion helpers between `//` logical paths and host
   filesystem paths.
3. Migrate host-only fields, filesystem queries, I/O, canonicalization, and
   output mapping to `std::filesystem::path`.
4. Preserve source-root-aware labels, imports, rebasing, and containment checks
   behind a small logical-path API.
5. Normalize the chosen cache identity before insertion and add regression
   tests for spelling, symlink, and source-root cases.
6. Remove only custom wrappers that have no remaining Gnarl semantics.

## Recommendation

Do not replace either API wholesale. Make the boundary explicit:

- `std::filesystem::path` for host paths and filesystem operations;
- a smaller Gnarl logical-path type or adapter for labels, `//`, declaration
  roots, source-root containment, and source-aware diagnostics.

This reduces duplicated filesystem functionality without sacrificing the
language semantics that make `logical_path` valuable.

## Evidence and status notes

The current implementation uses both APIs in production:
`target_output.cc` is a useful model for host-path canonicalization and
collision checks, while `label.cc`, `workspace.cc`, `functions.cc`, and
`logical_path.cc` defines the logical-path behavior. `IDEA.md` and `todos.txt`
describe broader future direction rather than a complete path API contract;
path-related entries in `todos.txt:1-31` should therefore not be treated as
implemented behavior.
