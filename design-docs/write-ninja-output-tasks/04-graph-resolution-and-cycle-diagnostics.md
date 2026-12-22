# Task 4: Resolve the supported dependency graph and diagnose cycles

## Objective

Build a well-defined graph of target/config relationships, detect cycles, and produce actionable diagnostics before flag collection or link planning.

## Scope

- Traverse resolved target and config dependencies using node identity from Task 3.
- Detect target and config cycles with a full path/label trace.
- Enforce the approved edge kinds: `deps`/`public_deps` may reference only
  `source_set` or `static_library`; `data_deps` may reference any supported
  target kind.
- Make traversal deterministic independent of unordered-map iteration order.

## Dependencies

- Task 1: Use the approved Ninja-output MVP contract.
- Task 3: Preserve target identity and map artifact paths.

## Concrete files/components

- `modules/gnarl/builder.h` and `modules/gnarl/builder.cc` (`resolve_node_tree`, pointer resolution).
- `modules/gnarl/build_nodes.h` (`CommonDeps`, `DependentConfigs`, node identity).
- New graph-resolution/analysis component and its entry in `Buildfile`.
- `modules/gnarl/error.h` and `modules/gnarl/error.cc` for diagnostics.

## Implementation notes

- `Builder::resolve_node_tree` resolves pointers across build roots but does not by itself establish that the dependency graph is acyclic.
- Use explicit visitation state (unseen/visiting/complete) per stable node identity. A back-edge must fail with a cycle chain and relevant source spans; do not recurse indefinitely or silently truncate.
- Keep dependency-edge classes distinct during analysis. `deps` and
  `public_deps` have equivalent build/link and config-propagation behavior;
  `data_deps` are build-order-only and do not contribute flags or link inputs.
- Resolve config dependencies separately or as typed edges so config recursion cannot evade cycle checks.
- Stable ordering is important for repeatable diagnostics and Ninja output; do not rely on `unordered_map` iteration.
- Detect target cycles (including `data_deps`) and config-composition cycles
  during analysis/validation, before output is written. This validation belongs
  inside `Builder`.
- Targets not supported in the MVP contract are caught here and produce "unsupported" errors.
- It is sufficient to stop after the first detected cycle, provided its
  diagnostic identifies the cycle/path and relevant source spans.
- Target labels and available source spans are sufficient for
  cross-build-root diagnostics.
- Config-composition cycles are errors with a cycle/path diagnostic and source
  spans; do not silently truncate recursive expansion.
- The target dependency walker visits a target's `deps` before its
  `public_deps`, preserving each list's order.
- Express the necessary states and relationships in the existing dependency
  graph or an analysis representation.

## Acceptance criteria

- Acyclic graphs resolve deterministically.
- Target and config cycles produce an error containing the cycle chain.
- Unsupported edges fail with a diagnostic that identifies the declaring target and edge kind.
- Repeated runs over the same graph produce the same traversal order and diagnostics.

