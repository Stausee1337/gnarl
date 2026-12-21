# Write Ninja Output

## Research
 - [Ninja](https://ninja-build.org/manual.html)
 - [GN](https://gn.googlesource.com/gn/)
 - What consititues a valid ninja file? What elements exist?
 - Use of phony targets, as a way of grouping targets together
 - Writing multiple ninja files and including them in a main ninja file
 - What is the expected source structure of a ninja build

## Goal
 - High level goal: Build a C/C++ project succesfully with gnarl, like the one at
  `tests/simple-build`
 - Generate the build directory for a project
 - The build directory (`$root_build_dir`) should contain 
   - `build.ninja` file and possible companions (like `build.ninja.d`)
   - an `out` dir containing all of the compiler outputs (aka. `$root_out_dir`)
   - a possible `gen` dir for generated files (aka. `$root_gen_dir`)
 - The contents of the `out` directory should match the directory structure of the project
   - e.g. `//src/main.cc` -> `$root_build_dir/out/src/$target_name.main.o`
 - We should generate one ninja file per target placed in the directory of its declaring `BUILD.gn`
   file
   - e.g. target `foo` in `//third_party/foo/BUILD.gn` ->
     `$root_build_dir/out/third_party/foo/foo.ninja`
 - MVP
   - source_set: compiles sources into objects that dependents can link
   - static_library: compiles sources into an archive
   - shared_library: links sources (objects) into a shared object
   - executable: links sources (objects) and libraries into an executable
   - config: contributes flags such as defines, include_dirs, and compiler options
   - support for only the basic GN variables that are needed to perform a successfull build:
     - inputs?
     - sources
     - configs/public_configs
     - deps/public_deps
     - cflags/cflags_c/cflags_cc
     - defines
     - include_dirs
     - ldflags
     - lib_dirs
     - libs

## Considerations
 - Currently there is no concept of a `tool` (compiler, linker, etc). Those values can be hard coded
   in C++ for now, but kept in one place (aka. a config structure/class) so we can fill it with 
   dynamic values later
 - The values for these tools can be values that will work to compile most C++ on linux, like those
   found in `build/gen.py`
 - In oder to map a source file name to a specific tool, a mapping from extenstensions to a specific
   tool nees to be created, e.g.:
   - `.c` -> `cc` tool
   - `.cc` or `.cpp` -> `cxx` tool
   - `.h` -> no tool
 - The goal references variables, that aren't set currently, it may be requirement to set these
   before being able to generate ninja output
 - Potential improvements to `basic/formatter.h` may be neccesary for output file generation
 - Currently there is no behavioral test setup, in case this is deemed neccessary to validate
   generated outputs that might need to be built on top of `basic/test.h`
 - `TargetNode` will need a build-root context, which should probably be storead as a `Path` to 
   reduce the amount of self referential types
 - `ConfigNode` will need a build-root context, which should probably be storead as a `Path` to 
   reduce the amount of self referential types
 - For implemenation and behaviour testing, having multiple output directories might be neccessary
   - As output directories could contain configuration `.gn` files, with specific inputs testing
     different circumstances
   - This would require some simple CLI parsing, supported by lightweight `basic/getopts.c`
 - Regeneration is not a concern either, we will just do a full generation every time we run
 - Calculate effective flags after `resolve_node_tree` 
   - merge flags from `ConfigNode`s into `TargetNode`s in order
   - variables like `deps`, `libs` and `ldflags` from static-library/source-set targets neeed to be
     (effectively) propagated up the dpenednecy chain until a shared-library/executable target
     boundary
   - dependency cycles `dep_a -> dep_b -> dep_a` need to be detected and cause an error
 - The semantics of GN's `public*` variables can be disregraded (e.g. `deps` behave exactly like 
   `public_deps`)
 - Special gn dependencies like `data_deps` can be disregraded
 - Transitive Link Closure
   - The basic idea for now is too **just repeat an archive** during link closure, if possible
   - It is very plausible this doesn't work for source-sets, and I currently don't know a solution
     to that
   - As long as the propagations for static-library targets are considered, a DFS over all reachable
     targets should be fine for now

## Implementation
 - The actual ninja file generation can be done in mostly one class, it depends on
   - the current build configuration (the tools used, etc.)
   - all the discovered targets
 - There is no dependency no the builder, we can get a vector of all of the `const TargetNode*` from
   the builder, then run generation
 - For testing run against the fixture at `tests/simple-build`, which can be modified and extend to
   test specific implmentation details
 - Logical tests can be implemented in the `tests/` directory using the lightweight test framework 
   in `basic/test.h` and `build/gen.py`
 - Use seperate branches for tasks as needed, squash merge into one branch at the end for human
   review

## Notes
 - the `gn` command is always in path, also the `.gn` and `build/` directory can be copied from the 
   [gn example build](https://gn.googlesource.com/gn/+/refs/heads/main/examples/simple_build) into
   the `tests/simple-build` and `gn gen ...` will just work, for a reference of a successful build
 - gnarl does *NOT* require a GN-like `BUILDCONFIG`, and will never do so! As the goal aren't 
   hermetic builds
 - gnarl needs a top-level `.gnarl` file, it runs first. All the values in that file will become
   globals for downstream files. This is mostly for stubbing gn varialbes that we currently don't 
   have (e.g. `current_os`) or will never have (like `current_toolchain`)
 - with that in mind, take few inspirations especially from GN source, as the goal don't exactly
   align

