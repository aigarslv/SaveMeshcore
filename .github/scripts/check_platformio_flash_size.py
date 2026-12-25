"""Fail when one PlatformIO Flash size line exceeds a validated limit."""

from __future__ import annotations

import re
import sys
from pathlib import Path

ANSI_ESCAPE = re.compile(r"\x1b\[[0-?]*[ -/]*[@-~]")
FLASH_LINE = re.compile(
    r"^\s*Flash:\s+.*?\(used\s+([0-9][0-9,]*)\s+bytes\s+"
    r"from\s+([0-9][0-9,]*)\s+bytes\)\s*$",
    re.MULTILINE,
)
LIMIT_PERCENT = re.compile(r"(?:[1-9]|[1-9][0-9]|100)")


class FlashSizeError(ValueError):
    """A malformed limit or PlatformIO size report."""


def fail(message: str) -> int:
    print(f"Flash size check failed: {message}", file=sys.stderr)
    return 1


def parse_limit(value: str) -> int:
    """Parse a strict integer percentage from 1 through 100."""
    if LIMIT_PERCENT.fullmatch(value) is None:
        raise FlashSizeError("limit must be an integer percentage from 1 through 100")
    return int(value)


def parse_flash_usage(output: str, source: str) -> tuple[int, int]:
    """Extract one valid used/maximum pair from PlatformIO output."""
    clean_output = ANSI_ESCAPE.sub("", output)
    matches = FLASH_LINE.findall(clean_output)
    if len(matches) != 1:
        raise FlashSizeError(
            "expected exactly one 'Flash: ... (used N bytes from M bytes)' line in "
            f"{source}, found {len(matches)}"
        )

    used = int(matches[0][0].replace(",", ""))
    maximum = int(matches[0][1].replace(",", ""))
    if maximum <= 0 or used > maximum:
        raise FlashSizeError(f"invalid flash sizes: used={used}, maximum={maximum}")
    return used, maximum


def main(argv: list[str] | None = None) -> int:
    args = sys.argv[1:] if argv is None else argv
    if len(args) != 2:
        return fail(
            f"usage: {Path(sys.argv[0]).name} LIMIT_PERCENT PLATFORMIO_BUILD_LOG"
        )

    try:
        limit_percent = parse_limit(args[0])
    except FlashSizeError as error:
        return fail(str(error))

    log_path = Path(args[1])
    try:
        output = log_path.read_text(encoding="utf-8", errors="replace")
    except OSError as error:
        return fail(f"cannot read {log_path}: {error}")

    try:
        used, maximum = parse_flash_usage(output, str(log_path))
    except FlashSizeError as error:
        return fail(str(error))

    percent = used * 100.0 / maximum
    print(
        f"Flash usage: {used}/{maximum} bytes "
        f"({percent:.2f}%; limit {limit_percent}%)"
    )
    if used * 100 > maximum * limit_percent:
        return fail(
            f"{used}/{maximum} bytes is {percent:.2f}%, above the "
            f"{limit_percent}% limit"
        )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
