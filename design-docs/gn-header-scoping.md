# C/C++ Header Scoping: What GN Can Enforce

## Executive summary

C/C++ header visibility can be scoped, but there are several different meanings of
"scoped." Include directories and directory conventions control normal lookup, but
they are not authorization: if the compiler can read a private file, source code
can usually name it by another path. CMake's `PRIVATE`/`PUBLIC`/`INTERFACE`
properties have the same general limitation. [^1] [^2]

GN adds a stronger, build-graph-level check. A target can declare which files are
public, and `gn check` verifies that an include is backed by a valid dependency
path and an exposed header. This rejects many architectural mistakes, including a
target directly including a private header from an unrelated dependency. It is
still a checker rather than a filesystem security boundary: GN resolves only
headers it knows about, does not preprocess conditional code, and normally skips
system includes and generated includers. [^3] [^4]

The strongest practical enforcement comes from compiler modules, a custom
preprocessor-aware checker, or an isolated/staged filesystem. Those approaches
cost more in metadata and tooling. For Gnarl, the sensible first step is a
GN-like post-resolution checker that maps files to owning targets and validates
literal include edges against `deps`, `public_deps`, and `public`. [^5]

## Three levels of header scoping

### 1. Lookup scoping: useful convention, weak enforcement

`-I`, `-iquote`, and equivalent compiler options define search paths. Quoted
includes search the including file's directory first; `-iquote` applies to quoted
includes and `-I` applies to both quoted and angle includes. These flags do not
encode target ownership. `#include_next` is intended for wrapper headers, not
access control. [^1]

A project can publish headers under an exported `include/` tree and keep
implementation headers elsewhere. This makes the intended API clear and reduces
accidental includes, but it does not prevent a compilation action with access to
the source tree from naming an implementation header directly. A genuinely
isolated or staged input tree can deny reads of omitted files, but it must still
include private implementation headers when a permitted public header needs them
transitively. [^1] [^6]

### 2. Build-graph scoping: enforceable as a diagnostic

GN's `public` variable controls which files a target exposes. If `public` is
omitted, files in `sources` are implicitly public. If `public` is present, only
listed files are public; `public = []` therefore makes ordinary source headers
private. `public` may also list files not present in `sources`. [^7]

GN then checks the include against the dependency graph. The first dependency edge
from an includer may be `deps` or `public_deps`; subsequent traversal normally
uses only `public_deps`. `data_deps` does not authorize header inclusion. Thus:

```text
A --deps--> B --public_deps--> C
```

allows A to reach C's exposed headers, while:

```text
A --deps--> B --deps--> C
```

does not make C's headers transitively available to A. A direct dependency is
still required when A itself includes C's headers. [^3]

This makes the distinction between implementation and interface dependencies
useful:

- `deps` means "this target needs the dependency to implement itself."
- `public_deps` means "the dependency is part of this target's exposed interface
  and should remain reachable to consumers."
- `public` identifies which files form that interface.
- `public_configs` propagates required compile settings such as include directories
  and defines along the corresponding public dependency path. [^3] [^8]

GN's `visibility` variable is a different rule. It controls which targets may
declare a dependency on a target; it does not directly determine which headers
are public. `friend` is also narrower than a dependency declaration: it permits
matching includer targets to use private headers, but does not create a dependency
or propagate through another target. [^9] [^10]

### 3. Compiler or execution scoping: strongest enforcement

Clang module maps can mark a header as `private` and can require declared module
uses with `-fmodules-decluse`. This moves some policy into the compiler, although
it applies only when module metadata and the relevant options cover the build, and
the diagnostics can be disabled. [^11]

Bazel's C++ rules provide a useful comparison: `hdrs` are public while headers in
`srcs` are private, and the optional `layering_check` feature rejects direct
includes of transitive dependencies while allowing valid transitive use. This
requires a supported toolchain and explicit opt-in. [^12]

Buck2's `headers` and `exported_headers` primarily control which headers are
supplied to consumers through generated header trees. CMake's
`PRIVATE`/`PUBLIC`/`INTERFACE` properties propagate usage requirements but do not
provide a built-in per-include ownership check. [^2] [^13]

## How GN's checker works

GN builds a map from declared file paths to all targets that contain them,
including `sources`, `public`, and selected generated outputs. An include is
resolved against the including file's directory and the target's effective
include directories, then looked up in that declaration map rather than directly
in the filesystem. If a file has multiple owners, any owner that permits the
include can make the edge valid. [^4]

The checker is therefore best understood as a static graph lint:

```mermaid
flowchart LR
    Source["Including source/header"] --> Scan["Literal include scan"]
    Scan --> Resolve["Resolve spelling using file dir + include_dirs"]
    Resolve --> Owners["Declared file -> target owners"]
    Owners --> Reach["Check deps/public_deps reachability"]
    Reach --> Public["Check public/friend/strict rules"]
    Public --> Result["Diagnostic or accepted edge"]
```

GN's strict mode adds rules for public headers. A strict public header cannot
include its target's private header or rely on a private first-hop dependency.
Strictness can also prevent a dependent from reaching a target's `public_deps`
through an intermediate target. GN provides explicit exceptions for circular
includes and strict-check exclusions. [^4]

The checker has important coverage limits:

- It recognizes literal include directives and does not evaluate preprocessor
  conditionals or macro-generated include operands. [^4]
- It normally skips angle-bracket includes unless system checking is enabled. [^4]
- It normally skips generated files as includers, although generated outputs can
  be known as included headers. [^4]
- Unknown files are ignored, so a successful check does not prove that every
  compiler-visible include was declared. [^3] [^4]
- `nogncheck`, `check_includes = false`, and `.gn` filters can suppress checks. [^3]

Consequently, GN catches declared graph violations while leaving source parsing,
conditional compilation, generated-file setup, and escape hatches as
configuration responsibilities.

## A concrete dependency example

Suppose `app` includes `api.h`, and `api.h` includes `detail.h`:

```text
app  --deps-->  library  --public_deps-->  dependency
                  |                         |
               api.h                    detail.h
```

If `api.h` is in `library`'s `public` list and `detail.h` is public in
`dependency`, the chain can be valid. If `library` uses an ordinary private
`deps` edge to `dependency`, `app` cannot rely on that edge to include
`detail.h` directly. If `app` directly includes `detail.h`, it needs its own
valid dependency path. This is the practical value of separating public
interface dependencies from implementation dependencies. [^3] [^8]

For tests, `friend` is a targeted escape hatch: the library can keep an
implementation header private while allowing a named test target to include it.
The test still needs a normal dependency on the library. [^10] [^14]

## What tools can and cannot prove

Compiler dependency files such as `-MMD` flatten a translation unit's
prerequisites. They are useful for incremental rebuilds but cannot distinguish
an allowed transitive include from a forbidden direct include. `-H` exposes an
indented include stack and can be used to reconstruct observed parent-to-child
edges for a particular configuration. [^15]

IWYU and Clang include-cleaner answer a different question: whether declarations
are included from appropriate provider headers and whether includes are unused.
They are useful hygiene tools, not target-visibility checkers. A custom
Clang/LibTooling checker can observe `PPCallbacks::InclusionDirective`, resolve
the including location and included file, and compare the edge against a build
graph. It still observes only the active preprocessor configuration, so multiple
configurations must be checked. [^16]

## Practical recommendation for Gnarl

Gnarl already stores most of the relevant target metadata: `deps`,
`public_deps`, `data_deps`, `public`, `friend`, `visibility`, and
`check_includes`. It resolves labels after build-root loading, which is the right
point to run a header checker. [^17]

The minimal useful implementation should:

1. Preserve whether `public` was omitted versus explicitly set to `[]`; these
   states have different GN semantics.
2. Give each target its declaring build-root path and normalize every source and
   public-header path relative to it.
3. Build a file-to-multiple-owners map.
4. Scan literal quoted includes in declared C/C++ sources and headers.
5. Resolve includes relative to the including file and configured include
   directories.
6. Permit an exposed header only when the includer has a direct `deps` or
   `public_deps` edge followed by zero or more `public_deps` edges.
7. Keep `data_deps` out of header authorization.
8. Report the including file, line, spelling, resolved path, owner, and missing
   dependency/public-header reason.

Initially, Gnarl should treat unknown includes as a warning or explicit
coverage limitation rather than silently claiming correctness. A later strict
mode can add private-header checks, `friend`, generated-header ownership,
`allow_circular_includes_from`, conditional configurations, and suppression
rules. [^17]

Gnarl's current graph traversal only loads build roots reached from the initial
root. A checker based on that graph cannot reason about an owner in an
undiscovered build root, so stronger guarantees require either complete root
discovery or an explicit project target catalog. [^17]

## Confidence assessment

The GN behavior described here is high confidence: it is supported by the
official reference and the pinned GN implementation commit
`29828383fc3a513c12161d717ed78e5c176db978`. The report treats the implementation
as authoritative where the reference and source disagree, notably around
transitive `public_deps`, strict-mode defaults, and the documented `--force`
behavior. [^3] [^4]

The comparisons with Bazel, Buck2, CMake, Clang modules, and compiler tracing
describe documented capabilities and practical limits, not a guarantee for every
custom toolchain configuration. The Gnarl recommendations are design guidance
based on the current working tree, which contains local modifications and does
not yet implement Ninja generation or header checking. [^17]

## Footnotes

[^1]: [GCC directory options](https://gcc.gnu.org/onlinedocs/gcc/Directory-Options.html), §3.17; [GCC wrapper headers](https://gcc.gnu.org/onlinedocs/cpp/Wrapper-Headers.html), §2.7.
[^2]: [CMake `target_include_directories`](https://cmake.org/cmake/help/latest/command/target_include_directories.html).
[^3]: [GN reference, `public`](https://gn.googlesource.com/gn/+/29828383fc3a513c12161d717ed78e5c176db978/docs/reference.md#var_public); [GN reference, `public_deps`](https://gn.googlesource.com/gn/+/29828383fc3a513c12161d717ed78e5c176db978/docs/reference.md#var_public_deps); [GN reference, `cmd check`](https://gn.googlesource.com/gn/+/29828383fc3a513c12161d717ed78e5c176db978/docs/reference.md#cmd_check).
[^4]: [GN `header_checker.cc:211-220,262-288,315-374,381-418,420-464,674-709`](https://gn.googlesource.com/gn/+/29828383fc3a513c12161d717ed78e5c176db978/src/gn/header_checker.cc); [GN `c_include_iterator.cc:44-151`](https://gn.googlesource.com/gn/+/29828383fc3a513c12161d717ed78e5c176db978/src/gn/c_include_iterator.cc); [GN header checker tests:210-290,452-655](https://gn.googlesource.com/gn/+/29828383fc3a513c12161d717ed78e5c176db978/src/gn/header_checker_unittest.cc).
[^5]: [Gnarl `build_nodes.h:57-83`](modules/gnarl/build_nodes.h); [Gnarl `builder.cc:94-111,114-143`](modules/gnarl/builder.cc).
[^6]: [Linux kernel exported headers](https://docs.kernel.org/kbuild/headers_install.html).
[^7]: [GN reference, `public`:7067-7118](https://gn.googlesource.com/gn/+/29828383fc3a513c12161d717ed78e5c176db978/docs/reference.md#var_public); [GN `target_generator.cc:211-223`](https://gn.googlesource.com/gn/+/29828383fc3a513c12161d717ed78e5c176db978/src/gn/target_generator.cc#211).
[^8]: [GN reference, `public_configs`:7120-7169](https://gn.googlesource.com/gn/+/29828383fc3a513c12161d717ed78e5c176db978/docs/reference.md#var_public_configs); [GN `target.cc:595-618,872-883`](https://gn.googlesource.com/gn/+/29828383fc3a513c12161d717ed78e5c176db978/src/gn/target.cc#595).
[^9]: [GN reference, `visibility`:7526-7550](https://gn.googlesource.com/gn/+/29828383fc3a513c12161d717ed78e5c176db978/docs/reference.md#var_visibility); [GN `target.cc:583-585,1185-1198`](https://gn.googlesource.com/gn/+/29828383fc3a513c12161d717ed78e5c176db978/src/gn/target.cc#1185).
[^10]: [GN reference, `friend`:6400-6424](https://gn.googlesource.com/gn/+/29828383fc3a513c12161d717ed78e5c176db978/docs/reference.md#var_friend); [GN header checker tests:452-481](https://gn.googlesource.com/gn/+/29828383fc3a513c12161d717ed78e5c176db978/src/gn/header_checker_unittest.cc#452).
[^11]: [Clang Modules, header declarations](https://clang.llvm.org/docs/Modules.html#header-declaration); [Clang Modules, use declarations](https://clang.llvm.org/docs/Modules.html#use-declaration); [Clang `-Wprivate-header`](https://clang.llvm.org/docs/DiagnosticsReference.html#wprivate-header).
[^12]: [Bazel C++ header inclusion checking](https://bazel.build/reference/be/c-cpp#header-inclusion-checking).
[^13]: [Buck2 `cxx_library`](https://buck2.build/docs/prelude/rules/cxx/cxx_library/); [CMake usage requirements](https://cmake.org/cmake/help/latest/command/target_link_libraries.html).
[^14]: [Chromium `components/winhttp/BUILD.gn`](https://github.com/chromium/chromium/blob/df0745ac55807adbcc8aef353682435c7699c449/components/winhttp/BUILD.gn#L5-L53); [Chromium `net_util_unittest.cc`](https://github.com/chromium/chromium/blob/df0745ac55807adbcc8aef353682435c7699c449/components/winhttp/net_util_unittest.cc#L5-L7).
[^15]: [GCC preprocessor options, `-H` and dependency options](https://gcc.gnu.org/onlinedocs/cpp/Preprocessor-Options.html#index-H); [Clang command-line reference, `-fshow-skipped-includes`](https://clang.llvm.org/docs/ClangCommandLineReference.html#cmdoption-clang-fshow-skipped-includes).
[^16]: [Clang `PPCallbacks::InclusionDirective`](https://clang.llvm.org/doxygen/classclang_1_1PPCallbacks.html); [IWYU README](https://github.com/include-what-you-use/include-what-you-use/blob/c1aeaa0c828a3b93db1f88f72342c938c8e4acea/README.md#L310-L324); [Clang include-cleaner](https://clang.llvm.org/extra/clang-tidy/checks/misc/include-cleaner.html).
[^17]: [Gnarl `build_nodes.h:57-83`](modules/gnarl/build_nodes.h); [Gnarl `build_nodes.cc:88-115`](modules/gnarl/build_nodes.cc); [Gnarl `builder.cc:94-143`](modules/gnarl/builder.cc); [Gnarl `workspace.cc:77-85`](modules/gnarl/workspace.cc); [Gnarl `design-docs/write-ninja-output.md:43-55`](design-docs/write-ninja-output.md).
