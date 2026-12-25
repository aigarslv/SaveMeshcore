"""Fail when one PlatformIO Flash size line exceeds the CI limit."""

from __future__ import annotations

import re
import sys
from pathlib import Path

FLASH_LIMIT_PERCENT = 97
ANSI_ESCAPE = re.compile(r"\x1b\[[0-?]*[ -/]*[@-~]")
FLASH_LINE = re.compile(
    r"^\s*Flash:\s+.*?\(used\s+([0-9][0-9,]*)\s+bytes\s+"
    r"from\s+([0-9][0-9,]*)\s+bytes\)\s*$",
    re.MULTILINE,
)


def fail(message: str) -> int:
    print(f"Flash size check failed: {message}", file=sys.stderr)
    return 1


def main() -> int:
    if len(sys.argv) != 2:
        return fail(f"usage: {Path(sys.argv[0]).name} PLATFORMIO_BUILD_LOG")

    log_path = Path(sys.argv[1])
    try:
        output = ANSI_ESCAPE.sub("", log_path.read_text(encoding="utf-8", errors="replace"))
    except OSError as error:
        return fail(f"cannot read {log_path}: {error}")

    matches = FLASH_LINE.findall(output)
    if len(matches) != 1:
        return fail(
            f"expected exactly one 'Flash: ... (used N bytes from M bytes)' line in "
            f"{log_path}, found {len(matches)}"
        )

    used = int(matches[0][0].replace(",", ""))
    maximum = int(matches[0][1].replace(",", ""))
    if maximum <= 0 or used < 0:
        return fail(f"invalid flash sizes: used={used}, maximum={maximum}")

    percent = used * 100.0 / maximum
    print(
        f"Flash usage: {used}/{maximum} bytes "
        f"({percent:.2f}%; limit {FLASH_LIMIT_PERCENT}%)"
    )
    if used * 100 > maximum * FLASH_LIMIT_PERCENT:
        return fail(
            f"{used}/{maximum} bytes is {percent:.2f}%, above the "
            f"{FLASH_LIMIT_PERCENT}% limit"
        )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
