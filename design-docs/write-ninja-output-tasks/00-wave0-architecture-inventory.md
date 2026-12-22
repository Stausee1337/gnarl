# Wave 0: Architecture inventory for Ninja output

**IMPORTANT:** This is not a design document for agent implementation. It is an
architecture inventory based on a previous version of the roadmap. It is not
accurate, but provides good overview over the architecture. When in doubt check
the MVP contract or the specific task in question.

This inventory records the current implementation surface and likely boundaries for
the proposed write-Ninja-output work. The MVP contract is **approved**: Task 1
is a specification gate, and its approval status is contradicted by wording in the
task breakdown. The numbered task documents and
`design-docs/mvp-contract.md` are inputs to that decision, not an approved runtime
contract. This is an implementation handoff describing existing code, gaps, and
coordination risks; it does not resolve those decisions or define a second contract.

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
| 1. MVP contract | `design-docs/mvp-contract.md` | Approval is outstanding. Resolve the scope and contradictions before downstream tasks treat any target matrix, path rule, dependency behavior, or regeneration policy as binding. |
| 2. CLI and output roots | `modules/gnarl/gnarl.cc`; `modules/gnarl/workspace.h/.cc`; possibly `modules/basic/getopts.h/.cc`; output-path utilities | Add command parsing and explicit root values. `Workspace::Options` presently carries only `source_dir`; help/usage, generation, and failure-safe publication do not exist. |
| 3. Target identity and output mapping | `builder.h/.cc`; `build_nodes.h/.cc`; `build_root.h`; `path_io.h/.cc`; new mapping component; `Buildfile` | Establish stable target/config identity and a Builder enumeration contract, then map declaration-relative inputs and collision-free artifacts. Root ownership is in Workspace, not Builder. Mapping also needs explicit containment/traversal policy, not only collision checks. |
| 4. Graph resolution and cycle diagnostics | `builder.h/.cc`; `build_nodes.h`; `error.h/.cc`; new graph-analysis component; `Buildfile` | Pointer resolution exists, graph visitation/cycle traces and deterministic walk do not. Keep typed edge kinds instead of conflating all pointer lists. |
| 5. Effective configs and compile flags | `build_nodes.h/.cc`; resolved graph API; `path_io.h/.cc`; new analysis component; `Buildfile` | Parsed flag/config fields exist, but no expansion, precedence, inheritance, source-language selection, or path rebasing for output. The task gives an ordering proposal, but approval and how `deps`/`public_deps` carry config values still need reconciliation. |
| 6. Typed link/runtime closure | `build_nodes.h`; target identity and graph/config results; new closure component; `Buildfile` | Dependencies are typed lists, but no link-plan abstraction exists. Distinguish source-set object contributions, static archives, shared/runtime boundaries, and unsupported cases. Archive repetition/order and `public_deps` propagation are unresolved across the proposal and task notes. |
| 7. Ninja writer and tools | new writer/tool files; `modules/gnarl/gnarl.cc`; possibly `modules/basic/format.*`; `Buildfile` | No runtime manifest/command writer exists. Writer should consume prepared roots, mapped artifacts, compile settings, and typed link plans instead of resolving semantics itself. Manifest publication/topology and compile depfile handling must be coordinated with CLI and regeneration work. |
| 8. Regeneration/incrementality | writer/tool components; `gnarl.cc`; `workspace.h/.cc`; `source_file.h/.cc`; fixtures | Workspace caches evaluated roots/imports, but there is no complete input-dependency inventory or runtime regeneration command. `.gnarl` ownership currently sits in Builder. Automatic regeneration, compiler depfiles, stale-output policy, and safe failed-regeneration publication are distinct decisions. |
| 9. Fixtures and negative validation | `tests/`; `Buildfile`; fixture build descriptions; runtime output | Existing C++ test executable is registered, but runtime-generation unit/integration, Ninja dry-run/real-build, and negative-contract cases are not established by this architecture. |
| 10. Human acceptance | project review record | Human sign-off is not an implementation API and must not be inferred from automated test success. |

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

The task-4 graph walk proposes target `deps`, then `public_deps`, retaining
separate edge classes. The current Builder instead resolves `data_deps` first,
then `deps`, then `public_deps`, and does not promise deterministic root/node
order. This is a resolution-enumeration difference, not evidence that the two
edge classes have the same build semantics. Task 1 approval is needed before
this proposed walk order is treated as behavior.

## Overlap and conflict risks

1. **Builder versus graph-analysis ownership (Tasks 3/4).** Task 3 asks for a
   Builder target collection API; Task 4 identifies Builder pointer resolution
   but also calls for a new graph component and says Builder owns final cycle
   checking. The present code has no cycle check. Assign resolution/enumeration
   versus graph traversal responsibilities explicitly; avoid concurrent edits
   to `builder.h/.cc` or duplicate graph state.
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
   Define who owns directory creation, staging/atomic replacement, regeneration
   arguments, and exit diagnostics to avoid conflicting partial-output policies.
8. **MVP status and topology (Tasks 1/2/3/7).** The draft
   `mvp-contract.md` and original `write-ninja-output.md` are not approved
   contracts. The original proposal mentions `shared_library`, per-target
   Ninja files beside targets, and broad GN variables; the draft narrows
   target/variable scope and sketches a build-root plus `out`/`gen` topology.
   Task 1 calls for human approval, while its implementation note says all
   tasks are already human approved and implementation may proceed. Resolve
   this status contradiction. The draft's per-target `.ninja` wording and
   Task 7's root-manifest/fragment language also leave include ownership and
   metadata topology unsettled; do not infer a choice from this inventory.
9. **Compile-flag ordering and propagation (Tasks 4/5).** Task 5 proposes
   target-local flags, then target `configs`, target `public_configs`, then
   public configs forwarded from dependencies in `deps` order. Its notes also
   say `public_configs` on a `public_deps` dependency reach direct dependents.
   The roles/order of `deps` versus `public_deps`, recursive forwarding,
   config de-duplication, and interactions with dependency traversal are not
   fully aligned. Preserve declared flag order (do not sort); obtain one
   approved precedence/propagation rule before implementing or testing it.
10. **Archive/link order and `public_deps` (Tasks 4/6).** Task 6 rejects
   treating every dependency alike, requires source-set objects and archives
   to remain distinct, and warns against deduplicating repeated archive
   occurrences. It does not settle exact left-to-right archive ordering,
   repeated-archive policy, how `deps` and `public_deps` propagate link
   inputs, or the relationship between the task-4 `deps`-then-`public_deps`
   walk and link order. Agree semantics with config propagation before
   coding; a deterministic traversal alone does not determine a correct link
   line.
11. **Regeneration versus depfiles and publication (Tasks 2/7/8).** The draft
   says explicit runs rewrite the build directory, while Task 8 asks Ninja
   to automatically regenerate on changes to loaded `.gn`/`.gni` files,
   leaves stale metadata accepted, and says not to clear the directory.
   Task 2/7 also require failures not to publish a misleading partial
   manifest. Decide generator-input tracking and failed-regeneration
   publication together, but keep them distinct from compiler depfiles:
   `cc`/`cxx` depfiles track source/include dependencies of compile edges,
   whereas a generator depfile or equivalent tracks build descriptions and
   options that invalidate the manifest. Do not treat either as the other's
   implementation.
12. **Output collisions and containment (Tasks 2/3/7).** Task 3 requires
   collision-free deterministic artifacts, including same-source reuse and
   same-basename sources, but does not define the collision key or policy for
   target-name/output-name conflicts. It also mentions traversal prevention
   for overrides without defining the permitted root. Root normalization,
   symlink/`..` containment, source-versus-output overlap, and collision
   diagnostics need coordinated decisions before paths are written; lexical
   normalization alone may not establish filesystem containment.
13. **CLI help and publication ownership (Tasks 2/7/8).** Task 2 introduces
   `help`, `gen <build-dir>`, `--help`/`-h`, invalid-command diagnostics,
   root validation, and partial-failure behavior, but current `main()` has
   none of these. Coordinate who owns staging/atomic replacement, directory
   creation, manifest plus fragment publication, regeneration invocation,
   and stable exit diagnostics. Keep help/usage parsing independent from
   writing outputs; one component should own publication policy so CLI,
   writer, and regeneration code cannot leave inconsistent partial output.
14. **Testing and acceptance (Tasks 9/10).** A successful C++ unit build does
   not prove generated Ninja validity or a real fixture build. Keep generation
   tests, `ninja -n`, real fixture execution, and human acceptance as distinct
   evidence; Task 10 cannot be auto-completed by tests.
