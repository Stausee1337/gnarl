# Task 7: Write deterministic Ninja files and safe tool commands

## Objective

Generate valid, deterministic Ninja manifests and commands from the analyzed targets, with explicit tool configuration and correct escaping.

## Scope

- Emit the top-level `root_build_dir/build.ninja` and one per-target fragment
  at `root_out_dir/<BUILD_ROOT>/<TARGET>.ninja`, as specified by the contract.
- Emit compile/archive/link edges from target mapping, effective flags, and link plans.
- Centralize the fixed MVP tool commands (`clang`, `clang++`, and `ar rcs`);
  do not add tool overrides or cross-compilation.
- Correctly escape Ninja syntax and shell command arguments as separate layers.

## Dependencies

- Task 1: Use the approved Ninja-output MVP contract.
- Task 2: Implement the CLI and output-root contract.
- Task 3: Preserve target identity and map artifact paths.
- Task 4: Resolve the supported dependency graph and diagnose cycles.
- Task 5: Compute effective configurations and compile flags.
- Task 6: Plan typed link and runtime dependency closure.

## Concrete files/components

- New Ninja writer and tool-configuration components; add their sources to `Buildfile`.
- `modules/basic/format.h` and `modules/basic/format.cc` only if existing formatting primitives prove insufficient.
- `modules/gnarl/gnarl.cc` to invoke generation after graph analysis.
- Task 2 output paths, Task 3 artifact paths, Task 5 flags, Task 6 link plans.

## Implementation notes

- Ninja path escaping and shell quoting solve different problems. Escape manifest paths/variables according to Ninja syntax, then quote each command argument for the shell; do not apply one generic “escape” function to both.
- Avoid shell concatenation of untrusted or path-containing values. Build argv-like argument lists and serialize them using a tested quoting routine appropriate to the selected shell/tool model.
- Keep the fixed compiler, linker, archive tool, and POSIX `sh` assumptions
  explicit in one configuration structure if useful. Do not add a dynamic
  toolchain or environment-based overrides.
- Emit deterministic rule/edge ordering and stable formatting. Ensure multi-line commands and `$` are handled correctly.
- The approved topology places target fragments under `root_out_dir`, not
  beside source targets. The top-level `build.ninja` defines the rules and
  includes every per-target fragment using valid paths relative to
  `root_build_dir`.
- Escape all path/value contexts, including source, output, depfile, include, and response-file content. Reject unsupported values rather than emitting malformed commands.
- Rebase path is currently implemented in `functions.cc` as `builtin_rebase_path`. Factor it out into `path_io.h/.cc` for rebase functionality to be avialable indepenent of execution context.
- The shell platform is POSIX `sh`.
- Response files are not a consideration in this early implementation.
- Use a `<OBJECT>.d` depfile for each `cc`/`cxx` edge, generated with GCC-
  compatible dependency output (for example, `-MMD -MF <DEPFILE>`) and
  declared with Ninja's `deps = gcc`.
- Analysis/validation must complete before generated output is touched. The
  writer consumes a validated plan, has no `Error*` parameter, and reports no
  expected errors. Filesystem errors and interrupted-write consistency are
  outside the MVP contract.

## Acceptance criteria

- Generated manifests parse with Ninja and successfully describe all supported targets in the contract.
- A deterministic writer test verifies stable output and covers spaces, `$`, `:`, `#`, and other relevant path/shell metacharacters.
- Compile, archive, and link commands use the configured tools and correct typed inputs.
- Output file topology matches the approved contract and does not place build
  metadata in artifact directories accidentally.
- Unsupported tool/target/source combinations fail validation before
  generated output is touched.

