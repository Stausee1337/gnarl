# Gnarl Ninja-output MVP contract

This is the implementation contract for the first usable Ninja-output release.
It resolves the choices left open in `write-ninja-output.md`. It specifies new
behavior; it does not claim that Ninja generation or the CLI already exists.

## Wave 1 implementation gate

Wave 1 implementation remains blocked until a separate human review approves
this MVP contract. The decisions recorded here are pending approval and do not
constitute approval.

## Repository baseline and boundary

The evaluator already recognizes `config`, `executable`, `source_set`, and
`static_library`, as well as several other GN-like target builtins. Nodes retain
source spans, typed flag/dependency/config fields, and resolved labels.
`Builder::resolve_node_tree` loads `BUILD.gn` roots and resolves target and
config references. It does not currently flatten configurations, check graph
cycles, generate Ninja files, or build targets. `gnarl.cc` currently accepts no
arguments and only evaluates/resolves the tree.

Analysis and validation must consume resolved nodes and validate the complete
graph before generated output is touched. The writer consumes a validated plan
and has no `Error*` parameter: expected errors belong to analysis/validation.
Do not silently drop supported-schema values that the writer cannot implement.

## Supported nodes and variables

Supported declarations:

| Declaration | MVP behavior |
| --- | --- |
| `config` | Supplies ordered compiler/linker flags; may compose other configs via `configs`. |
| `source_set` | Compiles C/C++ sources to objects; contributes those objects to dependent links. |
| `static_library` | Compiles sources and archives its own objects; its dependency closure remains available to final links. |
| `executable` | Compiles its own sources and links its own objects plus its transitive link closure. |

`shared_library`, `loadable_module`, `action`, `action_foreach`, `copy`,
`generated_file`, and `group` are not output-writer targets in this MVP. Their
declarations must fail with a source-spanned “unsupported target kind”
diagnostic; they must not be silently omitted. Consequently there are no custom
generated sources, runtime staging, shared objects, or standalone phony/group
targets in the initial contract.

The target/config declaration schema is closed:

| Declaration | Accepted variables |
| --- | --- |
| `config` | `cflags`, `cflags_c`, `cflags_cc`, `defines`, `include_dirs`, `ldflags`, `lib_dirs`, `libs`, `configs` |
| `source_set`, `static_library`, `executable` | `sources`, `cflags`, `cflags_c`, `cflags_cc`, `defines`, `include_dirs`, `ldflags`, `lib_dirs`, `libs`, `configs`, `public_configs`, `deps`, `public_deps`, `data_deps` |

Any other assigned variable in one of these declarations is an error with a
source-spanned diagnostic naming the variable, whether or not Gnarl recognizes
it as a GN variable. This includes variables known to affect builds but not
implemented here, such as `inputs`, `all_dependent_configs`,
`complete_static_lib`, `output_name`, `output_extension`, `visibility`,
`testonly`, precompiled headers/sources, Objective-C/assembly flags, and
action/group-specific variables. Inapplicable entries in the table are also
errors (for example, `sources` on a `config`). This is a closed schema, not a
best-effort allowlist.

The closed schema applies only to target/config declarations. Ordinary
variables and helper functions in `.gnarl`, imports, and build-file scopes
remain legal evaluator values and do not become build settings merely by
being defined. `current_os`, `current_cpu`, and `current_toolchain` may be
stubbed by `.gnarl`, but do not select or alter an MVP toolchain.

Only `.c` sources are compiled as C; `.cc` and `.cpp` are compiled as C++.
Header files (`.h`, `.hh`, `.hpp`, `.hxx`) in `sources` are ignored. Any other
source extension is an error, not an ignored input. Every `sources` path uses
Gnarl source-path semantics and must resolve to an existing regular file whose
canonical host path is inside the canonical source root (the directory
containing `.gnarl`); headers are checked too, even though they are not
compiled as source edges. This containment check applies after resolving
`.`/`..` and symlinks, including to host-absolute paths; a symlink that escapes
the source root is rejected. Missing files and paths outside the source root
are source-spanned errors.

## CLI and directory contract

The supported commands are:

```text
gnarl help
gnarl gen <build-dir>
gnarl --help
gnarl -h
```

`gnarl help` prints usage to stdout and exits 0.
`gnarl --help` and `gnarl -h` print usage to stdout and exit 0 for
compatibility. Other unknown commands or options, missing arguments, or extra
arguments are usage errors: print usage and a concise explanation to stderr,
then exit with status 2. `<build-dir>` is required, is relative to the process
working directory when not host-absolute, and may be host-absolute. The process
working directory is the source root (the directory containing `.gnarl`). One
invocation generates one build directory.
Evaluation and validation failures print source-aware diagnostics to stderr
and exit nonzero. Filesystem errors are outside the MVP contract.

Resolve the CLI argument to a normalized host-absolute directory and expose:

* `root_build_dir`: that directory.
* `root_out_dir`: `root_build_dir/out`.
* `root_gen_dir`: `root_build_dir/gen`.

Expose these three values as strings in `.gnarl`, imported files, and every
`BUILD.gn` scope before evaluation.
These are host paths, not `//` source-root paths. In build descriptions,
`//path` continues to mean source-root-relative, `/path` host-absolute, and a
plain relative path retains the existing context-relative Gnarl meaning.

`root_build_dir` contains the top-level `build.ninja`. For a target with name
`<TARGET>` declared in `//<BUILD_ROOT>`, place the corresponding Ninja
fragement at `root_out_dir/<BUILD_ROOT>/<TARGET>.ninja`. For each source file
with path `//<FILE_PATH>/<FILE_NAME>.<FILE_EXT>` compiled by that target, place
its object under `root_out_dir/<FILE_PATH>/<TARGET>.<FILE_NAME>.o`. Archive and
executable artifacts follow the same pattern, but they don't have a
`<FILE_NAME>` component. Omit the empty `<BUILD_ROOT>` component for `//` in
all cases. Target names must be single path components without dots (`.`);
names that cannot map uniquely to this layout are errors. An executable is
named exactly after its target; a static archive is `lib<TARGET>.a`. Output
names/extensions are not customizable. `root_gen_dir` is a reserved
generated-file directory for future targets. These MVP target kinds do not
produce files there. All Ninja paths are emitted relative to `root_build_dir`.

Before touching generated output, validate all supported nodes, paths,
configurations, dependency cycles, and output collisions, and compute the
complete generated graph. Then write the validated as a directory structure;
create `root_out_dir`, the reserved `root_gen_dir` is not needed. The top-level
`build.ninja` is glue code, defining all the rules and including the per target
Ninja fragements. Do not delete user files elsewhere in the build directory or
clean compiler outputs. Concurrent `gnarl gen` invocations for the same build
directory are unsupported. Interrupted writes, crash/power-loss consistency,
and atomic publication are outside the MVP contract; filesystem errors are also
outside its scope.

Detect output collisions before touching generated output. Normalize every
generated path relative to `root_build_dir` (including `root_out_dir` paths)
and reject duplicate paths, file/directory prefix conflicts, and
source-to-object collisions (including two spellings or symlinks resolving to
the same source within one target). This covers the `build.ninja` manifest, as
well as any per target fragments, objects, archives, executables, and other
generated Ninja files. Host paths are compared using the case-sensitive POSIX
path rules. Never select a winner based on traversal or declaration order.

## POSIX compiler and toolchain assumptions

The MVP targets a Linux/POSIX host build with ELF executables and the POSIX
`sh` command environment. The generated Ninja rules invoke `clang` for C,
`clang++` for C++ and executable linking, and `ar rcs` for static archives;
these commands must be available on `PATH`. Objects use `.o`, archives use
`.a`, and executable names have no suffix. Compiler, linker, archive tool,
shell, target OS/CPU, and sysroot are fixed for the MVP: there is no toolchain
declaration, cross-compilation, environment-based tool override, or Windows /
macOS support.

`cflags` applies to C and C++; `cflags_c` applies only to C; `cflags_cc`
applies only to C++. `defines` become `-D` arguments and `include_dirs` become
`-I` arguments. `lib_dirs` become `-L` arguments, `libs` entries become
`-l<entry>`, and `ldflags` are passed as linker arguments. Gnarl does not
reinterpret arbitrary shell fragments as build variables.

## Dependency and configuration semantics

* `deps` and `public_deps` are both direct build/link dependencies and both
  participate in transitive config and link propagation. The distinction is
  accepted for source compatibility but has no visibility or re-export
  difference in this MVP. For either edge kind, a consumer gets the
  dependency's exported `public_configs` and the dependency's own link
  closure; ordinary `configs` remain private. Traverse each target's `deps`
  list before its `public_deps` list, preserving list order, and de-duplicate
  resolved labels at first visit.
* `data_deps` are build-order-only dependencies. They cause the prerequisite
  target to be built, but contribute no compile flags, objects, archives, or
  libraries to the consumer. There is no runtime-dependency copy/staging
  behavior.
* `deps`/`public_deps` may name only `source_set` or `static_library` targets.
  `data_deps` may name any supported target. Referencing an unsupported target
  kind or an invalid dependency kind is an error at the dependency label.
* Expand each config's nested `configs` depth-first in declaration order,
  nested configs before the containing config's values. For a target, first
  apply its `configs` in declaration order, then its `public_configs` in
  declaration order. After those, traverse direct `deps` and then
  `public_deps` depth-first; at each visited dependency append its
  `public_configs` (each expanded by the same nested-config rule), then visit
  that dependency's `deps` followed by its `public_deps`. A dependency's
  ordinary `configs` are private and do not propagate. Append the target's
  directly declared flag values last. Within each flag category, concatenate
  values in this exact encounter order; preserve each declaration's list
  order, including duplicates. Do not override or de-duplicate flag values.
  A config node is applied at most once per target at its first encounter,
  including across nested and propagated config lists.
* Target dependency cycles, including cycles involving `data_deps`, and
  config-composition cycles are errors with a diagnostic identifying the
  cycle/path and source spans. Detect them before any output is written.

For an executable link, order linkable dependencies in deterministic
reverse-topological order: an edge points from a dependent to its dependency,
so a dependent archive appears before the archives it depends on. Concretely,
walk from the executable's `deps` then `public_deps`, depth-first in list
order; emit each visited target before recursing through its own `deps` then
`public_deps`, and de-duplicate by canonical resolved label at first visit.
This yields (for example) `libA.a libB.a` when the executable depends on A and
A depends on B. The executable's own objects come first; then each
`source_set` contributes its objects and each `static_library` contributes
its archive in that order. A static library's own archive contains only its
own objects; its dependency closure is linked by the final executable. Do not
repeat archives or attempt linker-group rescans. Dependency cycles are
rejected, so mutually dependent archives are unsupported.

The target's effective link settings and those of each link-closure target are
included in the final link. Collect them from the executable and then each
link-closure target in the same deterministic order, retaining the first
occurrence of each config node and preserving each target's direct flag order.
Emit all `ldflags` and `lib_dirs` before object/archive inputs, and all `libs`
after them. External library resolution remains the system linker's job.

Each C/C++ compile edge emits a compiler depfile beside its object at
`<OBJECT>.d`, using the compiler's GCC-compatible dependency output (for
example, `-MMD -MF <DEPFILE>`) and Ninja's `deps = gcc` support. This tracks
included headers so header edits rebuild affected objects without rerunning
Gnarl. Depfiles are ordinary compiler outputs, not `build.ninja.d`.

Resolved label identity is the normalized source-root-relative build-root
plus the declared name, with the fixed implicit MVP toolchain; its canonical
spelling is `//<BUILD_ROOT>:<NAME>` (or `//:<NAME>` for the source root).
Build-root normalization removes redundant separators and `.` components and
rejects escaping `..` components. Labels with the same target name in
different build roots are distinct; repeated references resolving to the
same canonical label are one node for cycle checks, config de-duplication,
dependency traversal, and collision reporting. The target kind and source
span do not create a separate identity.

## Regeneration and diagnostics

Generation supports both explicit invocation and automatic Ninja
regeneration. Running `gnarl gen <build-dir>` re-evaluates the source/build
files and rewrites the generated Ninja graph. The generated manifest has a
Ninja generator edge so `ninja -C <build-dir>` reruns Gnarl when tracked graph
inputs change. Tracked inputs include the root `.gnarl`, every evaluated
`BUILD.gn` and imported file, the generator executable/script, and relevant
configuration and options. Compiler depfiles separately track source/header
prerequisites for compile edges; header edits rebuild affected objects without
rerunning Gnarl unless they are also tracked graph inputs.

Unsupported target kinds, build-affecting variables, source extensions,
dependency types, path/output collisions, and graph cycles must be reported
during analysis/validation with source-aware diagnostics before generated
output is touched. Unsupported settings are errors rather than ignored values.
The writer consumes the validated plan and does not report expected errors.

## Human review

The following MVP decisions are recorded pending a separate human review.
Review status remains unresolved until a human approves the contract.

| Decision needing review | Recorded contract decision | Status |
| --- | --- | --- |
| Wave 1 implementation gate | Wave 1 implementation remains blocked until a separate human review approves this MVP contract. | Approved |
| CLI commands and source root | Implement `gnarl help` and `gnarl gen <build-dir>`; source root equals the invocation working directory. | Approved |
| `deps` versus `public_deps` | Equivalent build/link and transitive public-config behavior; no visibility distinction. | Approved |
| Source containment | Reject source files outside the canonical source root, including symlink escapes. | Approved |
| Regeneration and compiler dependencies | Support explicit `gnarl gen` and automatic Ninja regeneration when tracked inputs change; compiler depfiles rebuild objects for included-header changes. | Approved |
| Output layout and write guarantees | Use `build.ninja`, `out/` for Ninja fragments and compiler/linker artifacts, and reserved `gen/`; atomic publication and interrupted-write/crash consistency are out of scope. | Approved |
| Fixed host toolchain | Linux/POSIX, `clang`, `clang++`, and `ar` on `PATH`; no overrides or cross-compilation. | Approved |
