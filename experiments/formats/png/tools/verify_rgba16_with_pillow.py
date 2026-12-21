#!/usr/bin/env python3
"""Verify TORS RGBA16 against Pillow's lossless 16-bit grayscale samples."""
from __future__ import annotations

import hashlib
import sys
from pathlib import Path

from PIL import Image


def main() -> int:
    if len(sys.argv) != 3:
        print("usage: verify_rgba16_with_pillow.py input.png output.rgba16",
              file=sys.stderr)
        return 2

    source_path = Path(sys.argv[1])
    output_path = Path(sys.argv[2])
    with Image.open(source_path) as image:
        if image.mode not in ("I", "I;16", "I;16B", "I;16L"):
            raise SystemExit(
                f"expected lossless 16-bit grayscale mode, got {image.mode}"
            )
        width, height = image.size
        samples = [int(value) for value in image.get_flattened_data()]

    raw = output_path.read_bytes()
    expected_size = width * height * 8
    if len(raw) != expected_size:
        raise SystemExit(f"size mismatch: got {len(raw)}, expected {expected_size}")
    if len(samples) != width * height:
        raise SystemExit("Pillow sample count does not match image dimensions")

    for index, value in enumerate(samples):
        if not 0 <= value <= 65535:
            raise SystemExit(f"out-of-range Pillow sample at pixel {index}: {value}")
        offset = index * 8
        channels = tuple(
            int.from_bytes(raw[offset + n:offset + n + 2], "big")
            for n in (0, 2, 4, 6)
        )
        expected = (value, value, value, 65535)
        if channels != expected:
            raise SystemExit(
                f"pixel {index} mismatch: got {channels}, expected {expected}"
            )

    print("rgba16_pillow_compare=PASS")
    print(f"width={width}")
    print(f"height={height}")
    print(f"pixels={width * height}")
    print(f"output_bytes={len(raw)}")
    print(f"output_sha256={hashlib.sha256(raw).hexdigest()}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
