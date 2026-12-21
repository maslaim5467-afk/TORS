#!/usr/bin/env python3
"""Compare TORS RGBA8 output with Pillow's independent RGBA conversion."""

import hashlib
import sys
from pathlib import Path

from PIL import Image


def main():
    if len(sys.argv) != 3:
        raise SystemExit(
            "usage: verify_rgba8_with_pillow.py input.png decoded.rgba"
        )
    source_path = Path(sys.argv[1])
    decoded_path = Path(sys.argv[2])
    with Image.open(source_path) as image:
        image.load()
        expected = image.convert("RGBA").tobytes()
        width, height = image.size
        source_mode = image.mode
    actual = decoded_path.read_bytes()
    if actual != expected:
        mismatch = next(
            (i for i, (a, b) in enumerate(zip(actual, expected)) if a != b),
            min(len(actual), len(expected)),
        )
        raise SystemExit(
            f"RGBA mismatch at byte {mismatch}: "
            f"TORS={len(actual)} bytes Pillow={len(expected)} bytes"
        )
    print("rgba8_pixel_comparison=PASS")
    print(f"dimensions={width}x{height}")
    print(f"pillow_source_mode={source_mode}")
    print(f"rgba8_bytes={len(actual)}")
    print(f"rgba8_sha256={hashlib.sha256(actual).hexdigest()}")


if __name__ == "__main__":
    main()
