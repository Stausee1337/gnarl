# Task 5: Compute effective configurations and compile flags

## Objective

Derive deterministic per-target, per-source compile settings from target and config declarations using the approved propagation and ordering rules.

## Scope

- Define and implement config expansion, ordering, de-duplication, and propagation.
- Combine target flags with config flags and select C versus C++ flags by source extension.
- Resolve include paths and other path-valued flags from their declaration context.
- Separate compile settings from link settings.

## Dependencies

- Task 1: Use the approved Ninja-output MVP contract.
- Task 3: Preserve target identity and map artifact paths.
- Task 4: Resolve the supported dependency graph and diagnose cycles.

## Concrete files/components

- `modules/gnarl/build_nodes.h` and `modules/gnarl/build_nodes.cc` (`CommonFlags`, config references).
- `modules/gnarl/builder.cc` (resolved config references).
- New effective-config/flag analysis component and its entry in `Buildfile`.
- `modules/gnarl/path_io.h` and `modules/gnarl/path_io.cc` for path resolution.

## Implementation notes

- Calculate effective settings after label resolution using the exact expansion,
  order, and de-duplication rules in the approved contract. `all_dependent_configs`
  is not in the closed schema and must be rejected when assigned.
- Preserve declaration order wherever flags are order-sensitive. Do not sort flag vectors merely to make output deterministic.
- Keep `cflags`, `cflags_c`, and `cflags_cc` distinct until choosing the compile tool/source language. Do not apply C++-only flags to C sources.
- Resolve relative `include_dirs` against the declaring config/target file before emitting a command.
- `ldflags`, `lib_dirs`, and `libs` are not compile flags; do not flatten them into compile rules while implementing this task.
- Report unsupported source extensions instead of silently compiling them with an arbitrary compiler.
- A dependency's `public_configs` are propagated through both `deps` and
  `public_deps`, recursively; its ordinary `configs` remain private.

### Ordering of flags and values

Follow the approved contract's encounter order:

1. Expand target `configs` in declaration order, then target
   `public_configs` in declaration order. Expand nested config `configs`
   depth-first, nested configs before the containing config's values.
2. Traverse the target's `deps`, then `public_deps`, depth-first in list order.
   At each dependency, append its expanded `public_configs`, then recurse
   through its `deps` and `public_deps`. Dependency `configs` are private.
3. Append the current target's directly declared flag values last.
4. Apply each config node at most once per target, at its first encounter.
   Preserve declaration order and duplicates within each flag category; do
   not sort or otherwise deduplicate flag values.

## Acceptance criteria

- Given a target graph, effective compile flags are stable and reflect the
  approved config order and propagation.
- C and C++ source files receive their respective language-specific flags.
- Relative include paths resolve consistently from the declaring file.
- Tests cover config reuse, ordering-sensitive options, and inherited/public config behavior selected by the contract.
- Link-related flags remain available to the link-planning task without being lost or misapplied.

