# Task 5: Compute effective configurations and compile flags

## Objective

Derive deterministic per-target, per-source compile settings from target and config declarations using the approved propagation and ordering rules.

## Scope

- Define and implement config expansion, ordering, de-duplication, and propagation.
- Combine target flags with config flags and select C versus C++ flags by source extension.
- Resolve include paths and other path-valued flags from their declaration context.
- Separate compile settings from link settings.

## Dependencies

- Task 1: Decide the Ninja-output MVP contract.
- Task 3: Preserve target identity and map artifact paths.
- Task 4: Resolve the supported dependency graph and diagnose cycles.

## Concrete files/components

- `modules/gnarl/build_nodes.h` and `modules/gnarl/build_nodes.cc` (`CommonFlags`, config references).
- `modules/gnarl/builder.cc` (resolved config references).
- New effective-config/flag analysis component and its entry in `Buildfile`.
- `modules/gnarl/path_io.h` and `modules/gnarl/path_io.cc` for path resolution.

## Implementation notes

- The design says to calculate effective flags after `resolve_node_tree`, but does not define traversal precedence, config de-duplication, or how `public_configs` and `all_dependent_configs` reach dependents. Implement only rules approved in Task 1.
- Preserve declaration order wherever flags are order-sensitive. Do not sort flag vectors merely to make output deterministic.
- Keep `cflags`, `cflags_c`, and `cflags_cc` distinct until choosing the compile tool/source language. Do not apply C++-only flags to C sources.
- Resolve relative `include_dirs` against the declaring config/target file before emitting a command.
- `ldflags`, `lib_dirs`, and `libs` are not compile flags; do not flatten them into compile rules while implementing this task.
- Report unsupported source extensions instead of silently compiling them with an arbitrary compiler.
- `public_configs` that are part of a `public_deps` dependency are forwarded to direct dependents.

### Ordering of flags and values

 1. Those set on the current target (not in a config).
 2. Those set on the "configs" on the target in order that the configs appear in the list.
 3. Those set on the "public_configs" on the target in order that those configs appear in the list.
 4. public_configs pulled from dependencies, in the order of the "deps" list. If a dependency is public, they will be applied recursively.

## Acceptance criteria

- Given a target graph and approved semantics, effective compile flags are stable and reflect the documented config order and propagation.
- C and C++ source files receive their respective language-specific flags.
- Relative include paths resolve consistently from the declaring file.
- Tests cover config reuse, ordering-sensitive options, and inherited/public config behavior selected by the contract.
- Link-related flags remain available to the link-planning task without being lost or misapplied.

