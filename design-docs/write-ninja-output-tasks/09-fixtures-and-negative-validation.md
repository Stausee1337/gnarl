# Task 9: Validate generation with fixtures and failure cases

## Objective

Prove generated builds work end-to-end and that unsupported or invalid inputs fail deterministically with useful diagnostics.

## Scope

- Add deterministic writer/analysis tests.
- Extend or add a minimal C/C++ fixture for dry-run and real compilation/linking.
- Add negative tests for cycles, collisions, unsupported targets/options, and malformed paths.
- Check regeneration and incremental behavior from Task 8.

## Dependencies

- Task 1: Decide the Ninja-output MVP contract.
- Task 4: Resolve the supported dependency graph and diagnose cycles.
- Task 5: Compute effective configurations and compile flags.
- Task 6: Plan typed link and runtime dependency closure.
- Task 7: Write deterministic Ninja files and safe tool commands.
- Task 8: Add regeneration inputs and reliable incremental behavior.

## Concrete files/components

- `modules/basic/test.h` and `modules/basic/test.cc` (existing lightweight test framework).
- Existing `tests/` test sources and `Buildfile`.
- `tests/simple-build/` fixture and its build descriptions, or a focused new fixture beside it.
- The generated Ninja output consumed by `ninja -n` and a real `ninja` build.

## Implementation notes

- The design proposes fixture testing but the repository currently has no dedicated behavioral suite; use the existing lightweight framework for unit-level checks and explicit integration commands for Ninja execution.
- Keep writer tests platform-independent where possible; use exact expected output only for the stable writer contract and focused escaping cases.
- Dry-run validation must verify planned commands and dependency graph without claiming the project compiled successfully.
- Real-build validation should produce and run a small executable, then verify its expected observable result.
- Negative cases should assert both failure status and diagnostic substance, not merely that the process exits.
- Include fixtures for two targets compiling the same source, same-basename sources in different directories, source-set object propagation, config order, archive order, cycle traces, and the agreed shared-library decision.
- Run regeneration/no-op and single-source incremental scenarios; record expected rebuilt outputs.
- Compiler/linker/Ninja is available in test environments.
- `tests/simple-build` is the canonical compatibility fixture

## Acceptance criteria

- Deterministic unit tests cover path escaping, output mapping, config ordering, typed link closure, and cycle diagnostics.
- Fixture passes both `ninja -n` and a real build when its target types are within the approved MVP.
- Negative tests cover unsupported targets, collision errors, and graph cycles with actionable diagnostics.
- Regeneration and incremental checks match Task 8's contract.
- The standard repository Ninja build still compiles the project.
- A build consisting of only supported constructs (`tests/simple-build`) must result in a binary producing the correct result

