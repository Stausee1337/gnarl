# Task 8: Add regeneration inputs and reliable incremental behavior

## Objective

Make Ninja rerun gnarl when build descriptions or generation options change.

## Scope

- Record all inputs that affect generated Ninja files.
- Define the regeneration command/options and Ninja manifest regeneration rule.
- Verify compiler/source dependency tracking and the output layout.
- Ensure changes to CLI options, tool configuration, and imported build files invalidate generation.

## Dependencies

- Task 1: Decide the Ninja-output MVP contract.
- Task 2: Define the CLI and output-root contract.
- Task 7: Write deterministic Ninja files and safe tool commands.

## Concrete files/components

- Ninja writer and tool configuration from Task 7.
- `modules/gnarl/gnarl.cc` CLI invocation contract.
- Build-root/import tracking in `modules/gnarl/workspace.h` and `modules/gnarl/workspace.cc`.
- Source-file loading in `modules/gnarl/source_file.h` and `modules/gnarl/source_file.cc`.
- New regeneration/incremental fixture inputs under `tests/`.

## Implementation notes

- The original design says regeneration is not a concern and proposes full generation on each explicit run. That does not define Ninja's automatic regeneration behavior. Replace that assumption with a concrete decision.
- Include the root `.gnarl`, every evaluated `BUILD.gn` and imported file, generator executable/script, relevant configuration, and options in regeneration inputs as applicable.
- Ensure generated manifests do not depend on invocation-only relative paths that change when Ninja runs from another working directory.
- Ensure graph-validation failures are reported before generated output is
  touched. Filesystem failures, interrupted writes, crash/power-loss
  consistency, and atomic publication are explicitly outside the MVP contract.
- Verify no-op reruns are stable and do not rewrite unchanged output unnecessarily if timestamps drive downstream rebuilds.
- Keep compiler depfile behavior separate from generator-input tracking.
- Generated manifests self-regenerate through a Ninja `generator` rule and do not require explicit CLI reruns.
- All loaded .gn/.gni files are considered manifest input, and every Ninja invocation should automatically rerun gnarl after manifest input change.
- The direcotry is not cleared before generation.
- Stale metadata is accepted under the current MVP.

## Acceptance criteria

- Editing each relevant description/import/option causes regeneration when required by the contract.
- A no-change second build does not rebuild unrelated targets.
- Changing one source rebuilds only its dependent compile/link outputs.
- A graph-validation failure reports failure before generated output is touched.
- Generator invocation uses the same source/build roots and tool options as the original generation.
- The object file outputs remain in the direcotry across multiple invocations

