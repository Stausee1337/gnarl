#!/usr/bin/env python3

import os
import shutil
import sys
import time
from pathlib import Path

from behavior_harness import run_binary, run_command, run_ninja_build, run_ninja_dry_run


ROOT = Path(__file__).resolve().parents[1]
CLI = Path(sys.argv[1]).resolve()
WORK = ROOT / "tests" / f"task9-positive-{os.getpid()}"
SOURCE = WORK / "source"
BUILD = WORK / "build"


def assert_contains_in_order(text, fragments):
    offset = 0
    for fragment in fragments:
        found = text.find(fragment, offset)
        assert found >= 0, (fragment, text)
        offset = found + len(fragment)


def run():
    if WORK.exists():
        shutil.rmtree(WORK)
    shutil.copytree(ROOT / "tests" / "fixtures" / "mvp_e2e", SOURCE)
    BUILD.mkdir(parents=True)

    generated = run_command([CLI, "gen", BUILD], cwd=SOURCE)
    generated.assert_exit_code(0)
    assert generated.stdout == "", generated.diagnostics()
    assert generated.stderr == "", generated.diagnostics()

    expected_generated = {
        "build.ninja",
        "out/app.ninja",
        "out/core.ninja",
        "out/data.ninja",
        "out/foundation.ninja",
        "out/plain_left.ninja",
        "out/plain_right.ninja",
        "out/shared.ninja",
    }
    for target, sources in {
        "app": ("src/app.main.o",),
        "core": ("src/core.core.o",),
        "data": ("src/data.tool.o",),
        "foundation": ("src/foundation.foundation.o",),
        "plain_left": ("src/plain_left.plain.o",),
        "plain_right": ("src/plain_right.plain.o",),
        "shared": ("src/shared.shared.o", "one/shared.same.o", "two/shared.same.o"),
    }.items():
        expected_generated.update(f"out/{path}" for path in sources)
    expected_generated.update(
        {"out/libcore.a", "out/libfoundation.a", "out/app"}
    )
    expected_fragments = {
        "build.ninja",
        "out/app.ninja",
        "out/core.ninja",
        "out/data.ninja",
        "out/foundation.ninja",
        "out/plain_left.ninja",
        "out/plain_right.ninja",
        "out/shared.ninja",
    }
    actual_generated = {
        path.relative_to(BUILD).as_posix()
        for path in BUILD.rglob("*")
        if path.is_file()
    }
    assert actual_generated == expected_fragments, (actual_generated, expected_fragments)

    manifest = (BUILD / "build.ninja").read_text(encoding="utf-8")
    assert "command = clang $flags -MMD -MF $out.d -MQ $out -c $in -o $out" in manifest
    assert "command = clang++ $flags -MMD -MF $out.d -MQ $out -c $in -o $out" in manifest
    assert "depfile = $out.d" in manifest
    assert "command = ar rcs $out $in" in manifest
    assert "command = clang++ $ldflags $in $libs -o $out" in manifest
    assert_contains_in_order(
        manifest,
        (
            "subninja out/app.ninja",
            "subninja out/core.ninja",
            "subninja out/data.ninja",
            "subninja out/foundation.ninja",
            "subninja out/plain_left.ninja",
            "subninja out/plain_right.ninja",
            "subninja out/shared.ninja",
        ),
    )

    app_fragment = (BUILD / "out" / "app.ninja").read_text(encoding="utf-8")
    assert (
        "build out/app: gnarl_link out/src/app.main.o out/libcore.a "
        "out/libfoundation.a out/src/shared.shared.o out/one/shared.same.o "
        "out/two/shared.same.o || out/src/data.tool.o"
    ) in app_fragment
    assert "ldflags = '-Wl,--as-needed' '-nostdlib++' '-L" in app_fragment
    assert "libs = '-lm'" in app_fragment
    assert "input_args =" not in app_fragment
    assert "output_arg =" not in app_fragment
    assert_contains_in_order(
        app_fragment,
        (
            "ldflags = '-Wl,--as-needed' '-nostdlib++' '-L",
            "libs = '-lm'",
        ),
    )
    assert "build out/app: gnarl_link" in app_fragment
    app_compile = app_fragment.split("build out/src/app.main.o:", 1)[1].split(
        "\n\n", 1
    )[0]
    assert_contains_in_order(
        app_compile,
        ("'-DORDER_A=1'", "'-DORDER_B=1'", "'-DORDER_D=1'"),
    )
    assert_contains_in_order(
        app_compile,
        ("'-DPRIVATE_VALUE=2'", "'-DPUBLIC_VALUE=3'"),
    )

    core_fragment = (BUILD / "out" / "core.ninja").read_text(encoding="utf-8")
    assert "build out/libcore.a: gnarl_archive out/src/core.core.o || " \
        "out/src/foundation.foundation.o out/libfoundation.a " \
        "out/src/shared.shared.o out/one/shared.same.o out/two/shared.same.o" \
        in core_fragment
    assert "input_args =" not in core_fragment
    assert "output_arg =" not in core_fragment

    for generated_fragment in (BUILD / "out").glob("*.ninja"):
        fragment = generated_fragment.read_text(encoding="utf-8")
        for redundant_binding in (
            "object_arg =",
            "source_arg =",
            "depfile_arg =",
            "output_arg =",
            "input_args =",
        ):
            assert redundant_binding not in fragment, (
                redundant_binding,
                generated_fragment,
            )

    shared_fragment = (BUILD / "out" / "shared.ninja").read_text(encoding="utf-8")
    shared_cc = shared_fragment.split("build out/src/shared.shared.o:", 1)[1].split(
        "\n\n", 1
    )[0]
    shared_c = shared_fragment.split("build out/one/shared.same.o:", 1)[1].split(
        "\n\n", 1
    )[0]
    assert_contains_in_order(
        shared_cc,
        ("'-DORDER_A=1'", "'-DORDER_B=1'", "'-DORDER_C=1'", "'-DCC_ONLY=1'"),
    )
    assert "'-DC_ONLY=1'" not in shared_cc
    assert "'-DCC_ONLY=1'" not in shared_c
    assert "'-DC_ONLY=1'" in shared_c
    assert "build out/one/shared.same.o:" in shared_fragment
    assert "build out/two/shared.same.o:" in shared_fragment

    dry_run = run_ninja_dry_run(BUILD, targets=("out/app",))
    dry_run.assert_exit_code(0)
    assert "CXX out/src/app.main.o" in dry_run.stdout
    assert "AR out/libcore.a" in dry_run.stdout
    assert "LINK out/app" in dry_run.stdout
    assert "CC out/src/data.tool.o" in dry_run.stdout
    assert "CXX out/src/plain_left.plain.o" not in dry_run.stdout

    built = run_ninja_build(BUILD, targets=("out/app",))
    built.assert_exit_code(0)
    assert_contains_in_order(
        built.stdout,
        ("CC out/src/data.tool.o", "LINK out/app"),
    )
    assert (BUILD / "out" / "src" / "data.tool.o").is_file()
    assert not (BUILD / "out" / "src" / "plain_left.plain.o").exists()
    run_binary(BUILD / "out" / "app", expected_exit_code=0)

    all_targets = run_ninja_build(BUILD)
    all_targets.assert_exit_code(0)
    assert "CXX out/src/plain_left.plain.o" in all_targets.stdout
    assert "CXX out/src/plain_right.plain.o" in all_targets.stdout
    materialized = {
        path.relative_to(BUILD).as_posix()
        for path in BUILD.rglob("*")
        if path.is_file() and not path.name.endswith(".d")
        and path.name not in {".ninja_log", ".ninja_deps"}
    }
    assert materialized == expected_generated, (materialized, expected_generated)

    stale = BUILD / "out" / "stale.ninja"
    stale.write_text("retain generated data\n", encoding="utf-8")
    for changed_file, replacement in (
        (
            SOURCE / ".gnarl",
            'current_os = "linux"\nunused_root_value = "after"\n',
        ),
        (
            SOURCE / "BUILD.gn",
            (SOURCE / "BUILD.gn").read_text(encoding="utf-8") + "\n# updated build file\n",
        ),
        (
            SOURCE / "build_settings.gn",
            'unused_build_setting = "after"\n',
        ),
    ):
        time.sleep(1.05)
        changed_file.write_text(replacement, encoding="utf-8")
        regenerated = run_ninja_build(BUILD)
        regenerated.assert_exit_code(0)
        regenerated.assert_stdout_contains("Regenerating build.ninja")
        assert stale.read_text(encoding="utf-8") == "retain generated data\n"

    time.sleep(1.05)
    header = SOURCE / "src" / "shared.h"
    header.write_text(
        header.read_text(encoding="utf-8") + "\n/* compiler dependency check */\n",
        encoding="utf-8",
    )
    header_build = run_ninja_build(BUILD)
    header_build.assert_exit_code(0)
    assert "Regenerating build.ninja" not in header_build.stdout
    assert "CXX out/src/app.main.o" in header_build.stdout
    assert "LINK out/app" in header_build.stdout
    assert "CXX out/src/plain_left.plain.o" not in header_build.stdout
    assert stale.read_text(encoding="utf-8") == "retain generated data\n"
    explicit = run_command([CLI, "gen", BUILD], cwd=SOURCE)
    explicit.assert_exit_code(0)
    assert explicit.stdout == ""
    assert explicit.stderr == ""
    assert stale.read_text(encoding="utf-8") == "retain generated data\n"

    special_source = WORK / "ninja writer source"
    special_build = WORK / "ninja writer build $'"
    shutil.copytree(ROOT / "tests" / "fixtures" / "ninja_writer", special_source)
    special_generation = run_command([CLI, "gen", special_build], cwd=special_source)
    special_generation.assert_exit_code(0)
    special_object = "out/source space/objects.odd$#colon:name'file.o"
    special_build_result = run_ninja_build(special_build, targets=(special_object,))
    special_build_result.assert_exit_code(0)
    assert (special_build / special_object).is_file()

    print("Gnarl MVP positive subprocess tests passed")


try:
    run()
finally:
    if WORK.exists():
        shutil.rmtree(WORK)
