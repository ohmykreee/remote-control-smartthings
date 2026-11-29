#!/usr/bin/env python3
"""Validate the PPM frames produced by sim/out/preview.

The check is intentionally boring: correct PPM header, exact 240x240 payload and
enough distinct bytes to prove the page was not rendered blank.
"""

from __future__ import annotations

import sys
from pathlib import Path

PAGES = (
    "clock",
    "weather",
    "music",
    "fish",
    "fish-idle",
    "perf",
    "shade-bright",
    "shade-qr",
    "shade-ap",
    "wifi-list",
    "wifi-keyboard",
    "wifi-scanning",
    "wifi-failed",
    "wifi-online",
    "wifi-ap",
)
HEADER = b"P6\n240 240\n255\n"


def check(page: str) -> None:
    path = Path("sim/out") / f"{page}.ppm"
    if not path.exists():
        raise SystemExit(f"missing {path}")
    data = path.read_bytes()
    if not data.startswith(HEADER):
        raise SystemExit(f"{path}: bad ppm header")
    pixels = data[len(HEADER):]
    if len(pixels) != 240 * 240 * 3:
        raise SystemExit(f"{path}: bad payload size {len(pixels)}")
    if len(set(pixels)) < 12:
        raise SystemExit(f"{path}: frame looks blank")
    print(f"ok {page}: {len(set(pixels))} distinct values")


def main() -> int:
    for page in PAGES:
        check(page)
    print("all pages rendered")
    return 0


if __name__ == "__main__":
    sys.exit(main())
