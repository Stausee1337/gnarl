# Task 3: Preserve target identity and map artifact paths

## Objective

Make every resolved target unambiguously identifiable and assign deterministic, collision-free paths to all of its generated artifacts.

## Scope

- Use the contract's resolved-label identity: normalized source-root-relative
  build root plus declared name under the fixed implicit MVP toolchain. Store
  it on nodes or in an equivalent stable identity record.
- Expose a supported Builder target-collection API for the generator.
- Resolve accepted source and path-valued settings using the contract's Gnarl
  path semantics; `inputs` and other unsupported variables are not output
  inputs.
- Compute output, object, and archive paths without basename collisions.

## Dependencies

- Task 1: Use the approved Ninja-output MVP contract.
- Task 2: Implement the CLI and output-root contract.

## Concrete files/components

- `modules/gnarl/builder.h` and `modules/gnarl/builder.cc` (resolved-node collection/API).
- `modules/gnarl/build_nodes.h` and `modules/gnarl/build_nodes.cc` (`DependencyNode`, `TargetNode`, `ConfigNode` identity).
- `modules/gnarl/build_root.h` (`BuildRoot::path()` and node ownership).
- `modules/gnarl/path_io.h` and `modules/gnarl/path_io.cc`.
- The new target/output path-mapping component and its build entry in `Buildfile`.

## Implementation notes

- The original design assumes `Builder` can provide a vector of `TargetNode*`; no such collection API currently exists. Add one with an explicit lifetime/ownership contract rather than reaching into private roots or caching dangling pointers.
- A resolved label defines node identity: normalized source-root-relative
  build root plus declared name and the fixed implicit MVP toolchain. The
  canonical label spelling is `//<BUILD_ROOT>:<NAME>` (or `//:<NAME>`).
- Current `DependencyNode`s do not store their own fully qualified labels, but
  only their own name component. Store the canonical label or an equivalent
  stable identity record.
- Resolve accepted `sources`, `include_dirs`, and `lib_dirs` using the
  contract's Gnarl path semantics. Do not treat them as build-root-relative by
  default; `inputs` is outside the closed declaration schema.
- Require each `sources` path to resolve to an existing regular file whose
  canonical host path is inside the canonical source root; reject symlink
  escapes, including for header entries.
- Follow the exact object path `root_out_dir/<FILE_PATH>/<TARGET>.<FILE_NAME>.o`.
  The source-relative path distinguishes same-basename sources, and the
  target name distinguishes ordinary multi-target reuse. If distinct target
  identities map to the same output path, reject the collision instead of
  changing the contract's path layout.
- Put `build.ninja` in `root_build_dir`; put per-target fragments and
  compiler/linker artifacts under `root_out_dir`, following the exact paths
  in the MVP contract: fragments are
  `root_out_dir/<BUILD_ROOT>/<TARGET>.ninja`; archives are
  `root_out_dir/<BUILD_ROOT>/lib<TARGET>.a` and executables are
  `root_out_dir/<BUILD_ROOT>/<TARGET>`. Omit an empty build-root component.
  Reserve `root_gen_dir` for future generated files; supported MVP targets do
  not write there.
- Reject unsupported output-name/extension overrides, and report all output
  collisions before touching generated output.
- The values are obtained from the `BuildConfig` struct defined in Task 2.

## Acceptance criteria

- The writer can enumerate all resolved supported targets through a documented API.
- Each target/config has enough identity to distinguish declaring root and toolchain.
- Different target names compiling the same source map to distinct object
  outputs; any collision in the exact contract layout is rejected.
- Distinct same-basename source files map to distinct object outputs.
- All mapped paths are deterministic, rooted as specified, and collision-checked.
