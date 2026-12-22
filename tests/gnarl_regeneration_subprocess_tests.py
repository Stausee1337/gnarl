#!/usr/bin/env python3

import os
import shutil
import sys
import time
from pathlib import Path

from behavior_harness import run_command, run_ninja_build, run_ninja_dry_run


ROOT = Path(__file__).resolve().parents[1]
CLI = Path(sys.argv[1]).resolve()
TEST_RUN_ID = str(os.getpid())
WORK = ROOT / "tests" / f"task8 regeneration $# work-{TEST_RUN_ID}"
SOURCE = WORK / "source"
BUILD = ROOT / "tests" / f"task8 regeneration $# build-{TEST_RUN_ID}"


def check_inputs(manifest):
    source_files = (
        ".gnarl",
        "gnarl_defs.gn",
        "nested/gnarl_flags.gn",
        "BUILD.gn",
        "build_defs.gn",
        "nested/build_flags.gn",
        "sub/BUILD.gn",
        "shared/sub_defs.gn",
        "shared/nested/sub_settings.gn",
    )
    expected = sorted(
        (Path("..") / WORK.name / "source" / path).as_posix() for path in source_files
    )

    def escape_path(path):
        return path.replace("$", "$$").replace(" ", "$ ").replace(":", "$:")

    edge = next(
        line for line in manifest.splitlines()
        if line.startswith("build build.ninja: gnarl_regen")
    )
    actual = edge.split(": gnarl_regen ", 1)[1]
    escaped_expected = " ".join(escape_path(path) for path in expected)
    assert actual == escaped_expected, (actual, escaped_expected)


def run():
    if WORK.exists():
        shutil.rmtree(WORK)
    if BUILD.exists():
        shutil.rmtree(BUILD)
    shutil.copytree(ROOT / "tests" / "fixtures" / "regeneration", SOURCE)
    BUILD.mkdir()

    generated = run_command([CLI, "gen", BUILD], cwd=SOURCE)
    generated.assert_exit_code(0)
    manifest_path = BUILD / "build.ninja"
    manifest = manifest_path.read_text(encoding="utf-8")
    check_inputs(manifest)
    assert f"cd '{str(SOURCE).replace('$', '$$')}'" in manifest
    assert f"gen '{str(BUILD).replace('$', '$$')}'" in manifest
    assert "build.ninja.d" not in manifest

    dry_run = run_ninja_dry_run(BUILD)
    dry_run.assert_exit_code(0)
    assert "Regenerating build.ninja" not in dry_run.stdout

    stale_path = BUILD / "out" / "stale.ninja"
    stale_path.write_text("retain stale generated Ninja data\n", encoding="utf-8")
    first_build = run_ninja_build(BUILD)
    first_build.assert_exit_code(0)
    assert (BUILD / "out" / "archive.main.o").is_file()
    assert (BUILD / "out" / "libarchive.a").is_file()
    assert (BUILD / "out" / "sub" / "sub_lib.sub.o").is_file()

    time.sleep(1.05)
    changed_import = SOURCE / "shared" / "nested" / "sub_settings.gn"
    changed_import.write_text('unused_sub_setting = "changed"\n', encoding="utf-8")
    regenerated = run_ninja_build(BUILD)
    regenerated.assert_exit_code(0)
    assert "Regenerating build.ninja" in regenerated.stdout, regenerated.diagnostics()
    assert stale_path.read_text(encoding="utf-8") == "retain stale generated Ninja data\n"

    time.sleep(1.05)
    source = SOURCE / "main.cc"
    source.write_text(
        '#include "main.h"\n\nint main() {\n    return main_value() + 1;\n}\n',
        encoding="utf-8",
    )
    source_build = run_ninja_build(BUILD)
    source_build.assert_exit_code(0)
    assert "Regenerating build.ninja" not in source_build.stdout
    assert "CXX out/archive.main.o" in source_build.stdout
    assert "AR out/libarchive.a" in source_build.stdout
    assert "CXX out/sub/sub_lib.sub.o" not in source_build.stdout

    time.sleep(1.05)
    (SOURCE / "main.h").write_text(
        "inline int main_value() {\n    return 1;\n}\n", encoding="utf-8"
    )
    header_build = run_ninja_build(BUILD)
    header_build.assert_exit_code(0)
    assert "Regenerating build.ninja" not in header_build.stdout
    assert "CXX out/archive.main.o" in header_build.stdout
    assert "AR out/libarchive.a" in header_build.stdout
    assert "CXX out/sub/sub_lib.sub.o" not in header_build.stdout

    invalid_source = WORK / "invalid-source"
    shutil.copytree(ROOT / "tests" / "cli-error-fixture", invalid_source)
    invalid_build = WORK / "invalid-build"
    (invalid_build / "out").mkdir(parents=True)
    sentinel_manifest = invalid_build / "build.ninja"
    sentinel_manifest.write_text("preexisting manifest\n", encoding="utf-8")
    stale_output = invalid_build / "out" / "stale.ninja"
    stale_output.write_text("preexisting output\n", encoding="utf-8")
    invalid = run_command([CLI, "gen", invalid_build], cwd=invalid_source)
    assert invalid.returncode != 0, invalid.diagnostics()
    invalid.assert_stderr_contains("expected source-aware diagnostic")
    assert sentinel_manifest.read_text(encoding="utf-8") == "preexisting manifest\n"
    assert stale_output.read_text(encoding="utf-8") == "preexisting output\n"

    print("Gnarl regeneration subprocess tests passed")


try:
    run()
finally:
    if WORK.exists():
        shutil.rmtree(WORK)
    if BUILD.exists():
        shutil.rmtree(BUILD)
