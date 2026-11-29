#!/usr/bin/env python3
"""Talk to the board's serial console: capture logs or send one command.

Examples:
  python tools/serial_console.py --port COM6 --listen 20
  python tools/serial_console.py --port COM6 --send shot --listen 5
  python tools/serial_console.py --port COM6 --send "shade 1" --send shot --listen 3
  python tools/serial_console.py --port COM6 --shot out.ppm

`shot` replies with `===SHOT <w> <h> <bytes>===`, base64 RGB565, `===END===`.
"""

from __future__ import annotations

import argparse
import base64
import re
import sys
import time

import serial


def collect(ser: serial.Serial, seconds: float) -> str:
    """Read for a while and stream everything to stdout as it arrives, so a long
    listen can be watched live instead of only after it finishes."""
    end = time.time() + seconds
    out = bytearray()
    while time.time() < end:
        chunk = ser.read(4096)
        if chunk:
            out += chunk
            sys.stdout.write(chunk.decode("utf-8", "replace"))
            sys.stdout.flush()
    return out.decode("utf-8", "replace")


def decode_shot(text: str, path: str) -> bool:
    match = re.search(r"===SHOT (\d+) (\d+) (\d+)===\s*([A-Za-z0-9+/=\s]+?)===END===", text, re.S)
    if not match:
        return False
    w, h = int(match.group(1)), int(match.group(2))
    payload = re.sub(r"\s+", "", match.group(4))
    raw = base64.b64decode(payload)
    if len(raw) != w * h * 2:
        print(f"bad payload {len(raw)} != {w * h * 2}", file=sys.stderr)
        return False
    with open(path, "wb") as fh:
        fh.write(f"P6\n{w} {h}\n255\n".encode())
        for i in range(w * h):
            lo, hi = raw[2 * i], raw[2 * i + 1]
            value = lo | (hi << 8)
            r = ((value >> 11) & 0x1F) * 255 // 31
            g = ((value >> 5) & 0x3F) * 255 // 63
            b = (value & 0x1F) * 255 // 31
            fh.write(bytes((r, g, b)))
    print(f"wrote {path} ({w}x{h})")
    return True


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--port", default="COM6")
    ap.add_argument("--baud", type=int, default=115200)
    ap.add_argument("--send", action="append", default=[], help="command line(s) to send")
    ap.add_argument("--listen", type=float, default=5.0, help="seconds to read after the last send")
    ap.add_argument("--shot", help="decode a `shot` reply into this PPM file")
    args = ap.parse_args()

    with serial.Serial(args.port, args.baud, timeout=0.2) as ser:
        ser.timeout = 0.2
        ser.reset_input_buffer()
        text = ""
        for cmd in args.send:
            ser.write((cmd + "\r\n").encode())
            ser.flush()
            text += collect(ser, 0.8)
        text += collect(ser, args.listen)
        if args.shot:
            if not decode_shot(text, args.shot):
                print("no SHOT payload seen", file=sys.stderr)
                return 2
    return 0


if __name__ == "__main__":
    sys.exit(main())
