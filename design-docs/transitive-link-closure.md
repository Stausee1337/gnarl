# Transitive Link Closure

## Executive summary

Transitive link closure is the set of linker-relevant inputs that a target needs
after following its dependency graph beyond its direct dependencies. It is not
the same thing as “all reachable targets”: build-order dependencies, compile-time
usage requirements, static archives, shared libraries, runtime-loaded plugins,
and toolchain inputs have different semantics. [^1] [^2]

The hardest part is static linking. An archive is scanned at a particular point
in the command line and only members needed to resolve currently undefined
symbols are extracted. Therefore a correct closure needs both the right members
and the right order; cycles may require archive groups or repeated archives.
Simply flattening the dependency graph is insufficient. [^3] [^4]

GN handles this with typed dependency edges, target-type-specific propagation,
final-target boundaries, source-set object flattening, ordered deduplication,
and separate treatment of data dependencies and toolchains. A GN-like generator
should model these as separate closures rather than implementing one recursive
“collect all libraries” function. [^5]

## What “closure” means

Given:

```text
app -> A -> B -> C
```

`A` is a direct dependency of `app`; `B` and `C` are transitive dependencies.
The **dependency closure** is the set of nodes reachable by following allowed
edges. The **link closure** is a projection of that set: only dependencies that
contribute objects, archives, shared libraries, linker inputs, flags, or required
link-order constraints belong in a particular link action. [^1]

At least these related closures should be distinguished:

| Closure | Contents | Typical consumer |
| --- | --- | --- |
| Dependency closure | All reachable graph nodes | Build scheduling and analysis |
| Compile closure | Headers, include paths, defines, compiler options, generated inputs | A compile action |
| Link closure | Objects, archives, shared libraries, system libraries, linker scripts, flags | A link action |
| Runtime closure | Shared objects and loadable artifacts needed after linking | Packaging/deployment |
| Toolchain closure | Compiler/linker tools and toolchain prerequisites | Toolchain/bootstrap actions |

CMake calls many propagated compile and link properties **usage requirements**,
and separates a target’s direct link requirements from its
`INTERFACE_LINK_LIBRARIES`. This is the same general idea: graph reachability
and propagated usage are related, but not identical to the final linker command
line. [^1]

## Why static libraries make closure difficult

A static archive is an indexed collection of object files, not a linked binary.
The linker normally extracts only members that resolve symbols currently
undefined. It scans a normal archive once at its command-line position, so
libraries and objects are order-sensitive. Consumers generally need to appear
before the archives that provide symbols introduced by those consumers. [^3]

For example:

```text
main.o -> api()
libapi.a contains api.o -> helper()
libhelper.a contains helper.o
```

The safe link order is:

```text
main.o libapi.a libhelper.a
```

If `libhelper.a` appears first, it may be scanned before `helper()` is
undefined. Extracting `api.o` later introduces the reference too late, and the
link can fail. Building `libhelper.a` before `libapi.a` does not fix this:
build order and linker order are separate concerns. [^3]

There are three common solutions:

1. **Order the archives correctly.**
2. **Repeat an archive** for a small, known dependency chain.
3. **Use `--start-group ... --end-group`** for unavoidable cycles; the linker
   rescans the group until no new unresolved symbols appear. Group scanning has
   a performance cost. [^4]

`--whole-archive` is different: it forces every object member from selected
   archives into the result. It is useful for plugin registration and linker
   sections, but can cause large binaries, duplicate symbols, and unwanted
   constructors. It must be narrowly paired with `--no-whole-archive`. [^4]

An ordinary static library also does not normally absorb its library
dependencies. A target such as `libA.a -> libB.a` usually produces two separate
archives; the eventual executable must receive both. CMake explicitly records
such dependencies for later transitive use rather than merging them into the
first archive. [^1] [^4]

## Target types contribute differently

### Object files and source sets

An object file is already a concrete link input. A source set is commonly a
collection of object files without an archive. Its objects are flattened into
the eventual final link action rather than passed through an intermediate
archive. Treating a source set as a normal library changes symbol extraction and
can create duplicate or missing symbols. [^2] [^6]

### Incomplete static libraries

An incomplete static library produces an archive containing its own objects.
Its non-final dependencies are forwarded toward the eventual executable or
shared library. They are not recursively merged into the archive by ordinary
`ar` operations. [^5] [^6]

### Complete static libraries

GN’s `complete_static_lib = true` creates an intentional closure boundary.
Non-final dependencies can be materialized into the complete archive, while
final dependencies remain external. GN avoids recursively nesting complete
static libraries because that would duplicate code and create ambiguous
ownership. [^5] [^6]

### Shared libraries

A shared library has at least two closures:

1. Its **link-time closure**, needed to produce the shared object.
2. Its **runtime closure**, discovered through recorded shared-library
   dependencies and the platform loader. [^7]

On ELF systems, shared-library dependencies are recorded as `DT_NEEDED` entries
and loaded recursively. `DT_SONAME`, `DT_RPATH`, `DT_RUNPATH`, and `$ORIGIN`
affect runtime identity and lookup. `DT_RUNPATH` applies only to an object's
direct dependencies, so runtime search paths may need to be configured on each
shared object rather than only on the top-level executable. [^7]

`--as-needed` can omit a shared library from `DT_NEEDED` if it does not satisfy
an unresolved reference at the relevant point. Libraries used only through
constructors, registration sections, or `dlsym` therefore need explicit
retention policy. [^7]

### Loadable modules

A runtime-loaded plugin is not an ordinary link dependency. GN distinguishes
loadable modules from normal shared libraries: they must be built and packaged,
but should not normally appear on the host executable's link line. Their own
support libraries belong to the plugin's link closure, while the plugin belongs
to the host's load/package closure. [^7]

## GN’s model

GN preserves three dependency classes:

- `deps`: private linked dependencies;
- `public_deps`: linked dependencies exposed through the target’s interface;
- `data_deps`: build/runtime dependencies that are not linked. [^5]

GN's resolved representation keeps linked dependencies separate from all
dependencies, with `data_deps` excluded from the linked set. A generator that
flattens every edge into linker inputs will incorrectly link runtime-only
targets and plugins. [^5]

### Target-type-specific propagation

GN does not use one uniform graph traversal:

- Source sets contribute objects to final linkable consumers.
- Incomplete static libraries forward their non-final dependencies.
- Executables, shared libraries, loadable modules, and complete static
  libraries are final boundaries.
- Shared-library boundaries propagate only public shared-library dependencies.
- Static libraries and source sets do not pass through a shared library as if
  they were still unlinked; they are expected to be consumed by that shared
  library. [^5] [^6]

This means a GN-like closure algorithm must carry target type and boundary state
through the traversal. A plain DFS that appends every reachable library will
produce wrong link lines.

### `libs`, `lib_dirs`, and `ldflags`

GN propagates `libs` and `lib_dirs` through relevant static-library boundaries
until a final executable or shared library is reached, preserving first-use
ordering and deduplicating entries. [^5]

Raw `ldflags` are different: they are local to the target/configuration and are
not automatically inherited by dependents. If a linker option must propagate,
GN expects it to be carried by an appropriate config such as
`public_configs` or `all_dependent_configs`. Recursively concatenating every
dependency’s `ldflags` is therefore not GN-compatible. [^5]

### Toolchains are part of identity

In GN, a target label includes its directory, name, and toolchain. The same
`//lib:core` target instantiated for host and ARM toolchains represents two
different nodes and must not share output paths or closure state. Cross-toolchain
labels are explicit, while unqualified labels inherit the current toolchain.
Build files can be re-evaluated with toolchain-specific arguments. [^8]

Configuration propagation across toolchains is intentionally restricted:
`propagates_configs` defaults to false. A closure implementation that ignores
toolchain identity can link host objects into a target architecture or leak
incompatible compiler/ABI flags. [^8]

## A closure algorithm that respects these rules

A practical implementation should compute effective link data after dependency
resolution:

```mermaid
flowchart TD
    Resolve["Resolve labels and toolchains"] --> Classify["Classify edges"]
    Classify --> Walk["Typed DFS with memoization"]
    Walk --> Boundaries["Apply target-type boundaries"]
    Boundaries --> Objects["Source-set objects"]
    Boundaries --> Archives["Static archives"]
    Boundaries --> Shared["Shared libraries"]
    Boundaries --> System["libs/lib_dirs"]
    Objects --> Order["Stable ordered deduplication"]
    Archives --> Order
    Shared --> Order
    System --> Order
    Order --> Emit["Emit final link action"]
    Classify --> Runtime["Separate data/load/runtime closure"]
```

For each target, retain a result similar to:

```text
EffectiveLink {
    own_objects
    source_set_objects
    static_archives
    shared_libraries
    system_libraries
    library_directories
    link_flags
    order_only_dependencies
}
```

The traversal should use three states—unvisited, visiting, complete—to detect
dependency cycles and memoize completed results. Deduplicate by complete target
identity, including toolchain, while preserving first-use order. GN uses ordered
unique collections specifically because sorting or arbitrary hash-map order can
change static archive resolution. [^6] [^8]

The result should not be one list. Keep separate collections for:

- linker inputs;
- order-only/build dependencies;
- runtime/package artifacts;
- compile/configuration requirements;
- toolchain prerequisites.

## Common implementation mistakes

### Flattening every reachable edge

Including `data_deps`, plugins, validation targets, and helper binaries in the
link command produces invalid or over-linked binaries. Data and load/package
edges need separate closure computations. [^5] [^7]

### Treating archives as object bags

Merging all dependency objects into every archive changes archive extraction,
increases duplicate-symbol risk, and defeats the intended static-library
boundary. Only explicit complete-static behavior should absorb a closure. [^4]
 [^5]

### Ignoring order

A set of libraries is not enough. The final ordered sequence, archive group
boundaries, repeated archives, and whole-archive regions affect symbol
resolution. Never sort link inputs alphabetically merely to stabilize output;
preserve graph order, then apply deterministic tie-breaking only where it does
not change semantics. [^3] [^4] [^6]

### Confusing public propagation with link propagation

`public_deps` can propagate headers/configs and link requirements, but those
effects are target-type-specific. `public` controls exposed files; `visibility`
controls who may declare dependencies; `public_configs` propagates compiler/link
settings. They should not be collapsed into one “export everything” flag. [^5]

### Collapsing toolchains

Using `//foo:bar` as the only key can merge incompatible host and target
instances. Include the toolchain in graph identity, output paths, memoization
keys, and cycle detection. [^8]

### Confusing “appears on the link line” with runtime dependency

`--as-needed`, symbol visibility, `DT_NEEDED`, and `dlopen` mean that link-line
presence alone does not fully describe runtime behavior. Inspect generated
dynamic metadata when packaging shared-library closures. [^7]

## Implications for Gnarl

Gnarl already parses separate `deps`, `public_deps`, and `data_deps`, along with
source sets, static/shared libraries, executables, and `complete_static_lib`.
Its resolver currently resolves direct pointers and discovers referenced build
roots, but does not yet compute transitive link inputs, effective flag
propagation, cycles, or Ninja output. [^9]

The existing `tests/simple-build` fixture is a useful first closure case:

```text
simple executable
  -> static_lib
       -> foo source_set
```

Because `foo` is a source set, its object must reach the final `simple` link
without becoming an archive. A correct implementation must also keep the
dynamic library and `libm` inputs distinct from the source-set object path. [^9]

A minimal Gnarl implementation should:

1. Define a complete target identity including build-root path and, later,
   toolchain.
2. Resolve all labels before closure calculation.
3. Add DFS cycle detection and memoization.
4. Keep `deps`, `public_deps`, and `data_deps` separate even if the first MVP
   intentionally gives `deps` and `public_deps` identical link behavior.
5. Model source-set objects separately from static archives.
6. Propagate static archives and system libraries to final link targets.
7. Preserve dependency order and use stable ordered deduplication.
8. Keep shared-library link inputs separate from runtime/loadable artifacts.
9. Reject or explicitly scope unsupported `complete_static_lib`, circular
   archive groups, plugins, and cross-toolchain edges.
10. Emit order-only Ninja dependencies even when a target is not a linker input.

The current legacy Python generator is separate from the GN-like C++ graph and
has direct-only dependency behavior: its `static_library()` helper does not
accept dependencies, and link actions filter only direct static/shared
dependencies. It should not be treated as an implementation of GN transitive
closure. [^9]

## Debugging and validation

When a link is surprising, inspect:

```sh
ar t libname.a
nm -u object-or-library
readelf -d program-or-shared-library
gcc -Wl,-Map=link.map ...
gcc -Wl,-y,symbol ...
```

GNU ld’s link map reports which archive member was extracted and which symbol
caused extraction; this is often the fastest way to distinguish a missing
closure member from a wrong archive order. [^4]

For Gnarl, focused fixtures should cover:

- executable -> static library -> source set;
- static library -> static library;
- mutually recursive static archives;
- source set reached through two paths;
- private versus public dependencies;
- data dependency that must not be linked;
- shared library with a private and public shared dependency;
- loadable module/package dependency;
- `libs`, `lib_dirs`, and non-propagating `ldflags`;
- duplicate target names in different build roots/toolchains.

## Confidence assessment

The core linker behavior is high confidence because it is documented by GNU GCC
and GNU ld and is reflected in GN’s pinned implementation. The GN-specific
propagation details are based on official GN commit
`29828383fc3a513c12161d717ed78e5c176db978`, including its resolved dependency
model and Ninja binary writer. [^3] [^5] [^6]

The Gnarl section is an implementation assessment of the current working tree,
not a claim that the proposed closure behavior already exists. The recommended
MVP intentionally narrows full GN semantics; complete toolchain, runtime
packaging, loadable-module, and platform-specific behavior should be added only
when the generator has explicit data structures and validation fixtures for them.

## Footnotes

[^1]: [CMake buildsystem manual, build specification and usage requirements](https://cmake.org/cmake/help/latest/manual/cmake-buildsystem.7.html#build-specification-and-usage-requirements); [CMake `target_link_libraries`](https://cmake.org/cmake/help/latest/command/target_link_libraries.html#libraries-for-both-a-target-and-its-dependents); [Bazel C++ rules, `cc_library.deps`](https://bazel.build/reference/be/c-cpp#cc_library.deps).
[^2]: [Clang command guide, description](https://clang.llvm.org/docs/CommandGuide/clang.html#description); [CMake object libraries](https://cmake.org/cmake/help/latest/manual/cmake-buildsystem.7.html#object-libraries).
[^3]: [GCC `-l` link option](https://gcc.gnu.org/onlinedocs/gcc/Link-Options.html#index-l-library); [GNU ld archive search](https://sourceware.org/binutils/docs/ld/Options.html#index-_002d_002dl-namespec).
[^4]: [GNU ld `--start-group/--end-group`](https://sourceware.org/binutils/docs/ld.html#index-_002d_002dstart_002dgroup); [GNU ld `--whole-archive`](https://sourceware.org/binutils/docs/ld/Options.html#index-_002d_002dwhole_002darchive); [GNU ld link map and symbol tracing](https://sourceware.org/binutils/docs/ld/Options.html#index-_002dM).
[^5]: [GN `resolved_target_deps.h:13-87`](https://gn.googlesource.com/gn/+/29828383fc3a513c12161d717ed78e5c176db978/src/gn/resolved_target_deps.h); [GN `target.cc:656-674,694-702`](https://gn.googlesource.com/gn/+/29828383fc3a513c12161d717ed78e5c176db978/src/gn/target.cc); [GN reference, `deps`:6275-6310](https://gn.googlesource.com/gn/+/29828383fc3a513c12161d717ed78e5c176db978/docs/reference.md#var_deps); [GN reference, `public_deps`:7211-7252](https://gn.googlesource.com/gn/+/29828383fc3a513c12161d717ed78e5c176db978/docs/reference.md#var_public_deps); [GN reference, `data_deps`:6123-6139](https://gn.googlesource.com/gn/+/29828383fc3a513c12161d717ed78e5c176db978/docs/reference.md#var_data_deps).
[^6]: [GN `ninja_binary_target_writer.cc:271-418`](https://gn.googlesource.com/gn/+/29828383fc3a513c12161d717ed78e5c176db978/src/gn/ninja_binary_target_writer.cc); [GN `ninja_c_binary_target_writer.cc:570-613`](https://gn.googlesource.com/gn/+/29828383fc3a513c12161d717ed78e5c176db978/src/gn/ninja_c_binary_target_writer.cc); [GN `resolved_target_data.cc:130-211`](https://gn.googlesource.com/gn/+/29828383fc3a513c12161d717ed78e5c176db978/src/gn/resolved_target_data.cc); [GN `target_public_pair.h:12-109`](https://gn.googlesource.com/gn/+/29828383fc3a513c12161d717ed78e5c176db978/src/gn/target_public_pair.h).
[^7]: [Linux `dlopen(3)`](https://man7.org/linux/man-pages/man3/dlopen.3.html); [Linux `ld.so(8)`](https://man7.org/linux/man-pages/man8/ld.so.8.html); [GNU ld `--soname`](https://sourceware.org/binutils/docs/ld/Options.html#index-_002dsoname); [GNU ld `--as-needed`](https://sourceware.org/binutils/docs/ld/Options.html#index-_002d_002das-needed); [GN reference, `loadable_module`](https://gn.googlesource.com/gn/+/main/docs/reference.md#func_loadable_module).
[^8]: [GN `label.h:77-109`](https://gn.googlesource.com/gn/+/29828383fc3a513c12161d717ed78e5c176db978/src/gn/label.h); [GN `label.cc:207-255`](https://gn.googlesource.com/gn/+/29828383fc3a513c12161d717ed78e5c176db978/src/gn/label.cc); [GN reference, toolchains:4687-4787](https://gn.googlesource.com/gn/+/29828383fc3a513c12161d717ed78e5c176db978/docs/reference.md#toolchains).
[^9]: [Gnarl `build_nodes.h:45-89,151-168`](modules/gnarl/build_nodes.h); [Gnarl `build_nodes.cc:58-118,180-190`](modules/gnarl/build_nodes.cc); [Gnarl `builder.cc:39-143`](modules/gnarl/builder.cc); [Gnarl `build/gen.py:40-181`](build/gen.py); [Gnarl `build/linux.ninja.tmpl:2-17`](build/linux.ninja.tmpl); [Gnarl `tests/simple-build/BUILD.gn:1-19`](tests/simple-build/BUILD.gn).
