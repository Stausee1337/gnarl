# Task 2: Implement the CLI and output-root contract

## Objective

Implement the approved CLI and derive all output roots from its required build
directory argument.

## Scope

- Implement exactly the documented commands: `gnarl help`,
  `gnarl gen <build-dir>`, `gnarl --help`, and `gnarl -h`.
- Resolve and validate roots once, then expose the resulting paths to generation.
- Keep CLI and graph-validation failures ahead of generated-output writes; defer
  filesystem and interrupted-write guarantees as stated in the MVP contract.

## Dependencies

- Task 1: Use the approved Ninja-output MVP contract.

## Concrete files/components

- `modules/gnarl/gnarl.cc` (`main`, `run_gnarl`).
- `modules/gnarl/workspace.h` and `modules/gnarl/workspace.cc` (`Workspace::Options`, workspace roots).
- `modules/basic/getopts.h` and `modules/basic/getopts.cc` if the existing parser is suitable.
- Build-output/path utilities used by the generator.

## Implementation notes

- The process working directory is the source root. `<build-dir>` is required,
  may be host-absolute, and otherwise resolves relative to that working
  directory. Do not add a source-root option or a default generation command.
- Require `<build-dir>` not to overlap the source root. If it does, report an
  error and exit nonzero before writing generated output.
- Keep source tree paths distinct from `root_build_dir`, `root_out_dir`, and
  `root_gen_dir`. Normalize the build directory once and derive the latter
  roots as specified in the contract.
- The existing executable currently accepts no arguments. Replace that
  behavior with the approved command contract; do not preserve an implicit
  default invocation.
- Validate the complete graph and output mapping before touching generated output.
  Atomic publication, interrupted-write consistency, and filesystem errors
  are outside the MVP contract.
- Invalid CLI usage prints usage and a concise explanation to stderr and exits
  1. Evaluation and validation errors use source-aware diagnostics and exit
  nonzero.
- Missing subcommands and all other unsupported arguments are usage errors;
  point callers to `gnarl help`.
- The command-line `<build-dir>` value is `root_build_dir`; derive
  `root_out_dir` and `root_gen_dir` from it as specified in the MVP contract.
- Store these values in a `BuildConfig` struct if useful to the implementation.

### The Command Line Interface
- `gnarl help` prints usage to stdout and exits 0.
- `gnarl gen <build-dir>` evaluates and validates the build, then generates
  output in that build directory.
- `gnarl --help` and `gnarl -h` print usage to stdout and exit 0.
- Other unknown commands/options, missing arguments, or extra arguments are
  usage errors and exit 1.

## Acceptance criteria

- CLI help/usage and accepted commands match the approved contract.
- Root paths are normalized and available to later target mapping and writer components.
- Invalid CLI usage and graph-validation errors fail before generated output
  is touched.

