# Task 2: Define the CLI and output-root contract

## Objective

Give callers a predictable way to select the source/build directories and ensure all output paths derive from the approved MVP contract.

## Scope

- Add the documented command-line options for selecting source and build/output locations.
- Resolve and validate roots once, then expose the resulting paths to generation.
- Keep CLI and graph-validation failures ahead of generated-output writes; defer
  filesystem and interrupted-write guarantees as stated in the MVP contract.

## Dependencies

- Task 1: Decide the Ninja-output MVP contract.

## Concrete files/components

- `modules/gnarl/gnarl.cc` (`main`, `run_gnarl`).
- `modules/gnarl/workspace.h` and `modules/gnarl/workspace.cc` (`Workspace::Options`, workspace roots).
- `modules/basic/getopts.h` and `modules/basic/getopts.cc` if the existing parser is suitable.
- Build-output/path utilities used by the generator.

## Implementation notes

- Do not infer the output directory from the process working directory if the CLI contract provides an explicit source/build root.
- Keep source tree paths distinct from build-root, output-root, and generated-file-root paths. Normalize each once and document whether user-provided relative paths resolve against the invocation directory or another base.
- The existing executable currently accepts no arguments and creates a workspace from `current_path()`. Preserve that behavior only as the documented default, not as an implicit path model.
- Validate the complete graph and output mapping before touching generated output.
  Atomic publication, interrupted writes, crash/power-loss consistency, and
  filesystem errors are outside the MVP contract.
- Return stable nonzero exit status and useful diagnostics for invalid CLI
  usage and analysis/validation errors.
- Create an error when no subcommand is specified. Point them to the `help` subcommand in the error description.
- The command line received `<build-dir>` is the value for `root_build_dir`. Compute the values for `root_out_dir` and `root_gen_dir` from `root_build_dir` as specified in the MVP contract.
- Store the these values in a `BuildConfig` struct.

### The Command Line Interface
- Every valid command has the following structure:
  `<subcommand> [...] [OPTIONS]`
  - `help` subcommand
    - Prints a usage consiting of the valid command structure and available subcommands
  - `gen <build-dir>` subcommand
    - This command runs gnarl, executing .gn/.gni files, resolving build roots recursively and finally producing a ninja output
    - `<build-dir>` the value for `root_build_dir`: the directory gnarl writes the ninja output to
- The `--help` and `-h` switches are also supported
  - E.g. `$ gnarl -h` would be a valid call to gnarl
  - Exists only for compatiblity and ease of use

## Acceptance criteria

- CLI help/usage and accepted options match the contract from Task 1.
- Root paths are normalized and available to later target mapping and writer components.
- Invalid CLI usage and graph-validation errors fail before generated output
  is touched.
- The default invocation remains documented and tested.

