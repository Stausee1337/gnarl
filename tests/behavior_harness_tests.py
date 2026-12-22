import sys
import tempfile
import unittest
from pathlib import Path

from behavior_harness import (
    MissingToolError,
    assert_file,
    run_binary,
    run_command,
    run_ninja_build,
    run_ninja_dry_run,
    temporary_fixture,
)


class BehaviorHarnessTests(unittest.TestCase):
    def test_command_captures_status_and_output(self):
        result = run_command(
            [
                sys.executable,
                "-c",
                "import sys; print('out'); print('err', file=sys.stderr); sys.exit(7)",
            ],
            cwd=Path(__file__).parent,
        )

        result.assert_exit_code(7)
        self.assertEqual(result.stdout, "out\n")
        self.assertEqual(result.stderr, "err\n")
        result.assert_stdout_contains("out")
        result.assert_stderr_contains("err")
        with self.assertRaisesRegex(AssertionError, "Expected exit status: 0"):
            result.assert_exit_code(0)
        with self.assertRaisesRegex(AssertionError, "Expected substring in stdout"):
            result.assert_stdout_contains("missing")
        with self.assertRaisesRegex(AssertionError, "Expected substring in stderr"):
            result.assert_stderr_contains("missing")

    def test_missing_required_command_is_an_error_not_a_skip(self):
        with self.assertRaisesRegex(MissingToolError, "Required executable"):
            run_command(
                ["gnarl-command-that-does-not-exist"],
                cwd=Path(__file__).parent,
            )

    def test_fixture_is_copied_and_file_assertions_check_contents(self):
        with tempfile.TemporaryDirectory(dir=Path(__file__).parent) as scratch:
            source = Path(scratch) / "source"
            source.mkdir()
            (source / "input.txt").write_text("original\n", encoding="utf-8")

            with temporary_fixture(source, parent=scratch) as fixture:
                assert_file(fixture / "input.txt", contains=("original",))
                (fixture / "input.txt").write_text("changed\n", encoding="utf-8")
                self.assertEqual(
                    (source / "input.txt").read_text(encoding="utf-8"), "original\n"
                )
                with self.assertRaisesRegex(AssertionError, "does not exist"):
                    assert_file(fixture / "missing.txt")

    def test_ninja_dry_run_build_and_binary_result(self):
        with tempfile.TemporaryDirectory(dir=Path(__file__).parent) as scratch:
            build_dir = Path(scratch)
            (build_dir / "build.ninja").write_text(
                "rule make_app\n"
                "  command = python3 make_app.py\n"
                "build app: make_app make_app.py\n",
                encoding="utf-8",
            )
            (build_dir / "make_app.py").write_text(
                "from pathlib import Path\n"
                "app = Path('app')\n"
                "app.write_text('#!/usr/bin/env python3\\n'\n"
                "               'import sys\\n'\n"
                "               'print(\\\"built\\\")\\n'\n"
                "               'print(\\\"diagnostic\\\", file=sys.stderr)\\n')\n"
                "app.chmod(0o755)\n",
                encoding="utf-8",
            )

            dry_run = run_ninja_dry_run(build_dir)
            dry_run.assert_exit_code(0)
            self.assertIn("python3 make_app.py", dry_run.stdout)
            self.assertFalse((build_dir / "app").exists())

            build = run_ninja_build(build_dir)
            build.assert_exit_code(0)
            assert_file(build_dir / "app")
            run_binary(
                build_dir / "app",
                expected_stdout_contains="built",
                expected_stderr_contains="diagnostic",
            )


if __name__ == "__main__":
    unittest.main()
