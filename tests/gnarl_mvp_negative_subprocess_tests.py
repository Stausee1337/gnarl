#!/usr/bin/env python3

import os
import shutil
import sys
from pathlib import Path

from behavior_harness import run_command


ROOT = Path(__file__).resolve().parents[1]
CLI = Path(sys.argv[1]).resolve()
WORK = ROOT / "tests" / f"task9-negative-{os.getpid()}"
DEFAULT_SOURCE = 'int main(void) { return 0; }\n'


def create_case(name, build_files, sources=(), setup=None):
    case = WORK / name
    source = case / "source"
    build = case / "build"
    source.mkdir(parents=True)
    build.mkdir()
    (source / ".gnarl").write_text('current_os = "linux"\n', encoding="utf-8")
    for path, contents in build_files.items():
        file_path = source / path
        file_path.parent.mkdir(parents=True, exist_ok=True)
        file_path.write_text(contents, encoding="utf-8")
    for path, contents in sources:
        file_path = source / path
        file_path.parent.mkdir(parents=True, exist_ok=True)
        file_path.write_text(contents, encoding="utf-8")
    if setup is not None:
        setup(source, case)

    sentinel = build / "build.ninja"
    sentinel.write_text("preexisting manifest\n", encoding="utf-8")
    stale = build / "out" / "stale.ninja"
    stale.parent.mkdir()
    stale.write_text("preexisting generated data\n", encoding="utf-8")
    return source, build, sentinel, stale


def assert_failure(case, expected, *, status=None):
    source, build, sentinel, stale = case
    result = run_command([CLI, "gen", build], cwd=source)
    assert result.returncode != 0, result.diagnostics()
    if status is not None:
        result.assert_exit_code(status)
    assert result.stdout == "", result.diagnostics()
    result.assert_stderr_contains(expected)
    result.assert_stderr_contains("ERROR at ")
    result.assert_stderr_contains("BUILD.gn:")
    assert sentinel.read_text(encoding="utf-8") == "preexisting manifest\n"
    assert stale.read_text(encoding="utf-8") == "preexisting generated data\n"


def target(sources='["main.c"]', extra=""):
    return (
        'executable("app") {\n'
        f"  sources = {sources}\n"
        f"{extra}"
        "}\n"
    )


def run():
    if WORK.exists():
        shutil.rmtree(WORK)
    WORK.mkdir()

    cases = (
        (
            "unsupported-target",
            {'BUILD.gn': 'shared_library("shared") { sources = ["main.c"] }\n'},
            (("main.c", DEFAULT_SOURCE),),
            "Unsupported target kind",
        ),
        (
            "unknown-field",
            {'BUILD.gn': target(extra='  inputs = ["main.c"]\n')},
            (("main.c", DEFAULT_SOURCE),),
            "Unsupported variable 'inputs'",
        ),
        (
            "inapplicable-schema-field",
            {
                "BUILD.gn": 'config("bad") { sources = ["main.c"] }\n',
            },
            (("main.c", DEFAULT_SOURCE),),
            "Unsupported variable 'sources'",
        ),
        (
            "wrong-schema-type",
            {'BUILD.gn': target(sources='"main.c"')},
            (("main.c", DEFAULT_SOURCE),),
            "This is not a list",
        ),
        (
            "missing-label",
            {
                "BUILD.gn": target(extra='  deps = [":absent"]\n'),
            },
            (("main.c", DEFAULT_SOURCE),),
            "Missing node 'absent'",
        ),
        (
            "escaping-label",
            {
                "BUILD.gn": target(extra='  deps = ["../../outside:target"]\n'),
            },
            (("main.c", DEFAULT_SOURCE),),
            "The build root escapes the source root",
        ),
        (
            "target-cycle",
            {
                "BUILD.gn": (
                    'source_set("a") {\n  sources = ["main.c"]\n  deps = [":b"]\n}\n'
                    'source_set("b") {\n  sources = ["main.c"]\n  deps = [":a"]\n}\n'
                    'executable("app") {\n  sources = ["main.c"]\n  deps = [":a"]\n}\n'
                ),
            },
            (("main.c", DEFAULT_SOURCE),),
            "Target dependency cycle: //:a -> //:b -> //:a",
        ),
        (
            "config-cycle",
            {
                "BUILD.gn": (
                    'config("a") { configs = [":b"] }\n'
                    'config("b") { configs = [":a"] }\n'
                    'executable("app") {\n'
                    '  sources = ["main.c"]\n'
                    '  configs = [":a"]\n'
                    "}\n"
                ),
            },
            (("main.c", DEFAULT_SOURCE),),
            "Config composition cycle: //:a -> //:b -> //:a",
        ),
        (
            "unsupported-extension",
            {'BUILD.gn': target(sources='["main.txt"]')},
            (("main.txt", "not a compiler source\n"),),
            "Unsupported source extension '.txt'",
        ),
        (
            "missing-source",
            {'BUILD.gn': target(sources='["missing.c"]')},
            (),
            "Source path does not exist: '//missing.c'",
        ),
        (
            "source-outside-root",
            None,
            (),
            "Source path escapes the canonical source root",
        ),
        (
            "header-symlink-escape",
            {'BUILD.gn': target(sources='["escape.h"]')},
            (),
            "Source path escapes the canonical source root",
        ),
        (
            "duplicate-source-spelling",
            {
                "BUILD.gn": (
                    'source_set("duplicate") {\n'
                    '  sources = ["main.c", "./main.c"]\n'
                    "}\n"
                ),
            },
            (("main.c", DEFAULT_SOURCE),),
            "duplicate file in this target",
        ),
        (
            "duplicate-source-symlink",
            {
                "BUILD.gn": (
                    'source_set("duplicate") {\n'
                    '  sources = ["main.c", "alias.c"]\n'
                    "}\n"
                ),
            },
            (("main.c", DEFAULT_SOURCE),),
            "duplicate file in this target",
        ),
        (
            "duplicate-object-output",
            {
                "BUILD.gn": (
                    'source_set("same") {\n  sources = ["//src/main.c"]\n}\n'
                    'executable("app") {\n'
                    '  sources = ["main.c"]\n'
                    '  deps = [":same", "//sub:same"]\n'
                    "}\n"
                ),
                "sub/BUILD.gn": (
                    'source_set("same") {\n  sources = ["//src/main.c"]\n}\n'
                ),
            },
            (("src/main.c", DEFAULT_SOURCE), ("main.c", DEFAULT_SOURCE)),
            "Duplicate generated output",
        ),
        (
            "output-prefix-collision",
            {
                "BUILD.gn": (
                    'executable("foo") {\n'
                    '  sources = ["main.c"]\n'
                    '  deps = ["//foo:child"]\n'
                    "}\n"
                ),
                "foo/BUILD.gn": (
                    'source_set("child") {\n  sources = ["//src/main.c"]\n}\n'
                ),
            },
            (("main.c", DEFAULT_SOURCE), ("src/main.c", DEFAULT_SOURCE)),
            "Generated file/directory path conflict",
        ),
        (
            "invalid-target-name",
            {
                "BUILD.gn": 'source_set("bad.name") { sources = ["main.c"] }\n',
            },
            (("main.c", DEFAULT_SOURCE),),
            "Invalid target identity '//:bad.name'",
        ),
        (
            "invalid-dependency-kind",
            {
                "BUILD.gn": (
                    'executable("tool") {\n  sources = ["main.c"]\n}\n'
                    'executable("app") {\n'
                    '  sources = ["main.c"]\n'
                    '  deps = [":tool"]\n'
                    "}\n"
                ),
            },
            (("main.c", DEFAULT_SOURCE),),
            "Invalid deps edge",
        ),
    )

    for name, build_files, sources, expected in cases:
        setup = None
        if name == "source-outside-root":
            outside = WORK / "outside.c"
            outside.write_text(DEFAULT_SOURCE, encoding="utf-8")
            source_text = target(sources=f'["{outside}"]')
            build_files = {"BUILD.gn": source_text}
        elif name == "header-symlink-escape":
            def setup_header(source, case):
                (case / "outside.h").write_text("#pragma once\n", encoding="utf-8")
                (source / "escape.h").symlink_to(case / "outside.h")

            setup = setup_header
        elif name == "duplicate-source-symlink":
            def setup_duplicate(source, case):
                (source / "alias.c").symlink_to(source / "main.c")

            setup = setup_duplicate
        case = create_case(name, build_files, sources, setup)
        assert_failure(case, expected)

    source = WORK / "same-directory-build" / "source"
    source.mkdir(parents=True)
    (source / ".gnarl").write_text("", encoding="utf-8")
    (source / "BUILD.gn").write_text("", encoding="utf-8")
    for same_directory in (".", "./nested/..", "../source"):
        same = run_command([CLI, "gen", same_directory], cwd=source)
        same.assert_exit_code(1)
        same.assert_stderr_contains("build directory must not be the source root")
        assert "overlap" not in same.stderr, same.diagnostics()
        assert same.stdout == "", same.diagnostics()

    print("Gnarl MVP negative subprocess tests passed")


try:
    run()
finally:
    if WORK.exists():
        shutil.rmtree(WORK)
