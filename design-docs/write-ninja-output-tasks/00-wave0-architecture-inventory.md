# Wave 0: Architecture inventory for Ninja output

**IMPORTANT:** This is an architecture inventory, not a design document for
agent implementation. It is based on an earlier roadmap and may not accurately
describe the current code. When in doubt about runtime behavior, follow the
approved MVP contract.

This inventory records the implementation surface and likely boundaries for
write-Ninja-output work. The MVP contract at `design-docs/mvp-contract.md` is
approved and binding for Wave 1. Task 1 records that approval; the remaining
numbered tasks describe implementation and acceptance work. This inventory
describes architecture and implementation boundaries, not an alternate
runtime contract.

## Current architecture and APIs

### Builder and graph resolution

`modules/gnarl/builder.h` exposes `Builder::initialize(Error*)` and
`Builder::resolve_node_tree(PathView, Error*)`. `initialize` loads and evaluates
the source-root `.gnarl` file into the current workspace globals, retaining the
parsed source file and AST in the `Builder`. `resolve_node_tree` loads the
requested root and walks its discovered build roots. `resolve_pointer` resolves
a `LabelPointer<T>` through `Workspace::get_or_load_build_root`, checks the
referenced node exists and has the expected config/target kind, then stores a
raw node pointer in the label pointer.

The pass resolves target `data_deps`, `deps`, `public_deps`, dependent configs,
ordinary configs, generated-file `walk_deps`, and config-to-config references.
It does **not** expose resolved targets, construct a target graph, detect cycles,
sort traversal, compute effective settings, or generate output. The work queue
tracks discovered roots, not visited nodes. Both root nodes and their labels are
stored in unordered maps, so current enumeration order is unspecified.

`Builder` owns only the `.gnarl` source/AST and its traversal containers; it does
not own build roots or nodes. There is no public target collection API. The
proposal that a writer can obtain `vector<const TargetNode*>` from the Builder
is therefore aspirational, not an existing API.

### Build roots, nodes, and identity

`BuildRoot` (`build_root.h`) owns an `EvaluatedSourceFile`, a source-root path,
and an unordered map of `unique_ptr<DependencyNode>`. It provides `path()`,
`nodes()`, `get_node()`, and `add_node()`. `Workspace` owns build roots in its
path-keyed cache; roots are not erased during the workspace lifetime.

`DependencyNode` exposes only its label and declaration `Span`, plus typed
`as_config_node()` / `as_target_node()` queries. `TargetNode` has a target kind
and parsed target fields; `ConfigNode` has common flags, nested configs, and
visibility. `CommonDeps`, `DependentConfigs`, and config references retain their
declaration order in `UniqueLabelList`, whose entries carry a source `Label`
and, after resolution, a raw pointer.

No node stores a direct declaring-root path, normalized target identity, or
toolchain identity. Labels are unique only within one `BuildRoot`; the same
label in different roots is not globally unique. A node's `Span::file()` points
at its `SourceFile`, whose `path()` can help recover declaration context while
that source file remains alive, but this is not an explicit node identity API.

Fields already parsed include many more GN-like variables than the MVP
contract supports. In particular, `TargetNode::Type` includes actions, copy,
generated-file, groups, loadable modules, shared libraries, and the four MVP
types. Presence in the enum or parsed structs does not mean a writer supports
that target or field.

### Workspace, source files, paths, and CLI

`Workspace` has one `source_dir` option, globals, and caches for build roots and
imported source files. A `Context` installs the workspace in a process-global
slot; `Workspace::current()` is used by path normalization and evaluation.
Workspace lifetime must enclose Builder resolution, any graph analysis, and
generation that uses resolved node pointers.

`Path` / `PathView` (`path_io.h`) provide component parsing, source-root (`//`)
and filesystem-root (`/`) recognition, normalization, parent/file access, and
composition. `resolve_unique(path, currdir)` resolves relative paths against a
provided source/build-file directory and represents source-root paths using
`//`. `normalize` consults the active workspace. `pathexists` is an existence
probe only. There are no root-build/out/gen path types, safe output-path
containment checks, artifact collision checks, filesystem directory creation
utilities, or Ninja/shell escaping APIs.

`Span` retains a `SourceFile` pointer and `SourceFile::path()` supplies the
source file path. Relative source/config fields therefore have enough
declaration provenance available indirectly, but no centralized helper
currently resolves those strings. `builtin_rebase_path` implements path
rebasing locally in `functions.cc`; it is not an output writer utility.

`gnarl.cc` currently has no CLI: `main()` uses the current directory as the
source root, creates a workspace, calls `Builder::initialize`, resolves `//`,
prints errors, and returns success/failure. It does not create a build directory
or invoke generation. `modules/basic/getopts.h` offers a reusable option parser
with aliases, required/repeatable options, free arguments, and structured parse
errors; it has no gnarl-specific command/subcommand implementation.

### Build description versus runtime generator

`Buildfile` feeds the checked-in Python generator in `build/gen.py`; it describes
how to compile Gnarl itself (`basic`, `gnarl_lib`, `gnarl`, and `tests`). Runtime
Ninja output must be implemented in Gnarl's C++ code and is separate from this
Python build-file generator. Adding a new C++ runtime component requires adding
its `.cc` file to `gnarl_lib` in `Buildfile`.

`build/gen.py` evaluates this repository's Python-like Buildfile, builds a
limited internal target graph, and writes the repository's `build.ninja` plus
its dependency file from `build/linux.ninja.tmpl`. It already contains its own
compiler/archive/link command generation, command-line flags, and regeneration
rule. Do not treat those facilities or its generated output as the runtime
writer API. Existing test sources are registered in the `tests` executable in
`Buildfile`; the write-output tasks also call for fixture-level Ninja and real
build checks.

## Wave 1 task map

Paths below are the likely implementation surface from the task breakdown;
new component filenames and public data-transfer interfaces still need to be
chosen. “Wave 1” here means the implementation tasks following this inventory,
not a change to their specified dependencies.

| Task | Likely files/components | Existing gap and boundary |
| --- | --- | --- |
| 1. MVP contract | `design-docs/mvp-contract.md` | Approved. Its target/variable matrix, path rules, dependency behavior, regeneration policy, and output topology bind downstream implementation. |
| 2. CLI and output roots | `modules/gnarl/gnarl.cc`; `modules/gnarl/workspace.h/.cc`; possibly `modules/basic/getopts.h/.cc`; output-path utilities | Implement the exact command and root contract. `Workspace::Options` presently carries only `source_dir`; CLI parsing and runtime generation do not exist. Graph validation precedes output writes; filesystem write-failure guarantees are out of scope. |
| 3. Target identity and output mapping | `builder.h/.cc`; `build_nodes.h/.cc`; `build_root.h`; `path_io.h/.cc`; new mapping component; `Buildfile` | Use the contract's normalized build-root/name identity under its fixed implicit toolchain, enumerate targets, and map sources and generated artifacts to the specified `root_out_dir` layout. Root ownership is in Workspace, not Builder. |
| 4. Graph resolution and cycle diagnostics | `builder.h/.cc`; `build_nodes.h`; `error.h/.cc`; new graph-analysis component; `Buildfile` | Pointer resolution exists, graph visitation/cycle traces and deterministic walk do not. Keep typed edge kinds instead of conflating all pointer lists. |
| 5. Effective configs and compile flags | `build_nodes.h/.cc`; resolved graph API; `path_io.h/.cc`; new analysis component; `Buildfile` | Parsed flag/config fields exist, but expansion, precedence, propagation, source-language selection, and path handling remain to be implemented exactly as specified in the contract. |
| 6. Typed link/runtime closure | `build_nodes.h`; target identity and graph/config results; new closure component; `Buildfile` | Dependencies are typed lists, but no link-plan abstraction exists. Implement the specified source-set object/archive ordering, equivalent `deps`/`public_deps` propagation, and build-order-only `data_deps`; reject unsupported targets and variables. |
| 7. Ninja writer and tools | new writer/tool files; `modules/gnarl/gnarl.cc`; possibly `modules/basic/format.*`; `Buildfile` | No runtime manifest/command writer exists. The approved topology is a top-level `build.ninja` plus fragments in `root_out_dir`; expected errors are validation errors, while filesystem errors are outside the contract. |
| 8. Regeneration/incrementality | writer/tool components; `gnarl.cc`; `workspace.h/.cc`; `source_file.h/.cc`; fixtures | Workspace caches evaluated roots/imports, but there is no complete input-dependency inventory or runtime regeneration command. Implement the specified automatic generator edge and separate compiler depfiles. Stale generated Ninja data is retained; unchanged-output mtime preservation is out of MVP. |
| 9. Fixtures and negative validation | `tests/`; `Buildfile`; fixture build descriptions; runtime output | Existing C++ test executable is registered, but runtime-generation unit/integration, Ninja dry-run/real-build, and negative-contract cases are not established by this architecture. |
| 10. Human acceptance | project review record | Human sign-off on the delivered implementation is not an implementation API and must not be inferred from automated test success; it is separate from the approved contract gate. |

## Ownership and lifetime constraints

- `Workspace` owns each `BuildRoot`; each root owns each node through
  `unique_ptr`. Resolved `LabelPointer`s contain non-owning raw pointers into
  those root-owned nodes. They remain valid only while the same Workspace and
  root cache remain alive.
- Build-root `EvaluatedSourceFile` owns the build file, scope, and AST. A node's
  `Span` refers to its source file, so retaining nodes past the workspace/root
  lifetime also invalidates source provenance.
- `Builder` is held as `optional<Builder>` in `run_gnarl`; it must remain alive
  while its resolution state is needed, but it does not extend node/root
  lifetime. Any API returning node pointers should document that its results
  are borrowed and bounded by the Workspace context.
- The current `Workspace::Context` is process-global and non-nesting. Keep
  path normalization, source loading, graph analysis, and writing within that
  context unless the context model is intentionally redesigned.
- If an analysis result needs to outlive or cross the workspace boundary, store
  owned stable identities/values rather than bare node pointers. No such
  detachment is presently implemented.
- `PathView`, `Span`, source-file paths, and label pointers are non-owning views
  or references in common APIs; retain owning `Path`/source/root objects where
  results survive the immediate call.

## Dependency edges and implementation order

The task docs define these prerequisite edges:

```text
1 -> 2 -> 3 -> 4 -> 5 -> 6 -> 7 -> 8 -> 9 -> 10
       \         \       \       \       \       ^
        \         \       \       \       +-------+
         +-------->3       +------>5
1 also precedes 3, 4, 5, 6, 7, 8, 9, and 10
2 also precedes 7 and 8
3 also precedes 5, 6, 7, and 9
4 also precedes 9
5 and 6 also precede 9
7 also precedes 9
8 also precedes 9
```

In explicit dependency sets: Task 1 has none; Task 2 depends on 1; Task 3 on
1 and 2; Task 4 on 1 and 3; Task 5 on 1, 3, and 4; Task 6 on 1, 3, 4, and 5;
Task 7 on 1, 2, 3, 5, and 6; Task 8 on 1, 2, and 7; Task 9 on 1, 4, 5, 6,
7, and 8; Task 10 on 1 and 9.

This sequence gives the generator an intended handoff chain:

```text
CLI/root config -> target identity/artifact map -> resolved graph
  -> effective compile settings -> typed link plan -> Ninja writer
  -> regeneration metadata -> fixtures and acceptance
```

The contract defines semantic traversals for `deps`, `public_deps`, and
`data_deps`; the Builder's current pointer-resolution order does not establish
their runtime semantics. Implement contract-specified order in deterministic
analysis rather than relying on current unordered root/node enumeration.

## Overlap and conflict risks

1. **Builder versus graph-analysis ownership (Tasks 3/4).** Task 3 asks for a
   Builder target collection API, and Task 4 assigns cycle validation to
   Builder, as required by the contract. The present code has no cycle check.
   The remaining implementation boundary is how Builder exposes resolved
   targets to graph traversal without conflating enumeration with validation.
2. **Node identity versus declaration path (Tasks 3/5).** Both tasks may touch
   `build_nodes.h/.cc`, while Task 3 also touches `BuildRoot`. Decide whether
   identity lives on nodes or in an external record before either adds fields.
   `Span::file()->path()` is available provenance, but the explicit context
   field/API in the task remains missing.
3. **Root handling and output mapping (Tasks 2/3).** Task 2 introduces source,
   build, output, and generated-file roots; Task 3 consumes them for
   deterministic artifact paths. Define one root/config type and normalization
   convention before parallel implementation to avoid duplicate path models.
4. **Path rebasing and flags (Tasks 3/5/7).** Task 3 maps source/input paths;
   Task 5 rebases config include paths; Task 7 escapes output and command
   strings. Reuse shared path resolution, but keep Ninja syntax escaping and
   POSIX shell quoting separate. Existing `builtin_rebase_path` is scoped to
   expression evaluation and should not be casually reused as a writer encoder.
5. **Analysis result interfaces (Tasks 4–7).** The writer depends on stable
   results from graph, flags, and link analysis. Agree value/result structures
   and error boundaries before implementing each component; do not make the
   writer re-resolve labels or independently recalculate flags/link closure.
6. **Buildfile contention (Tasks 3–9).** Every new C++ component and test
   source may require a `Buildfile` edit. Batch or coordinate these changes;
   `build/gen.py` derives Ninja sources from that file, so a missing entry
   silently omits a new component from the normal build.
7. **CLI/writer publication overlap (Tasks 2/7/8).** The CLI establishes root
   and error behavior; the writer and regeneration work open/write manifests.
   The contract fixes the topology and requires validation before writes, but
   does not promise atomic replacement or interrupted-write consistency.
   Assign directory creation and manifest-write ownership without adding
   stronger publication guarantees.
8. **MVP status and topology (Tasks 1/2/3/7).** The MVP contract is approved
   and binding. It selects a top-level
   `build.ninja`, per-target fragments under `root_out_dir`, a closed target
   and variable schema, and rejects `shared_library`. These choices are
   resolved; the older proposal is not an alternate source of semantics.
9. **Compile-flag ordering and propagation (Tasks 4/5).** The contract fixes
   target config order, nested-config expansion, dependency propagation,
   config de-duplication, and direct flag ordering. Implement those rules
   exactly; do not retain the older ordering proposal.
10. **Archive/link order and dependency semantics (Tasks 4/6).** The contract
   fixes `deps`/`public_deps` equivalence, `data_deps` build-order-only
   behavior, source-set object inputs, archive order, and link-flag
   propagation. These are resolved and should not remain open questions.
11. **Regeneration, depfiles, and publication (Tasks 2/7/8).** The contract
   requires explicit and automatic regeneration, lists tracked graph inputs,
   and defines compiler depfiles separately. Validation precedes output
   writes; atomic publication and interrupted-write consistency are out of
   scope. Stale generated Ninja data is retained, while unchanged-output
   mtime preservation/no-op optimization is out of MVP.
12. **Output collisions and containment (Tasks 2/3/7).** The contract defines
   canonical source-root containment for sources, exact generated paths, and
   detection of duplicate generated paths, file/directory prefix conflicts,
   and source-to-object collisions. A build directory overlapping the source
   root is prohibited, so generated output cannot overlap source/build
   descriptions through that layout.
13. **CLI and write ownership (Tasks 2/7/8).** The contract fixes commands,
   root derivation, usage-error status, the manifest topology, and the
   validation-before-write boundary. Directory-creation and writer API
   ownership remain implementation choices; do not promise atomic
   publication or filesystem-error handling beyond the contract.
14. **Testing and acceptance (Tasks 9/10).** A successful C++ unit build does
   not prove generated Ninja validity or a real fixture build. Keep generation
   tests, `ninja -n`, real fixture execution, and human acceptance as distinct
   evidence; Task 10 cannot be auto-completed by tests.
