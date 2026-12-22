# Wave 1 Refinement Proposal

## Status

Proposed refinement of the implementation currently on `wave1/implementation`.
The existing MVP contract remains the behavioral baseline unless this document
explicitly refines it.

## Scope

This round addresses three implementation mismatches:

1. A build directory may be inside the source root, but it may not be the
   source root itself.
2. The runtime Ninja tool defaults should use `cc`, `c++`, and `ar`.
3. Generated Ninja rules should use Ninja's predefined `$in` and `$out`
   variables instead of duplicating edge inputs and outputs in per-edge
   variables.

No target semantics, graph semantics, output topology, regeneration policy, or
error-boundary redesign is proposed.

## Build-directory validation

The CLI canonicalizes both the source root and requested build directory before
validation. It rejects only an exact canonical-path equality:

```text
canonical_build_dir == canonical_source_dir
```

Nested build directories are valid, including paths such as
`<source>/out-of-tree-build`. Build directories outside the source root remain
valid as well. The existing `root_out_dir` and `root_gen_dir` continue to be
children of the selected build directory.

Validation must cover:

- the source directory itself is rejected;
- a nested build directory succeeds;
- an external build directory succeeds;
- equivalent paths containing `.` or `..` are compared canonically.

The same-directory diagnostic should state that the build directory must not
be the source root. The old overlap wording should be removed.

## Runtime tool defaults

The generated Ninja rules use these MVP defaults:

| Purpose | Command |
| --- | --- |
| C compilation | `cc` |
| C++ compilation and linking | `c++` |
| Static archiving | `ar` |

These defaults are independent of the checked-in build generator's compiler
configuration. The existing `Buildfile` compiler flags remain a build-host
configuration and are not copied into generated project Ninja files.

## Ninja edge variables

Generated rules should use Ninja's predefined edge variables:

```ninja
rule gnarl_cc
  command = cc $flags -MMD -MF $out.d -MQ $out -c $in -o $out
  depfile = $out.d
  deps = gcc

rule gnarl_cxx
  command = c++ $flags -MMD -MF $out.d -MQ $out -c $in -o $out
  depfile = $out.d
  deps = gcc

rule gnarl_archive
  command = ar rcs $out $in

rule gnarl_link
  command = c++ $ldflags $in $libs -o $out
```

Per-edge variables are still appropriate for semantic settings such as
compile flags, linker flags, and libraries. Variables that merely restate the
edge's source, output, or complete input list should be removed:

- `object_arg`
- `source_arg`
- `depfile_arg`
- `output_arg`
- `input_args`

Depfiles remain compiler dependency data, separate from generator-input
tracking. Order-only dependencies remain on the `build` edge and are not
converted into command-line arguments.

Path escaping must continue to work for spaces, dollar signs, colons, and
quotes. The generated Ninja must remain valid when `$in` or `$out` expands to
such paths.

## Implementation sequence

1. Update CLI validation and replace overlap diagnostics with exact-equality
   validation.
2. Update the Ninja writer to use `$in` and `$out`, derive compiler depfiles
   from `$out.d`, and use the `cc`/`c++`/`ar` defaults.
3. Update focused unit and subprocess expectations for nested build directories,
   same-directory rejection, tool defaults, and predefined variables.
4. Run the full C++ and behavioral validation suites.

## Acceptance criteria

The refinement is complete when:

- same-directory generation fails with a clear usage-independent error;
- nested and external build directories generate successfully;
- generated compile, archive, and link rules use `$in` and `$out`;
- generated rules use `cc`, `c++`, and `ar`;
- compiler depfiles still work without generator-input contamination;
- paths requiring Ninja and shell escaping remain buildable;
- stale generated files remain retained;
- the existing MVP tests and all new refinement tests pass.

## Documentation cleanup

The superseded broad proposal and its Wave 1 task decomposition were removed
from `design-docs`. The authoritative MVP contract and independent architecture
or research notes remain in place.
