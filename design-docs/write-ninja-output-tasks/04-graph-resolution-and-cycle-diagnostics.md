# Task 4: Resolve the supported dependency graph and diagnose cycles

## Objective

Build a well-defined graph of target/config relationships, detect cycles, and produce actionable diagnostics before flag collection or link planning.

## Scope

- Traverse resolved target and config dependencies using node identity from Task 3.
- Detect target and config cycles with a full path/label trace.
- Define handling for missing, unsupported, or invalid dependency edges.
- Make traversal deterministic independent of unordered-map iteration order.

## Dependencies

- Task 1: Decide the Ninja-output MVP contract.
- Task 3: Preserve target identity and map artifact paths.

## Concrete files/components

- `modules/gnarl/builder.h` and `modules/gnarl/builder.cc` (`resolve_node_tree`, pointer resolution).
- `modules/gnarl/build_nodes.h` (`CommonDeps`, `DependentConfigs`, node identity).
- New graph-resolution/analysis component and its entry in `Buildfile`.
- `modules/gnarl/error.h` and `modules/gnarl/error.cc` for diagnostics.

## Implementation notes

- `Builder::resolve_node_tree` resolves pointers across build roots but does not by itself establish that the dependency graph is acyclic.
- Use explicit visitation state (unseen/visiting/complete) per stable node identity. A back-edge must fail with a cycle chain and relevant source spans; do not recurse indefinitely or silently truncate.
- Keep dependency-edge classes distinct during analysis. Do not collapse `deps`, `public_deps`, and `data_deps` until their semantics are specified by Task 1.
- Resolve config dependencies separately or as typed edges so config recursion cannot evade cycle checks.
- Stable ordering is important for repeatable diagnostics and Ninja output; do not rely on `unordered_map` iteration.
- The existing Builder resolution pass owns final cycle checking.
- Targets not supported in the MVP contract are caught here and produce "unsupported" errors.
- Clycle checking fails after the first cycle is encountered.
- Target labels and, if avialable source spans, are for now sufficient for cross-build-root diagnostics.
- Config cycles are not supported.
- The dependecy walker walks a targets `deps` first, then continues with its `public_deps`.
- Express the neccessary states and relationships within the existing `DependecyNode`s graph.

## Acceptance criteria

- Acyclic graphs resolve deterministically.
- Target and config cycles produce an error containing the cycle chain.
- Unsupported edges fail with a diagnostic that identifies the declaring target and edge kind.
- Repeated runs over the same graph produce the same traversal order and diagnostics.

