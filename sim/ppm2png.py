#!/usr/bin/env python3
"""Convert the PPM frames written by sim/preview to PNG (1x and 2x).

The renderer stays dependency-free and writes plain PPM; this helper turns them
into something a browser or chat window can show, so a UI change can be
reviewed without a screenshot tool.

Usage: python sim/ppm2png.py [name ...]   (default: every PPM in sim/out)
"""

from __future__ import annotations

import sys
from pathlib import Path

from PIL import Image

OUT = Path(__file__).resolve().parent / "out"
HEADER = b"P6\n240 240\n255\n"


def convert(path: Path) -> None:
    data = path.read_bytes()
    if not data.startswith(HEADER):
        raise SystemExit(f"{path}: unexpected header")
    pixels = data[len(HEADER):]
    if len(pixels) != 240 * 240 * 3:
        raise SystemExit(f"{path}: unexpected payload {len(pixels)}")
    img = Image.frombytes("RGB", (240, 240), pixels)
    img.save(path.with_suffix(".png"))
    img.resize((480, 480), Image.NEAREST).save(path.with_name(f"{path.stem}_2x.png"))
    print(f"ok {path.stem}")


def main(argv: list[str]) -> int:
    names = argv[1:]
    files = [OUT / f"{n}.ppm" for n in names] if names else sorted(OUT.glob("*.ppm"))
    if not files:
        print("no PPM frames in sim/out", file=sys.stderr)
        return 1
    for path in files:
        if not path.exists():
            raise SystemExit(f"missing {path}")
        convert(path)
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
