#!/usr/bin/env python3
"""Run the TORS-PNG v1.0 envelope on the pinned reference PNG."""
from __future__ import annotations

import hashlib
import json
import pathlib
import subprocess
import sys


def sha256(path: pathlib.Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as stream:
        for block in iter(lambda: stream.read(1024 * 1024), b""):
            digest.update(block)
    return digest.hexdigest()


def parse_key_values(output: str) -> dict[str, str]:
    values: dict[str, str] = {}
    for line in output.splitlines():
        if "=" in line:
            key, value = line.split("=", 1)
            values[key.strip()] = value.strip()
    return values


def main() -> int:
    if len(sys.argv) != 4:
        raise SystemExit(
            "usage: run_container_v01_trial.py <container-cli> <source.png> <output-dir>"
        )
    executable = pathlib.Path(sys.argv[1]).resolve()
    source = pathlib.Path(sys.argv[2]).resolve()
    output_dir = pathlib.Path(sys.argv[3]).resolve()
    output_dir.mkdir(parents=True, exist_ok=True)

    container = output_dir / "archive-v01.tpng"
    restored = output_dir / "archive-v01-restored.png"

    encode = subprocess.run(
        [str(executable), "encode", str(source), str(container)],
        check=True, text=True, capture_output=True,
    )
    decode = subprocess.run(
        [str(executable), "decode", str(container), str(restored)],
        check=True, text=True, capture_output=True,
    )
    encoded = parse_key_values(encode.stdout)
    decoded = parse_key_values(decode.stdout)

    original_size = source.stat().st_size
    container_size = container.stat().st_size
    payload_size = int(encoded["payload_bytes"])
    overhead_size = container_size - payload_size
    saved_bytes = original_size - container_size
    change_percent = (container_size - original_size) * 100.0 / original_size
    exact_bytes = source.read_bytes() == restored.read_bytes()
    source_hash = sha256(source)
    restored_hash = sha256(restored)

    if not exact_bytes or source_hash != restored_hash:
        raise RuntimeError("round-trip verification failed: restored PNG differs")

    result = {
        "protocol": "TORS-PNG",
        "version": "1.0",
        "sample": source.name,
        "original_bytes": original_size,
        "payload_bytes": payload_size,
        "header_and_container_overhead_bytes": overhead_size,
        "container_bytes": container_size,
        "bytes_saved": saved_bytes,
        "change_vs_original_percent": round(change_percent, 6),
        "selected_codec": encoded["codec"],
        "original_sha256": source_hash,
        "restored_sha256": restored_hash,
        "byte_exact_round_trip": exact_bytes,
        "decode_report": decoded,
        "limitations": [
            "The v1.0 payload is the original PNG byte stream, optionally GZIP-compressed.",
            "This is a lossless transport envelope, not a PNG pixel-domain codec.",
            "One reference image does not establish general PNG compression performance.",
            "Offline size measurements do not establish network savings.",
        ],
    }
    (output_dir / "results.json").write_text(
        json.dumps(result, indent=2) + "\n", encoding="utf-8"
    )

    lines = [
        "# TORS-PNG v1.0 reference-image trial",
        "",
        f"- Source: {source.name}",
        f"- Original PNG: **{original_size:,} bytes**",
        f"- Selected payload codec: **{encoded['codec']}**",
        f"- Payload: **{payload_size:,} bytes**",
        f"- Header/container overhead: **{overhead_size:,} bytes**",
        f"- Complete TORS-PNG container: **{container_size:,} bytes**",
        f"- Net bytes saved vs original: **{saved_bytes:,} bytes**",
        f"- Size change vs original: **{change_percent:+.6f}%**",
        f"- Original SHA-256: {source_hash}",
        f"- Restored SHA-256: {restored_hash}",
        f"- Byte-exact reconstruction: **{'PASS' if exact_bytes else 'FAIL'}**",
        "",
        "## Interpretation",
        "",
        "The container includes its complete 36-byte header in the measured size. "
        "The payload is the original PNG byte stream, either stored unchanged or "
        "wrapped in a GZIP member when the complete envelope is smaller than the "
        "source. This v1.0 implementation validates container framing and exact "
        "PNG-byte reconstruction; it does not yet implement a PNG-specific pixel "
        "predictor or entropy codec.",
        "",
        "The measured size change applies only to this one pinned reference PNG. "
        "It is an offline file-size experiment, not evidence of network savings.",
        "",
    ]
    (output_dir / "report.md").write_text("\n".join(lines), encoding="utf-8")
    print("\n".join(lines))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
