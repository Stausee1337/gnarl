# GN compatibility roadmap for lower-level dependencies

## Purpose and scope

Gnarl should be a modern, readable build system that can consume useful
`BUILD.gn` files for lower-level dependencies such as FreeType, libjpeg-turbo,
zlib, libpng, Brotli, and ICU. It should preserve GN's practical dependency and
configuration model without requiring Chromium's repository-wide toolchain,
packaging, testing, or platform-integration infrastructure.

This document synthesizes a survey of representative GN files and the current
Gnarl implementation. It proposes an implementation order, not a promise of
full GN or Chromium compatibility. The goal is to support real library build
descriptions, including bundled and system-library variants, while keeping
project-specific policy in the build files.

## Executive summary

The most important compatibility work is not a large collection of target
types. It is the small GN language and graph subset repeatedly used by
lower-level libraries:

1. Make `declare_args`, `defined`, conditionals, list mutation, and platform
   defaults behave predictably.
2. Make `public_deps`, `public_configs`, templates, and visibility express the
   public interface of a library.
3. Add compatibility wrappers such as `group` and `component`, while retaining
   a clear distinction between implementation targets and interface targets.
4. Add first-class actions, generated outputs, `copy`, and
   `get_target_outputs` so generated headers and sources can participate in the
   graph.
5. Add a minimal `pkg_config` and `shim_headers` contract for system-library
   alternatives.
6. Add the platform, CPU, and tool features needed by portable C/C++ libraries,
   initially with scalar fallbacks before architecture-specific assembly.

Chromium-scale toolchain declarations, Rust/cargo integration, packaging,
framework targets, remote execution, and Chromium-specific template libraries
should follow only if a concrete lower-level dependency requires them.

## Evidence from real GN files

The survey sampled canonical Chromium files, lower-level library mirrors, and
independent projects. The recurring patterns are:

| Area | Representative evidence | Repeated behavior |
| --- | --- | --- |
| Font libraries | Chromium FreeType, HarfBuzz, Fontconfig at commit `560695e50843f2084d8d8fbb61e8b21dee29ddcf` | `declare_args`, platform guards, `group`, `component`, public configs, bundled/system selection, generated bindings |
| JPEG | libjpeg-turbo mirror at commit `927aabfcd26897abb9776ecf2a6c38ea5bb52ab6` and Chromium `third_party/libjpeg.gni` | CPU/OS branches, scalar SIMD fallback, public headers/configs, assembly-specific targets |
| Compression libraries | Chromium zlib/libpng at commit `560695e50843f2084d8d8fbb61e8b21dee29ddcf` | private implementation targets behind public wrappers, `public_deps`, ordered config composition, CPU-specific sources |
| Generated sources | OpenHarmony libpng at commit `75b50706c7098e0bd7d9e2c1fb104eb4652f3a44` | `action`, declared outputs, generated-source consumers, `get_target_outputs` |
| General GN idioms | Skia, Antares, OpenHarmony, Brave, and NW.js samples | `defined`, list `+=`/`-=`, templates, `invoker`, `target_name`, `forward_variables_from`, visibility |
| System libraries | Chromium unbundle files at commit `fb617c2c38f311dde0f9ac6188597a0f785bb307`, WebRTC, and React Native Skia | `pkg_config` plus header shims while retaining stable target labels |

The Chromium examples are useful because they exercise mature patterns, but
their surrounding build configuration is not itself a suitable Gnarl
compatibility target. Independent and vendor examples confirm that the core
patterns are not unique to Chromium.

## Current Gnarl baseline

Gnarl already has a useful foundation:

- The evaluator supports scoped values, lists, conditionals, imports,
  templates, `foreach`, `defined`, and GN-like target declarations
  (`modules/gnarl/parser.cc:20-115`, `modules/gnarl/functions.h:12-54`).
- The output graph currently supports `config`, `source_set`,
  `static_library`, and `executable`; other recognized target kinds are
  rejected during graph validation (`modules/gnarl/graph_resolution.cc:12-19`,
  `246-273`).
- Nested configs and the current `public_configs`/`public_deps` propagation
  model are implemented in `modules/gnarl/effective_configs.cc:15-49`,
  `167-240`.
- Labels, lazy build-root loading, source containment, output collision
  detection, and Ninja generation are implemented.

The main compatibility constraints are consequently clear:

- `declare_args` evaluates its block but does not declare or override defaults
  (`modules/gnarl/functions.cc:1068-1081`).
- The target/config schema is intentionally closed, rejecting common GN
  metadata such as `visibility`, `inputs`, `output_name`, and
  `output_extension` (`modules/gnarl/effective_configs.cc:15-49` and
  `modules/gnarl/build_nodes.cc:33-44`).
- `component` is not a registered builtin, and `group` is not currently an
  output-writer target.
- The current graph restricts link edges to `source_set` and `static_library`
  targets, so wrapper targets cannot yet expose the interfaces used by
  common GN files.
- Generated target structures exist in parts of the evaluator, but actions,
  generated outputs, and target-output references do not yet form a complete
  writer pipeline.
- The MVP currently assumes one fixed POSIX toolchain and narrow C/C++ source
  support. A host-absolute source spelling is also rejected before the
  source-root containment check, contrary to the MVP contract
  (`modules/gnarl/path_access.cc:29-34`,
  `design-docs/mvp-contract.md:67-76`).

These are compatibility gaps, not reasons to discard the current architecture.
The existing separation between evaluation, graph validation, planning, and
Ninja writing is a good boundary for adding the next capabilities.

## Prioritized implementation goals

### Priority 0: make common configuration evaluation reliable

Implement the semantics that are prerequisites for almost every surveyed
library:

- `declare_args` with defaults, external overrides, declaration order, and
  derived defaults that can reference earlier values.
- Non-throwing `defined()` checks for optional variables and template fields.
- Predictable list concatenation and mutation, including `+=` and `-=`, with
  preserved order.
- Consistent boolean and string feature variables.
- A small initial platform vocabulary: `host_os`, `target_os`,
  `current_os`, `target_cpu`, `current_cpu`, and `current_toolchain`, plus
  derived predicates such as `is_linux`, `is_android`, `is_win`, and
  `is_mac`.
- `set_defaults` or an equivalent narrowly scoped default mechanism where it
  is needed to evaluate common target templates.

This work should not introduce Chromium's complete toolchain model. Gnarl can
provide a fixed default toolchain and allow build descriptions to branch on
the platform/CPU values it exposes. A future toolchain declaration system can
be added without changing the basic expression semantics.

Evidence: Skia uses platform-derived `declare_args` defaults
(`MIPS/external-skia:BUILD.gn:18-74`, commit
`5000290e5f93ddb048681e6efee908f119e1dd90`); Antares and libjpeg-turbo use
conditional list mutation and CPU/OS branches
(`arescentral/antares:BUILD.gn:39-44,331-353`, commit
`08d1a5ec86e1fa5761a81668c42890d0d7acc2d3`;
`crdroidandroid/android_external_libjpeg-turbo:BUILD.gn:142-178`, commit
`370f324bbfedc164cfe77d6e17d2ef22ded5e514`).

### Priority 1: complete public interfaces and target wrappers

Make the dependency graph express the distinction between implementation and
public API:

- Preserve private `deps`/`configs` and transitive
  `public_deps`/`public_configs`.
- Enforce visibility at dependency resolution, including common forms such as
  same-directory and `":*"` visibility.
- Implement `group` as a graph-only forwarding target. It should forward
  public dependencies/configuration without inventing an artifact.
- Add `component` as a compatibility target with an explicit Gnarl policy.
  Initially it may lower to the supported static or shared output mode, but
  its public dependency/config behavior must be stable and not silently drop
  consumers.
- Permit header/config targets and wrapper targets in dependency edges without
  treating them as linkable archives.
- Preserve deterministic ordering and cycle diagnostics.

This is the most important graph change for FreeType, zlib, libpng, and
libjpeg-turbo. Their public target is often a `group` or `component` that
forwards a private implementation target, public headers, and transitive
library dependencies.

Evidence: Chromium libpng uses `component("libpng")` or `group("libpng")` and
exports zlib through `public_deps`
(`chromium/chromium:third_party/libpng/BUILD.gn:110-137`, commit
`560695e50843f2084d8d8fbb61e8b21dee29ddcf`). FreeType uses a public group that
selects either a system config or bundled implementation
(`chromium/chromium:build/config/freetype/BUILD.gn:5-30`, same commit).

### Priority 2: templates and invoker compatibility

Support the small template surface needed by library build files:

- `target_name` and `invoker`.
- `forward_variables_from` with explicit exclusions.
- Template-defined target declarations that can create empty fallback or
  forwarding targets.
- Reusable target/config defaults without exposing all Chromium templates.

Templates should remain ordinary evaluated Gnarl code where possible. The
runtime should provide the GN metadata and forwarding operations they need,
rather than adding a special implementation for every upstream template name.

Evidence: Skia and OpenHarmony use templates to create configured source sets,
empty fallbacks, and target groups
(`MIPS/external-skia:BUILD.gn:205-223`, commit
`5000290e5f93ddb048681e6efee908f119e1dd90`;
`openharmony/kernel_liteos_a:liteos.gni:56-148`, commit
`4ac7f3aed67000b47bc14d6fe79d63ada708d780`).

### Priority 3: generated outputs and file-producing targets

Add a complete, validated pipeline for:

- `action` and `action_foreach`, including scripts, inputs, outputs, args, and
  order-only dependencies.
- `copy` for source-to-output transformations.
- `generated_file` for declarative text output where practical.
- `get_target_outputs()` so later targets can consume declared generated
  paths.
- Generated-source propagation into compile targets and output collision
  validation.
- The minimum substitution vocabulary needed by common copy/action files.

Generated outputs should be represented in the validated plan before Ninja
writing, just like current object and archive outputs. This avoids silently
accepting a generated source that has no producer or collides with another
output.

Evidence: OpenHarmony libpng uses an action to produce C sources and later
retrieves them with `get_target_outputs`
(`openharmony/third_party_libpng:BUILD.gn:5-77,105-113`, commit
`75b50706c7098e0bd7d9e2c1fb104eb4652f3a44`). Antares and NW.js demonstrate
the common action/copy shape
(`arescentral/antares:BUILD.gn:47-55`, commit
`08d1a5ec86e1fa5761a81668c42890d0d7acc2d3`;
`nwjs/nw.js:BUILD.gn:244-317`, commit
`220b65d7520bda0a3c915fe711c36b2ba599c18c`).

### Priority 4: system-library integration

Implement a minimal, host-oriented system-library contract:

- `pkg_config` or an equivalent target/config that queries package names and
  exports include directories, library directories, libraries, and defines.
- An explicit headers-only or `ignore_libs` mode for packages used only to
  discover headers.
- `shim_headers` that generates forwarding headers under `root_gen_dir` and
  preserves the include paths expected by bundled sources.
- Stable target labels so a system implementation can replace a bundled
  implementation without changing dependents.
- Empty compatibility targets where upstream files reference optional targets
  that have no system equivalent.

The initial implementation should use the host's `pkg-config` and existing
Ninja generation model. Cross-compilation wrappers, sysroot selection,
Chromium's caching, and replacement-file backup/undo tooling are out of
scope for this milestone.

Evidence: Chromium's unbundle files pair `pkg_config` with `shim_headers` and
retain the original target labels
(`chromium/chromium:build/linux/unbundle/libpng.gn:5-27` and
`zlib.gn:5-50`, commit
`560695e50843f2084d8d8fbb61e8b21dee29ddcf`). WebRTC separates package
discovery from runtime-link policy, and React Native Skia vendors the same
pattern
(`webrtc-mirror/webrtc:modules/portal/BUILD.gn:13-120`, commit
`3710345e71ad3a7c1f4ed4efef152fd4fc24869a`;
`react-native-skia/react-native-skia:build/linux/unbundle/openh264.gn:1-33`,
commit `df637f2f4448cb2eaa281c3c0e16825a10afb42e`).

### Priority 5: portable source and tool support

After the graph can represent the preceding patterns, expand the output model
in increments:

1. Common source-language metadata and platform-specific C/C++ flags.
2. A scalar fallback path for libraries with optional SIMD.
3. Assembly or external-tool actions, beginning with a narrow, explicit
   interface rather than a general arbitrary-command escape hatch.
4. Shared-library/component output behavior where a concrete dependency needs
   it.
5. Output naming and extension controls only after output collision and target
   identity rules are defined for them.

The first compatibility milestone should not require NASM, Rust, bindgen, or
Cargo. libjpeg-turbo's scalar `jsimd_none.c` path and similar fallbacks are
more valuable as an initial success criterion than attempting to reproduce
every architecture-specific optimization.

Evidence: libjpeg-turbo's GN file separates architecture-specific SIMD and
scalar fallback targets
(`mirrorstogooglesource/libjpeg_turbo:BUILD.gn:171-223`, commit
`927aabfcd26897abb9776ecf2a6c38ea5bb52ab6`). HarfBuzz and Fontconfig use
Rust/bindgen targets, but those are not required for their basic C/C++
library graph
(`chromium/chromium:third_party/harfbuzz/BUILD.gn:27-70`,
`fontconfig/BUILD.gn:42-78`, commit
`560695e50843f2084d8d8fbb61e8b21dee29ddcf`).

## Suggested milestones

### Milestone A: evaluate common lower-level BUILD files

Deliver Priority 0 and the evaluator portion of Priority 2/3:

- functional args and platform defaults;
- list mutation and `defined`;
- templates, `invoker`, and forwarding;
- public/private dependency metadata;
- `group` and visibility representation.

Success means a representative FreeType, zlib, libpng, or libjpeg-turbo
description can evaluate without undefined-variable or unsupported-template
failures, even if it still contains unsupported output targets.

### Milestone B: build bundled C/C++ libraries

Deliver wrapper-target graph semantics, generated-output planning, and the
scalar C/C++ output path. Add fixtures for:

- a public wrapper over a private static library;
- a header/config target exported through `public_deps` and
  `public_configs`;
- CPU/OS-selected source lists with a scalar fallback;
- an action that generates a header consumed by a library.

Success means Gnarl can produce a working Ninja graph for at least one
bundled lower-level library without Chromium-specific templates.

### Milestone C: system versus bundled implementations

Deliver `pkg_config`, `shim_headers`, stable replacement labels, and feature
args selecting system or bundled implementations. Add a fixture that builds
the same consumer against either a bundled target or a system package.

Success means a library's consumers do not need to change labels when the
implementation switches between bundled and system modes.

### Milestone D: platform/tool expansion

Add shared/component output behavior, richer platform metadata, assembly
actions, and generated-file conveniences only in response to a concrete
dependency. Keep Rust/cargo, packaging, framework, and large toolchain
systems separate from the core milestone.

## Explicit non-goals for the first compatibility milestone

The following should not drive the next implementation wave:

- Building Chromium, V8, Skia, or WebRTC end-to-end.
- Reproducing Chromium's toolchain declaration and config hierarchy.
- Chromium replacement-file backup/undo orchestration.
- Remote execution, distributed include scanning, or Ninja cache policy.
- Rust/cargo/bindgen support as a prerequisite for C/C++ libraries.
- iOS/macOS framework packaging, Android NDK packaging, or platform bundles.
- Chromium-specific test, fuzzing, branding, sanitizer, and component-build
  policy.
- Silent acceptance of unsupported target variables. Unsupported behavior
  should remain explicit until a compatible semantic is implemented.

## Design principles

- Prefer reusable language and graph semantics over hard-coded upstream
  target names.
- Keep target identity, public interface, generated outputs, and host tool
  invocation as separate concepts.
- Preserve deterministic ordering and source-aware diagnostics as the graph
  grows.
- Make bundled/system selection a normal dependency-graph choice, not a
  special case in the Ninja writer.
- Add compatibility shims only when they preserve stable labels and do not
  hide missing build behavior.
- Validate the complete graph and all generated paths before writing output.

## References

The indexed commits and paths cited above were used as the survey corpus:

- Chromium: `560695e50843f2084d8d8fbb61e8b21dee29ddcf`
- Chromium unbundle files: `fb617c2c38f311dde0f9ac6188597a0f785bb307`
- Google Skia: `04428779202e610480bc52e561951f654a07b2ac`
- libjpeg-turbo mirror: `927aabfcd26897abb9776ecf2a6c38ea5bb52ab6`
- OpenHarmony libpng: `75b50706c7098e0bd7d9e2c1fb104eb4652f3a44`
- WebRTC: `3710345e71ad3a7c1f4ed4efef152fd4fc24869a`
- React Native Skia unbundle files: `df637f2f4448cb2eaa281c3c0e16825a10afb42e`
- Antares: `08d1a5ec86e1fa5761a81668c42890d0d7acc2d3`
- OpenHarmony LiteOS: `4ac7f3aed67000b47bc14d6fe79d63ada708d780`
- Android libjpeg-turbo mirror: `370f324bbfedc164cfe77d6e17d2ef22ded5e514`

