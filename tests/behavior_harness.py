"""Small subprocess and fixture helpers for behavioral build checks.

Run the harness self-tests with:
    python3 -m unittest discover -s tests -p 'behavior_harness_tests.py'

Required executables are never silently skipped. A missing command raises
MissingToolError; Ninja validation therefore fails when Ninja is unavailable.
"""

from __future__ import annotations

import os
import shlex
import shutil
import subprocess
import tempfile
from collections.abc import Mapping, Sequence
from contextlib import contextmanager
from dataclasses import dataclass
from pathlib import Path
from typing import Iterator


@dataclass(frozen=True)
class CommandResult:
    command: tuple[str, ...]
    cwd: Path
    returncode: int
    stdout: str
    stderr: str

    def diagnostics(self) -> str:
        return (
            f"Command {shlex.join(self.command)!r} in {str(self.cwd)!r} "
            f"returned {self.returncode}.\nstdout:\n{self.stdout}\nstderr:\n{self.stderr}"
        )

    def assert_exit_code(self, expected: int) -> None:
        if self.returncode != expected:
            raise AssertionError(
                f"{self.diagnostics()}\nExpected exit status: {expected}"
            )

    def assert_stdout_contains(self, expected: str) -> None:
        if expected not in self.stdout:
            raise AssertionError(
                f"{self.diagnostics()}\nExpected substring in stdout: {expected!r}"
            )

    def assert_stderr_contains(self, expected: str) -> None:
        if expected not in self.stderr:
            raise AssertionError(
                f"{self.diagnostics()}\nExpected substring in stderr: {expected!r}"
            )


class MissingToolError(FileNotFoundError):
    """Raised when a required command cannot be started."""


def run_command(
    command: Sequence[str],
    *,
    cwd: str | os.PathLike[str],
    env: Mapping[str, str] | None = None,
) -> CommandResult:
    """Run argv without a shell and capture the process status and output."""
    argv = tuple(str(argument) for argument in command)
    process_env = os.environ.copy()
    if env is not None:
        process_env.update(env)
    working_directory = Path(cwd)
    try:
        completed = subprocess.run(
            argv,
            cwd=working_directory,
            env=process_env,
            capture_output=True,
            text=True,
            errors="replace",
            check=False,
        )
    except FileNotFoundError as error:
        raise MissingToolError(
            f"Required executable {argv[0]!r} was not found"
        ) from error
    return CommandResult(
        argv,
        working_directory,
        completed.returncode,
        completed.stdout,
        completed.stderr,
    )


@contextmanager
def temporary_fixture(
    source_fixture: str | os.PathLike[str],
    *,
    parent: str | os.PathLike[str] | None = None,
) -> Iterator[Path]:
    """Yield a disposable copy of a fixture directory."""
    source = Path(source_fixture)
    with tempfile.TemporaryDirectory(prefix="gnarl-fixture-", dir=parent) as directory:
        destination = Path(directory)
        shutil.copytree(source, destination, dirs_exist_ok=True)
        yield destination


def assert_file(
    path: str | os.PathLike[str],
    *,
    expected_text: str | None = None,
    contains: str | Sequence[str] = (),
) -> None:
    """Assert a file exists and, optionally, matches or contains selected text."""
    file_path = Path(path)
    if not file_path.is_file():
        raise AssertionError(f"Expected file does not exist: {file_path}")
    expected_fragments = (contains,) if isinstance(contains, str) else contains
    if expected_text is None and not expected_fragments:
        return

    actual_text = file_path.read_text(encoding="utf-8")
    if expected_text is not None and actual_text != expected_text:
        raise AssertionError(
            f"Unexpected contents in {file_path}.\n"
            f"Expected:\n{expected_text}\nActual:\n{actual_text}"
        )
    for text in expected_fragments:
        if text not in actual_text:
            raise AssertionError(
                f"Expected {text!r} in {file_path}.\nActual:\n{actual_text}"
            )


def run_ninja(
    build_dir: str | os.PathLike[str],
    *,
    dry_run: bool = False,
    targets: Sequence[str] = (),
    ninja: str = "ninja",
    env: Mapping[str, str] | None = None,
) -> CommandResult:
    command = [ninja]
    if dry_run:
        command.append("-n")
    command.extend(targets)
    return run_command(command, cwd=build_dir, env=env)


def run_ninja_dry_run(
    build_dir: str | os.PathLike[str],
    *,
    targets: Sequence[str] = (),
    ninja: str = "ninja",
    env: Mapping[str, str] | None = None,
) -> CommandResult:
    return run_ninja(build_dir, dry_run=True, targets=targets, ninja=ninja, env=env)


def run_ninja_build(
    build_dir: str | os.PathLike[str],
    *,
    targets: Sequence[str] = (),
    ninja: str = "ninja",
    env: Mapping[str, str] | None = None,
) -> CommandResult:
    return run_ninja(build_dir, targets=targets, ninja=ninja, env=env)


def run_binary(
    binary: str | os.PathLike[str],
    *,
    args: Sequence[str] = (),
    expected_exit_code: int = 0,
    expected_stdout: str | None = None,
    expected_stderr: str | None = None,
    expected_stdout_contains: str | None = None,
    expected_stderr_contains: str | None = None,
    cwd: str | os.PathLike[str] | None = None,
    env: Mapping[str, str] | None = None,
) -> CommandResult:
    result = run_command([str(binary), *args], cwd=cwd or Path.cwd(), env=env)
    result.assert_exit_code(expected_exit_code)
    if expected_stdout is not None and result.stdout != expected_stdout:
        raise AssertionError(
            f"Unexpected stdout.\n{result.diagnostics()}\nExpected stdout:\n{expected_stdout}"
        )
    if expected_stderr is not None and result.stderr != expected_stderr:
        raise AssertionError(
            f"Unexpected stderr.\n{result.diagnostics()}\nExpected stderr:\n{expected_stderr}"
        )
    if expected_stdout_contains is not None:
        result.assert_stdout_contains(expected_stdout_contains)
    if expected_stderr_contains is not None:
        result.assert_stderr_contains(expected_stderr_contains)
    return result
