"""Tests for the strict PlatformIO flash-size parser."""

from __future__ import annotations

import importlib.util
import io
import tempfile
import unittest
from contextlib import redirect_stderr, redirect_stdout
from pathlib import Path

SCRIPT_PATH = Path(__file__).with_name("check_platformio_flash_size.py")
SPEC = importlib.util.spec_from_file_location("check_platformio_flash_size", SCRIPT_PATH)
assert SPEC is not None and SPEC.loader is not None
size_check = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(size_check)


def flash_line(used: int, maximum: int) -> str:
    return f"Flash: [========= ]  98.6% (used {used} bytes from {maximum} bytes)\n"


class FlashSizeParserTest(unittest.TestCase):
    def invoke(self, limit: str, output: str) -> tuple[int, str, str]:
        with tempfile.TemporaryDirectory() as directory:
            log_path = Path(directory) / "platformio.log"
            log_path.write_text(output, encoding="utf-8")
            stdout = io.StringIO()
            stderr = io.StringIO()
            with redirect_stdout(stdout), redirect_stderr(stderr):
                result = size_check.main([limit, str(log_path)])
        return result, stdout.getvalue(), stderr.getvalue()

    def test_97_percent_limit_accepts_exact_boundary(self) -> None:
        result, stdout, stderr = self.invoke("97", flash_line(970, 1000))
        self.assertEqual(result, 0)
        self.assertIn("limit 97%", stdout)
        self.assertEqual(stderr, "")

    def test_99_percent_limit_accepts_lilygo_baseline(self) -> None:
        result, stdout, stderr = self.invoke("99", flash_line(226_164, 229_376))
        self.assertEqual(result, 0)
        self.assertIn("98.60%; limit 99%", stdout)
        self.assertEqual(stderr, "")

    def test_malformed_limits_fail_closed(self) -> None:
        for limit in ("", "0", "101", "97.5", "+97", " 97", "97 ", "percent"):
            with self.subTest(limit=limit):
                result, stdout, stderr = self.invoke(limit, flash_line(1, 1000))
                self.assertEqual(result, 1)
                self.assertEqual(stdout, "")
                self.assertIn("limit must be an integer percentage", stderr)

    def test_missing_flash_line_fails_closed(self) -> None:
        result, stdout, stderr = self.invoke("97", "RAM: 10.0%\n")
        self.assertEqual(result, 1)
        self.assertEqual(stdout, "")
        self.assertIn("found 0", stderr)

    def test_over_limit_fails_closed(self) -> None:
        result, stdout, stderr = self.invoke("97", flash_line(971, 1000))
        self.assertEqual(result, 1)
        self.assertIn("97.10%; limit 97%", stdout)
        self.assertIn("above the 97% limit", stderr)

    def test_multiple_flash_lines_fail_closed(self) -> None:
        result, stdout, stderr = self.invoke(
            "99", flash_line(970, 1000) + flash_line(980, 1000)
        )
        self.assertEqual(result, 1)
        self.assertEqual(stdout, "")
        self.assertIn("found 2", stderr)

    def test_impossible_usage_fails_closed(self) -> None:
        result, stdout, stderr = self.invoke("99", flash_line(1001, 1000))
        self.assertEqual(result, 1)
        self.assertEqual(stdout, "")
        self.assertIn("invalid flash sizes", stderr)


if __name__ == "__main__":
    unittest.main()
