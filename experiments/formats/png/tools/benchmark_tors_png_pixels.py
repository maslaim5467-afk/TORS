#!/usr/bin/env python3
"""Measure the TORS PNG decoder's RGBA16 pixel payload with generic compressors.

This is a pixel-payload experiment, not a PNG-to-PNG codec benchmark. The
RGBA16 stream is checked against an independent Pillow RGB reference and each
compressed stream is decompressed back to the exact RGBA16 bytes.
"""
from __future__ import annotations

import hashlib
import json
import statistics
import subprocess
import sys
import time
from pathlib import Path


def run(argv: list[str], timeout: int = 180) -> tuple[bytes, float]:
    start = time.perf_counter()
    result = subprocess.run(argv, check=True, stdout=subprocess.PIPE,
                            stderr=subprocess.PIPE, timeout=timeout)
    return result.stdout, time.perf_counter() - start


def sha256(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def verify_rgba16_rgb8(source: Path, raw: bytes) -> tuple[int, int]:
    from PIL import Image

    with Image.open(source) as image:
        if image.mode != "RGB":
            raise SystemExit(f"reference expects RGB8, got {image.mode}")
        width, height = image.size
        pixels = list(image.getdata())

    expected = bytearray()
    for red, green, blue in pixels:
        for channel in (red, green, blue, 255):
            value = channel * 257
            expected.extend(value.to_bytes(2, "big"))
    if raw != expected:
        raise SystemExit("TORS RGBA16 output differs from independent Pillow reference")
    return width, height


def main() -> int:
    if len(sys.argv) != 4:
        print("usage: benchmark_tors_png_pixels.py decoder input.png output-dir",
              file=sys.stderr)
        return 2
    decoder, source, outdir = sys.argv[1], Path(sys.argv[2]), Path(sys.argv[3])
    outdir.mkdir(parents=True, exist_ok=True)
    source_bytes = source.read_bytes()
    decode_times: list[float] = []
    raw: bytes | None = None

    for index in range(3):
        output = outdir / f"tors-rgba16-{index}.bin"
        start = time.perf_counter()
        subprocess.run([decoder, str(source), str(output)], check=True,
                       stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                       timeout=180)
        decode_times.append(time.perf_counter() - start)
        current = output.read_bytes()
        if raw is not None and current != raw:
            raise SystemExit("non-deterministic RGBA16 output across repeats")
        raw = current

    assert raw is not None
    width, height = verify_rgba16_rgb8(source, raw)
    (outdir / "tors-rgba16.bin").write_bytes(raw)

    methods = [
        ("gzip-9", ["gzip", "-n", "-9", "-c"], ["gzip", "-d", "-c"]),
        ("zstd-19", ["zstd", "-19", "-q", "-c"], ["zstd", "-d", "-q", "-c"]),
    ]
    rows = []
    for name, encoder, decoder_cmd in methods:
        compressed_runs: list[float] = []
        candidate = b""
        for _ in range(3):
            candidate, elapsed = run(encoder, timeout=180)
            # stdin is supplied below through a separate invocation.
            del elapsed
        # Capture timed compression with the actual raw pixel payload.
        for _ in range(3):
            start = time.perf_counter()
            result = subprocess.run(encoder, input=raw, check=True,
                                    stdout=subprocess.PIPE,
                                    stderr=subprocess.PIPE, timeout=180)
            compressed_runs.append(time.perf_counter() - start)
            candidate = result.stdout
        restored, decompress_seconds = run_with_input(decoder_cmd, candidate)
        exact = restored == raw
        if not exact:
            raise SystemExit(f"{name} failed exact RGBA16 payload round-trip")
        (outdir / f"{name}.bin").write_bytes(candidate)
        rows.append({
            "method": name,
            "family": "generic wrapper over TORS RGBA16 pixel payload",
            "output_bytes": len(candidate),
            "reduction_vs_rgba16_payload_percent": round(
                (1 - len(candidate) / len(raw)) * 100, 6),
            "change_vs_original_png_percent": round(
                (1 - len(candidate) / len(source_bytes)) * 100, 6),
            "median_compress_seconds": round(statistics.median(compressed_runs), 6),
            "decompress_seconds": round(decompress_seconds, 6),
            "exact_rgba16_round_trip": exact,
        })

    result = {
        "experiment": "TORS PNG decoder pixel-payload compression screening",
        "source": str(source),
        "source_bytes": len(source_bytes),
        "source_sha256": sha256(source_bytes),
        "width": width,
        "height": height,
        "source_profile": "RGB8, non-interlaced reference sample",
        "decoder": "tors-format-png-decode-rgba16-file",
        "decoder_output": "RGBA16 big-endian, 8 bytes per pixel",
        "rgba16_payload_bytes": len(raw),
        "rgba16_payload_sha256": sha256(raw),
        "independent_reference": "Pillow RGB8; each channel expanded by 257; alpha=65535",
        "pixel_reference_exact": True,
        "decoder_median_seconds": round(statistics.median(decode_times), 6),
        "repeats": 3,
        "methods": rows,
        "limitations": [
            "This measures compressed RGBA16 pixels, not a complete PNG replacement.",
            "PNG chunk metadata, color profile, ancillary chunks, and a TORS protocol header are not included.",
            "The RGBA16 conversion normalizes the source to RGBA and is not byte-exact PNG-container reconstruction.",
            "Offline measurements do not establish network savings."
        ],
    }
    (outdir / "results.json").write_text(json.dumps(result, indent=2) + "\n")
    lines = [
        "# TORS PNG decoder pixel-payload compression screening",
        "",
        f"- Source bytes: **{len(source_bytes):,}**",
        f"- Source SHA-256: `{sha256(source_bytes)}`",
        f"- Dimensions: **{width} × {height}** (RGB8)",
        f"- TORS RGBA16 payload: **{len(raw):,} bytes** ({width * height * 8:,} expected)",
        f"- RGBA16 SHA-256: `{sha256(raw)}`",
        "- Independent pixel validation: **PASS** (Pillow RGB8 expanded to RGBA16)",
        f"- TORS decode median: **{statistics.median(decode_times):.6f} s** (3 runs)",
        "",
        "| Method | Output bytes | Change vs RGBA16 payload | Change vs original PNG* | Median encode (s) | Exact payload round-trip |",
        "|---|---:|---:|---:|---:|---|",
    ]
    for row in rows:
        lines.append(
            f"| {row['method']} | {row['output_bytes']:,} | "
            f"{row['reduction_vs_rgba16_payload_percent']:.6f}% | "
            f"{row['change_vs_original_png_percent']:.6f}% | "
            f"{row['median_compress_seconds']:.6f} | PASS |"
        )
    lines += [
        "",
        "*The comparison to the original PNG is a size reference only, not an end-to-end equivalent: the candidate contains normalized RGBA16 pixels but omits PNG metadata and protocol/container overhead.*",
        "",
        "## Interpretation limits",
        "",
        "- The decoder is not an encoder; this test measures its pixel output followed by gzip/Zstandard.",
        "- Exactness means exact restoration of the RGBA16 pixel payload, not byte-identical restoration of the source PNG.",
        "- A future protocol must account for source color type, bit depth, palette/transparency semantics, metadata, framing, and fallback.",
        "- No TORS compression ratio or network saving is claimed by this experiment.",
        "",
    ]
    (outdir / "report.md").write_text("\n".join(lines))
    print((outdir / "report.md").read_text())
    return 0


def run_with_input(argv: list[str], data: bytes) -> tuple[bytes, float]:
    start = time.perf_counter()
    result = subprocess.run(argv, input=data, check=True, stdout=subprocess.PIPE,
                            stderr=subprocess.PIPE, timeout=180)
    return result.stdout, time.perf_counter() - start


if __name__ == "__main__":
    raise SystemExit(main())
