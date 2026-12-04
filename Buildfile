
includes += ["./src"]
cflags += ["--gcc-install-dir=/usr/lib/gcc/x86_64-linux-gnu/13"]

static_library(
    name = 'gnarl_lib',
    sources = [
        'src/workspace.cc',
        'src/error.cc',
        'src/assertions.cc',
        'src/commandline.cc',
        'src/lexer.cc',
        'src/parser.cc',
        'src/nodes.cc',
        'src/value.cc',
        'src/scope.cc',
        'src/file_scope.cc',
        'src/evaluate.cc',
        'src/literals.cc',
        'src/functions.cc',
        'src/input_file.cc',
        'src/format.cc',
        'src/integer.cc',
        'src/path_io.cc',
        'src/file_manager.cc',
        'src/import_manager.cc',
        'src/template.cc',
    ],
)

executable(
    name = 'gnarl',
    sources = [ 'src/gnarl.cc', 'src/main.cc' ],
    deps = [ ':gnarl_lib' ],
)

