# Task 8: Add regeneration inputs and compiler dependency tracking

## Objective

Make Ninja rerun Gnarl when tracked graph inputs change and rebuild affected
objects when compiler inputs change.

## Scope

- Record all inputs that affect generated Ninja files.
- Define the regeneration command/options and Ninja manifest regeneration rule.
- Verify compiler/source dependency tracking and the output layout.
- Track the inputs defined by the contract; the MVP has a fixed CLI and
  toolchain, not user-selectable tool options.

## Dependencies

- Task 1: Use the approved Ninja-output MVP contract.
- Task 2: Implement the CLI and output-root contract.
- Task 7: Write deterministic Ninja files and safe tool commands.

## Concrete files/components

- Ninja writer and tool configuration from Task 7.
- `modules/gnarl/gnarl.cc` CLI invocation contract.
- Build-root/import tracking in `modules/gnarl/workspace.h` and `modules/gnarl/workspace.cc`.
- Source-file loading in `modules/gnarl/source_file.h` and `modules/gnarl/source_file.cc`.
- New regeneration/incremental fixture inputs under `tests/`.

## Implementation notes

- Support both explicit `gnarl gen <build-dir>` and automatic regeneration
  through a Ninja `generator` edge. Track the root `.gnarl`, every evaluated
  `BUILD.gn` and imported file as graph inputs. The MVP has no user-selectable
  toolchain or generation options.
- Ensure generated manifests do not depend on invocation-only relative paths that change when Ninja runs from another working directory.
- Ensure graph-validation failures are reported before generated output is
  touched. Filesystem failures, interrupted writes, crash/power-loss
  consistency, and atomic publication are explicitly outside the MVP contract.
- Keep compiler depfiles separate from generator-input tracking. Compiler
  depfiles track source/header prerequisites and rebuild affected objects
  without rerunning Gnarl unless those files are also graph inputs.
- Every Ninja invocation must automatically rerun Gnarl when a tracked graph
  input changes; the regeneration command must use the same source root and
  build directory as the original generation.
- Do not clear the build directory, delete user files elsewhere in it, or
  clean compiler outputs. Stale generated Ninja data will be retained under
  the current MVP contract.
- The contract requires graph validation before output writes, but filesystem
  failures, interrupted-write consistency, and atomic publication are outside
  its scope.

## Acceptance criteria

- Editing each relevant description/import/option causes regeneration when required by the contract.
- Changing one source rebuilds only its dependent compile/link outputs.
- A graph-validation failure reports failure before generated output is touched.
- Generator invocation uses the same source root and build directory as the
  original generation.
- The object file outputs remain in the directory across multiple invocations.

