#!/usr/bin/env python3
"""Compare TORS packed scanlines with Pillow's independent PNG pixel decode."""

import hashlib
import struct
import sys
from pathlib import Path

from PIL import Image


def pack_subbyte_rows(values, width, height, bit_depth):
    mask = (1 << bit_depth) - 1
    packed = bytearray()
    position = 0
    for _ in range(height):
        accumulator = 0
        used_bits = 0
        for _ in range(width):
            value = int(values[position])
            position += 1
            if value < 0 or value > mask:
                raise ValueError(f"sample {value} exceeds {bit_depth}-bit range")
            accumulator = (accumulator << bit_depth) | value
            used_bits += bit_depth
            if used_bits == 8:
                packed.append(accumulator)
                accumulator = 0
                used_bits = 0
        if used_bits:
            packed.append(accumulator << (8 - used_bits))
    return bytes(packed)


def pillow_pixel_bytes(image_path, width, height, bit_depth, color_type):
    with Image.open(image_path) as image:
        image.load()
        if image.size != (width, height):
            raise ValueError(
                f"Pillow dimensions {image.size} differ from IHDR {(width, height)}"
            )

        if bit_depth == 8:
            expected_modes = {
                0: "L",
                2: "RGB",
                3: "P",
                4: "LA",
                6: "RGBA",
            }
            expected_mode = expected_modes.get(color_type)
            if expected_mode is None or image.mode != expected_mode:
                raise ValueError(
                    f"verification profile unsupported: bit_depth={bit_depth}, "
                    f"color_type={color_type}, Pillow mode={image.mode!r}"
                )
            return image.tobytes()

        if bit_depth == 16 and color_type == 0:
            samples = image.getdata()
            result = bytearray()
            for value in samples:
                integer = int(value)
                if integer < 0 or integer > 65535:
                    raise ValueError("Pillow returned an invalid 16-bit grayscale sample")
                result.extend(struct.pack(">H", integer))
            return bytes(result)

        if bit_depth in (1, 2, 4) and color_type in (0, 3):
            if color_type == 0:
                values = list(image.convert("L").getdata())
                maximum = (1 << bit_depth) - 1
                quantized = [(int(v) * maximum + 127) // 255 for v in values]
            else:
                if image.mode != "P":
                    raise ValueError(
                        f"indexed PNG did not load as palette mode: {image.mode!r}"
                    )
                quantized = [int(v) for v in image.getdata()]
            return pack_subbyte_rows(quantized, width, height, bit_depth)

        raise ValueError(
            f"verification profile not implemented: bit_depth={bit_depth}, "
            f"color_type={color_type}"
        )


def main():
    if len(sys.argv) != 3:
        raise SystemExit(
            "usage: verify_decoder_with_pillow.py input.png decoded.scanlines"
        )

    png_path = Path(sys.argv[1])
    decoded_path = Path(sys.argv[2])
    with png_path.open("rb") as source:
        header = source.read(29)
    if len(header) != 29 or header[:8] != b"\x89PNG\r\n\x1a\n" or header[12:16] != b"IHDR":
        raise SystemExit("invalid or truncated PNG header")

    width, height = struct.unpack(">II", header[16:24])
    bit_depth = header[24]
    color_type = header[25]
    interlace = header[28]
    if interlace != 0:
        raise SystemExit("reference-image verification currently requires non-interlaced PNG")

    expected = pillow_pixel_bytes(
        png_path, width, height, bit_depth, color_type
    )
    actual = decoded_path.read_bytes()
    if actual != expected:
        mismatch = next(
            (index for index, (left, right) in enumerate(zip(actual, expected))
             if left != right),
            min(len(actual), len(expected)),
        )
        raise SystemExit(
            f"pixel mismatch at byte {mismatch}: "
            f"Tors={len(actual)} bytes Pillow={len(expected)} bytes"
        )

    digest = hashlib.sha256(actual).hexdigest()
    print("independent_pixel_comparison=PASS")
    print(f"dimensions={width}x{height}")
    print(f"bit_depth={bit_depth}")
    print(f"color_type={color_type}")
    print(f"packed_scanline_bytes={len(actual)}")
    print(f"decoded_sha256={digest}")


if __name__ == "__main__":
    main()
