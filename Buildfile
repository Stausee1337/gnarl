
includes += ["./modules"]
cflags += ["--gcc-install-dir=/usr/lib/gcc/x86_64-linux-gnu/13"]

static_library(
    name = 'basic',
    sources = [
        'modules/basic/assertions.cc',
        'modules/basic/format.cc',
        'modules/basic/integer.cc',
        'modules/basic/string.cc',
        'modules/basic/getopts.cc',
        'modules/basic/test.cc',
    ],
)

static_library(
    name = 'gnarl_lib',
    sources = [
        'modules/gnarl/workspace.cc',
        'modules/gnarl/error.cc',
        'modules/gnarl/lexer.cc',
        'modules/gnarl/parser.cc',
        'modules/gnarl/label.cc',
        'modules/gnarl/nodes.cc',
        'modules/gnarl/builder.cc',
        'modules/gnarl/build_nodes.cc',
        'modules/gnarl/target_output.cc',
        'modules/gnarl/link_plan.cc',
        'modules/gnarl/ninja_writer.cc',
        'modules/gnarl/graph_resolution.cc',
        'modules/gnarl/effective_configs.cc',
        'modules/gnarl/conversions.cc',
        'modules/gnarl/path_access.cc',
        'modules/gnarl/build_root.cc',
        'modules/gnarl/value.cc',
        'modules/gnarl/scope.cc',
        'modules/gnarl/evaluate.cc',
        'modules/gnarl/literals.cc',
        'modules/gnarl/functions.cc',
        'modules/gnarl/source_file.cc',
        'modules/gnarl/logical_path.cc',
        'modules/gnarl/template.cc',
    ],
)

executable(
    name = 'gnarl',
    sources = [ 'modules/gnarl/gnarl.cc' ],
    deps = [ ':gnarl_lib', ':basic' ],
)

test_executable(
    name = 'tests',
    sources = [
        'modules/basic/test_main.cc',
        'tests/basic_tests.cc',
        'tests/gnarl_cli_tests.cc',
        'tests/gnarl_conversion_tests.cc',
        'tests/gnarl_target_output_tests.cc',
        'tests/gnarl_graph_resolution_tests.cc',
        'tests/gnarl_effective_config_tests.cc',
        'tests/gnarl_link_plan_tests.cc',
        'tests/gnarl_ninja_writer_tests.cc',
        'tests/gnarl_path_access_tests.cc',
        'modules/basic/getopts_tests.cc',
    ],
    deps = [ ':basic', ':gnarl_lib' ],
)

