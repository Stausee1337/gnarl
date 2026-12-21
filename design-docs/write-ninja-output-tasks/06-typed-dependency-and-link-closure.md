# Task 6: Plan typed link and runtime dependency closure

## Objective

Produce correct, typed inputs for executable/shared-library links without treating every dependency as an archive.

## Scope

- Define propagation and ordering for `deps`, `public_deps`, and `data_deps`.
- Compute link closure for static libraries, source sets, executables, and shared libraries included by the MVP decision.
- Define runtime closure and `complete_static_lib` behavior, or diagnose unsupported cases.
- Carry `ldflags`, `lib_dirs`, and `libs` to the appropriate final link actions.

## Dependencies

- Task 1: Decide the Ninja-output MVP contract.
- Task 3: Preserve target identity and map artifact paths.
- Task 4: Resolve the supported dependency graph and diagnose cycles.
- Task 5: Compute effective configurations and compile flags.

## Concrete files/components

- `modules/gnarl/build_nodes.h` (`TargetNode::Type`, `CommonDeps`, `CommonFlags`, `BinaryVars`).
- New link/runtime closure analysis component and its entry in `Buildfile`.
- Target/output mapping from Task 3.
- Effective flag results from Task 5.

## Implementation notes

- The original proposal's “just repeat an archive” suggestion is not a general closure algorithm. Repetition may mask some static archive ordering cases but does not model source-set objects, shared-library boundaries, or runtime dependencies.
- A `source_set` contributes object files to a downstream link; a `static_library` contributes an archive. Represent these as distinct typed link inputs.
- Define link order explicitly and preserve it in output. Avoid deduplicating repeated archive occurrences unless the selected linker semantics justify it.
- The original suggestion to treat `deps` exactly like `public_deps` discards visibility/propagation distinctions. Honor the contract or reject unsupported distinctions visibly.
- Decide whether `data_deps` affect build ordering, runtime staging, or neither in the MVP; do not accidentally add them to link inputs.
- Specify whether static-library `ldflags`/`libs` propagate to final linkers, and how target-local link flags interact with dependencies.
- If shared libraries are deferred, reject them clearly. If included, define shared-library link boundaries, transitive runtime closure, and dependent runtime artifact behavior.
- Implement `complete_static_lib` only if its archive-flattening semantics are specified; otherwise emit a targeted unsupported-feature error when true.

## Acceptance criteria

- Link plans distinguish object contributions from archive inputs and preserve deterministic link order.
- Dependency-edge classes follow the approved rules and are not conflated.
- `ldflags`, `lib_dirs`, and `libs` arrive at the correct link action with documented propagation.
- Shared-library/runtime and `complete_static_lib` behavior is implemented as approved or rejected with clear diagnostics.
- Tests cover cyclic rejection (from Task 4), repeated archive ordering, source-set objects, and runtime/dependency boundaries.

