#!/usr/bin/env python3

import pathlib
import shutil
import subprocess
import sys


ROOT = pathlib.Path(__file__).resolve().parents[1]
CLI = pathlib.Path(sys.argv[1]).resolve()


def run(args, cwd):
    return subprocess.run(
        [str(CLI), *args],
        cwd=cwd,
        capture_output=True,
        text=True,
        check=False,
    )


fixture = ROOT / "tests" / "cli-fixture"
for arguments in (["help"], ["--help"], ["-h"]):
    result = run(arguments, fixture)
    assert result.returncode == 0, (arguments, result.stderr)
    assert "gnarl gen <build-dir>" in result.stdout
    assert result.stderr == ""

usage_errors = (
    ([], "missing command"),
    (["bad-command"], "unknown command"),
    (["--verbose"], "unknown option"),
    (["gen"], "missing required <build-dir>"),
    (["gen", ""], "<build-dir> must not be empty"),
    (["gen", "out", "extra"], "unexpected extra argument"),
)
for arguments, explanation in usage_errors:
    result = run(arguments, fixture)
    assert result.returncode == 1, (arguments, result.returncode)
    assert "Usage:" in result.stderr, (arguments, result.stderr)
    assert explanation in result.stderr, (arguments, result.stderr)
    assert result.stdout == ""

build_dir = ROOT / "out" / "gnarl-cli-test-build"
shutil.rmtree(build_dir, ignore_errors=True)
relative_build_dir = pathlib.Path(
    "..", "..", "out", "gnarl-cli-test-build", "..", "gnarl-cli-test-build"
)
result = run(["gen", str(relative_build_dir)], fixture)
assert result.returncode == 0, result.stderr
assert result.stdout == ""
assert result.stderr == ""
manifest = (build_dir / "build.ninja").read_text(encoding="utf-8")
assert "rule gnarl_regen\n" in manifest
assert "build build.ninja: gnarl_regen" in manifest

for overlapping_dir in (".", ".."):
    result = run(["gen", overlapping_dir], fixture)
    assert result.returncode == 1
    assert "must not overlap the source root" in result.stderr
    assert result.stdout == ""

invalid_fixture = ROOT / "tests" / "cli-error-fixture"
result = run(["gen", str(build_dir)], invalid_fixture)
assert result.returncode == 1
assert "ERROR at " in result.stderr
assert "expected source-aware diagnostic" in result.stderr
assert result.stdout == ""

print("CLI subprocess tests passed")
