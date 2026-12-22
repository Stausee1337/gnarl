# Task 6: Plan typed link and runtime dependency closure

## Objective

Produce correct, typed inputs for executable links without treating every dependency as an archive.

## Scope

- Define propagation and ordering for `deps`, `public_deps`, and `data_deps`.
- Compute link closure for the supported `source_set`, `static_library`, and
  `executable` target kinds.
- Treat unsupported target kinds and `complete_static_lib` as validation
  errors under the contract's closed schema; there is no runtime staging.
- Carry `ldflags`, `lib_dirs`, and `libs` to the appropriate final link actions.

## Dependencies

- Task 1: Use the approved Ninja-output MVP contract.
- Task 3: Preserve target identity and map artifact paths.
- Task 4: Resolve the supported dependency graph and diagnose cycles.
- Task 5: Compute effective configurations and compile flags.

## Concrete files/components

- `modules/gnarl/build_nodes.h` (`TargetNode::Type`, `CommonDeps`, `CommonFlags`, `BinaryVars`).
- New link/runtime closure analysis component and its entry in `Buildfile`.
- Target/output mapping from Task 3.
- Effective flag results from Task 5.

## Implementation notes

- Do not repeat archives or attempt linker-group rescans. The contract defines
  a deterministic depth-first link order and rejects dependency cycles.
- A `source_set` contributes object files to a downstream link; a `static_library` contributes an archive. Represent these as distinct typed link inputs.
- Traverse `deps` before `public_deps`, preserving list order and
  de-duplicating canonical labels at first visit. The edge kinds have
  equivalent link/config propagation semantics in this MVP.
- `data_deps` are build-order-only: they do not contribute compile flags,
  objects, archives, or libraries, and there is no runtime staging.
- Include link settings from the executable and each link-closure target in
  that same deterministic order. Emit `ldflags` and `lib_dirs` before
  object/archive inputs, and `libs` after them.
- `shared_library`, other unsupported target kinds, and `complete_static_lib`
  are rejected by validation; do not create shared-library or runtime closure
  behavior.

## Acceptance criteria

- Link plans distinguish object contributions from archive inputs and preserve deterministic link order.
- Dependency-edge classes follow the approved rules and are not conflated.
- `ldflags`, `lib_dirs`, and `libs` arrive at the final executable link in the
  documented order and propagation.
- Unsupported shared-library/runtime targets and `complete_static_lib` are
  rejected with source-aware diagnostics.
- Tests cover cyclic rejection (from Task 4), the specified archive order,
  source-set objects, and `data_deps` build-order-only behavior.

