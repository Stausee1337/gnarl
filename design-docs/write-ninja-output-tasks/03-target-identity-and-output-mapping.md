# Task 3: Preserve target identity and map artifact paths

## Objective

Make every resolved target unambiguously identifiable and assign deterministic, collision-free paths to all of its generated artifacts.

## Scope

- Retain the declaring build root and toolchain identity on target/config nodes, or in an equivalent stable identity record.
- Expose a supported Builder target-collection API for the generator.
- Resolve source and flag paths against their declaring build file according to the contract.
- Compute output, object, archive, and fragment paths without basename collisions.

## Dependencies

- Task 1: Decide the Ninja-output MVP contract.
- Task 2: Define the CLI and output-root contract.

## Concrete files/components

- `modules/gnarl/builder.h` and `modules/gnarl/builder.cc` (resolved-node collection/API).
- `modules/gnarl/build_nodes.h` and `modules/gnarl/build_nodes.cc` (`DependencyNode`, `TargetNode`, `ConfigNode` identity).
- `modules/gnarl/build_root.h` (`BuildRoot::path()` and node ownership).
- `modules/gnarl/path_io.h` and `modules/gnarl/path_io.cc`.
- The new target/output path-mapping component and its build entry in `Buildfile`.

## Implementation notes

- The original design assumes `Builder` can provide a vector of `TargetNode*`; no such collection API currently exists. Add one with an explicit lifetime/ownership contract rather than reaching into private roots or caching dangling pointers.
- Nodes currently expose labels/spans but not declaring-root or toolchain identity. Labels alone are insufficient when the same label can occur in different build roots or toolchains.
- Resolve source, input, include, library-directory, and other path-valued fields using the contract's base directory; do not pass unresolved strings through as if they were build-root-relative.
- A source-only or basename-only object naming scheme collides when distinct targets compile the same source, or when source files have identical basenames. Include stable target identity and source-relative identity in object paths.
- Keep Ninja metadata paths separate from compiler outputs. Do not put fragment files beside outputs unless Task 1 explicitly approves that topology.
- Output-name/extension overrides must not create path traversal or accidental collisions; report collisions before writing.

## Acceptance criteria

- The writer can enumerate all resolved supported targets through a documented API.
- Each target/config has enough identity to distinguish declaring root and toolchain.
- The same source used by two targets maps to distinct object outputs.
- Distinct same-basename source files map to distinct object outputs.
- All mapped paths are deterministic, rooted as specified, and collision-checked.
