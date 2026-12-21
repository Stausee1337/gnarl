# MVP contract over the first gnarl version

## Supported nodes / targets
- config
- executable
- source_set
- static_library

## Supported variables
- cflags
- cflags_c
- cflags_cc
- defines
- include_dirs
- ldflags
- lib_dirs
- libs
- deps
- public_deps
- configs
- public_configs
- sources
- any other variables are unsupported and are ignored

## Supported source files and compilers
- Gnarl supports C and C++ sources
- The `cc` compiler compiles sources in the C programming language with a source extension of `.c`
- The `cxx` compiler compiles sources in the C++ programming language with a source extension of `.cc` or `.cpp`
- Files of other source extensions are ignored

## Build config class
- The BuildConfig class ("dataclass") provides build relevant values
- `Path m_root_build_dir;` -- the build directory, were gnarl writes its outputs; obtained from command line
- `Path m_root_out_dir;` -- the directory for compiler outputs; `m_root_build_dir + "/out"`
- `Path m_root_gen_dir;` -- the directory for compiler outputs; `m_root_build_dir + "/gen"`
- `Tool m_link;` -- the executable linker
- `Tool m_alink;` -- the static library linker / archive bundler
- `Tool m_cc_compiler;` -- the C compiler
- `Tool m_cxx_compiler;` -- the C++ compiler
- The `Tool` struct is described later

## Output directory structure
- `root_build_dir` contains the top-level `build.ninja` and the result of any executable targets
- The directory structure of `root_out_dir` resembels the source directory structure
- Compiler outputs are to be placed under `root_out_dir`
- Targets are translated into ninja files files with the same name
- E.g. a target `foo` in `//BUILD.gn` will generate the output file `$root_out_dir/foo.ninja`
- The target name is concatenated before the output file name, separated by a dot (`.`)
- E.g. a file `//src/main.cc` in target `foo` will generate the object file `$root_out_dir/src/foo.main.o`
- Output names cannot be customized, but are derived from the `sources` variable by these rules

### Example
- Consider the fixture at `tests/simple-build`
  - The command looked like `gnarl gen build`
  - The `root_build_dir = "//build"`
  - `ninja -C build` has been run
  - The minimal directory structure looks like this
```
build
├── build.ninja
├── out
│   ├── simple.ninja
│   ├── static_lib.ninja
│   ├── src
│   │   ├── simple.main.o
│   │   └── static_lib.static-lib.o
│   ├── third_party
│   │   └── foo
│   │       ├── foo.ninja
│   │       └── foo.foo.o
│   └── libstatic_lib.a
└── simple
```

## Ninja output format
- Ninja rules expect variables, which are resolved to global defaults or build statement level defines or overrides
- These are formatted into strings using `${varname}` syntax
- Rules can use variables in their commands, like `cflags_c` for the `cc` rule and `cflags_cc` for the `cxx` rule

### Targets
- Gnarl generates one Ninja file per target
- Target-level configuration variables (like `ldflags`) compile into Ninja file-level globals
- All paths in Ninja files are rebased relative to `root_build_dir`
- Individual `sources` are translated into Ninja `build` statements
- Which tool (Ninja rule) to use is chosen based on the source file exension
- Actual (input) dependencies like source, object, archive and library files are represented as input build edges
- Abstract dependencies, especially source set, are represented by phony rules tacked on as order-only dependencies by `||`

### Tools 
- The `Tool` fat struct is a one-to-one these equivalent of a Ninja `rule`
- All tools are hardcoded on a C++ level to the in MVP supported tools
- All tools specify `command` and `description` variables
- Some tools like `cc` additionally specify variables like `depfile`
- Those are hardcoded to the following
  - Alink: `ar rcs`
  - Link: `clang++`
  - C compiler: `clang`
  - C++ compiler: `clang++`
- C and C++ comilers produce object files with the `.o` extension
- Alink produces archive files with a `lib`-prefix and the `.a` extension
- Link porduces ELF files with a `lib`-prefix and a `.so` extension

## Gnarl path semantics
- The source root is the directory with the `.gnarl` file
- Paths starting with `//` are considered source-root absolute
- Paths starting with only `/` are considered system absolute
- Paths starting with none of these characters are cosidered relative to their current build root

## What is explicitly not in this gnarl MVP
- There are no toolchains, expected is a host and target linux environment
- Tools like `clang`, `clang++` and `ar` are expected to be present
- Nested configs are not supported (so `config` blocks within `config` blocks)
- `complete_static_lib` and `all_dependent_configs` are ignored
- The shell platform is the POSIX default sh/bash
- CLI is specified in Task 2 and writes one build directory per invocation
- Regeneration is not incremental, the entire build dir is rewritten every time gnarl runs.
- Build order is mostly determined by Ninja, and only influenced via dependency ordering

## Notes
- Validation preceeds the output generation step. There should be no soft during generation, to avoid writing only partial output.

