#!/usr/bin/env python3

import pathlib
import subprocess
import sys
import tempfile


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

for same_directory in (".", "./nested/..", "../cli-fixture"):
    result = run(["gen", same_directory], fixture)
    assert result.returncode == 1, (same_directory, result.stderr)
    assert "build directory must not be the source root" in result.stderr
    assert "overlap" not in result.stderr
    assert result.stdout == ""

with tempfile.TemporaryDirectory(prefix="gnarl-cli-nested-", dir=fixture) as temp:
    nested_build = pathlib.Path(temp) / "build"
    result = run(["gen", str(nested_build)], fixture)
    assert result.returncode == 0, result.stderr
    assert result.stdout == ""
    assert result.stderr == ""
    manifest = (nested_build / "build.ninja").read_text(encoding="utf-8")
    assert "rule gnarl_regen\n" in manifest
    assert "build build.ninja: gnarl_regen" in manifest

with tempfile.TemporaryDirectory(prefix="gnarl-cli-external-", dir=ROOT / "out") as temp:
    external_build = pathlib.Path(temp) / "build"
    equivalent_external_build = external_build.parent / "unused" / ".." / "build"
    result = run(["gen", str(equivalent_external_build)], fixture)
    assert result.returncode == 0, result.stderr
    assert result.stdout == ""
    assert result.stderr == ""
    manifest = (external_build / "build.ninja").read_text(encoding="utf-8")
    assert "rule gnarl_regen\n" in manifest
    assert "build build.ninja: gnarl_regen" in manifest

invalid_fixture = ROOT / "tests" / "cli-error-fixture"
with tempfile.TemporaryDirectory(prefix="gnarl-cli-error-", dir=ROOT / "out") as temp:
    result = run(["gen", str(pathlib.Path(temp) / "build")], invalid_fixture)
    assert result.returncode == 1
    assert "ERROR at " in result.stderr
    assert "expected source-aware diagnostic" in result.stderr
    assert result.stdout == ""

print("CLI subprocess tests passed")
