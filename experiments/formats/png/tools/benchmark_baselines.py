#!/usr/bin/env python3
"""Reproducible, lossless PNG and generic-compressor benchmark for TORS."""
from __future__ import annotations
import hashlib, json, os, shutil, statistics, subprocess, sys, tempfile, time
from pathlib import Path
from PIL import Image

SOURCE = Path(sys.argv[1] if len(sys.argv) > 1 else "experiments/formats/png/corpus/archive-cc0.png")
OUT = Path(sys.argv[2] if len(sys.argv) > 2 else "experiments/formats/png/baselines/latest")
REPEATS = int(os.environ.get("TORS_PNG_BENCH_REPEATS", "3"))

def sha256(path):
    h = hashlib.sha256()
    with path.open("rb") as f:
        for block in iter(lambda: f.read(1024 * 1024), b""): h.update(block)
    return h.hexdigest()

def png_non_idat_chunks(path):
    data = path.read_bytes()
    if data[:8] != b"\x89PNG\r\n\x1a\n": raise ValueError(f"{path} is not PNG")
    pos, chunks = 8, []
    while pos + 12 <= len(data):
        n = int.from_bytes(data[pos:pos+4], "big")
        typ, end = data[pos+4:pos+8], pos+12+n
        if end > len(data): raise ValueError(f"truncated PNG chunk in {path}")
        if typ != b"IDAT":
            chunks.append((typ.decode("ascii", "replace"), hashlib.sha256(data[pos+4:end-4]).hexdigest()))
        pos = end
        if typ == b"IEND": break
    if pos != len(data): raise ValueError(f"trailing or incomplete PNG data in {path}")
    return chunks

def pixel_signature(path):
    with Image.open(path) as im:
        im.load()
        return im.size, im.convert("RGBA").tobytes()

def run_timed(argv, expected_output, timeout=120):
    start = time.perf_counter()
    try:
        p = subprocess.run(argv, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True, timeout=timeout)
    except subprocess.TimeoutExpired:
        raise TimeoutError(f"{argv[0]} exceeded {timeout}s limit")
    elapsed = time.perf_counter() - start
    if p.returncode != 0: raise RuntimeError(f"{argv[0]} exited {p.returncode}: {(p.stderr or p.stdout)[-2000:]}")
    if not expected_output.is_file(): raise RuntimeError(f"{argv[0]} did not create {expected_output}")
    return elapsed

def main():
    if not SOURCE.is_file(): raise SystemExit(f"missing source PNG: {SOURCE}")
    OUT.mkdir(parents=True, exist_ok=True)
    source_size, source_hash = SOURCE.stat().st_size, sha256(SOURCE)
    source_pixels, source_chunks = pixel_signature(SOURCE), png_non_idat_chunks(SOURCE)
    results = []

    for name, exe, compress_cmd, decompress_cmd in [
        ("gzip-9", "gzip", lambda p: ["gzip", "-n", "-9", "-c", str(p)], lambda p: ["gzip", "-d", "-c", str(p)]),
        ("zstd-19", "zstd", lambda p: ["zstd", "-19", "-q", "-c", str(p)], lambda p: ["zstd", "-d", "-q", "-c", str(p)]),
    ]:
        if not shutil.which(exe):
            results.append({"name": name, "family": "generic", "status": "SKIPPED", "reason": "tool not installed"})
            continue
        out, times = OUT / f"{name}.bin", []
        for _ in range(REPEATS):
            start = time.perf_counter()
            with out.open("wb") as f:
                p = subprocess.run(compress_cmd(SOURCE), stdout=f, stderr=subprocess.PIPE)
            if p.returncode: raise RuntimeError(f"{name} compression failed: {p.stderr.decode(errors='replace')[-2000:]}")
            times.append(time.perf_counter() - start)
        restored = OUT / f"{name}.roundtrip.png"
        with restored.open("wb") as f:
            p = subprocess.run(decompress_cmd(out), stdout=f, stderr=subprocess.PIPE)
        if p.returncode: raise RuntimeError(f"{name} decompression failed")
        exact = restored.stat().st_size == source_size and sha256(restored) == source_hash
        results.append({
            "name": name, "family": "generic", "kind": "wrapped original PNG",
            "bytes": out.stat().st_size, "reduction_bytes": source_size-out.stat().st_size,
            "reduction_percent": round((source_size-out.stat().st_size)*100.0/source_size, 4),
            "median_seconds": round(statistics.median(times), 6), "repeats": REPEATS,
            "roundtrip_exact_bytes": exact, "sha256": sha256(out),
        })
        restored.unlink()

    optimizers = [
        ("optipng-o7", "optipng", True, lambda src, dst: ["optipng", "-o7", "-quiet", str(dst)]),
        ("pngcrush-brute", "pngcrush", False, lambda src, dst: ["pngcrush", "-q", str(src), str(dst)]),
        ("advpng-4", "advpng", True, lambda src, dst: ["advpng", "-z", "-4", str(dst)]),
        ("oxipng-o6", "oxipng", False, lambda src, dst: ["oxipng", "-o", "6", "--out", str(dst), str(src)]),
    ]
    for name, exe, in_place, command in optimizers:
        if not shutil.which(exe):
            results.append({"name": name, "family": "png-optimizer", "status": "SKIPPED", "reason": f"{exe} not installed"})
            continue
        times, final = [], OUT / f"{name}.png"
        with tempfile.TemporaryDirectory(prefix="tors-png-") as td:
            for i in range(REPEATS):
                tmp = Path(td) / f"candidate-{i}.png"
                if in_place:
                    shutil.copyfile(SOURCE, tmp)
                try:
                    times.append(run_timed(command(SOURCE, tmp), tmp, timeout=120))
                except TimeoutError as exc:
                    results.append({"name": name, "family": "png-optimizer", "status": "TIMEOUT", "reason": str(exc), "time_limit_seconds": 120})
                    break
                if i == REPEATS-1 and tmp.is_file(): shutil.copyfile(tmp, final)
        if not final.is_file():
            continue
        pixels_exact = pixel_signature(final) == source_pixels
        chunks_exact = png_non_idat_chunks(final) == source_chunks
        results.append({
            "name": name, "family": "png-optimizer", "kind": "optimized PNG",
            "bytes": final.stat().st_size, "reduction_bytes": source_size-final.stat().st_size,
            "reduction_percent": round((source_size-final.stat().st_size)*100.0/source_size, 4),
            "median_seconds": round(statistics.median(times), 6), "repeats": REPEATS,
            "pixel_exact": pixels_exact, "non_idat_chunks_exact": chunks_exact,
            "sha256": sha256(final),
        })

    payload = {
        "source": str(SOURCE), "source_bytes": source_size, "source_sha256": source_hash,
        "dimensions": list(source_pixels[0]), "repeats": REPEATS, "results": results,
        "notes": [
            "Generic compression wraps the original PNG; its output is not itself a PNG.",
            "PNG optimizer candidates are checked for exact decoded RGBA pixels and exact non-IDAT chunk payloads.",
            "Timing is a hosted-runner observation, not a mobile-device performance claim.",
            "One reference image does not establish general PNG performance.",
        ],
    }
    (OUT / "results.json").write_text(json.dumps(payload, indent=2) + "\n", encoding="utf-8")
    lines = [
        "# PNG standard-compressor baseline", "",
        f"- Source: `{SOURCE}`", f"- Source bytes: **{source_size:,}**",
        f"- Source SHA-256: `{source_hash}`", f"- Dimensions: {source_pixels[0][0]} × {source_pixels[0][1]}",
        f"- Repeats per method: {REPEATS}; median wall-clock time reported.", "",
        "| Method | Family | Output bytes | Reduction vs PNG | Median seconds | Exactness checks |",
        "|---|---|---:|---:|---:|---|",
    ]
    for r in results:
        if r.get("status") in ("SKIPPED", "TIMEOUT"):
            lines.append(f"| {r['name']} | {r['family']} | — | — | — | SKIPPED: {r['reason']} |")
        elif r["family"] == "generic":
            lines.append(f"| {r['name']} | generic | {r['bytes']:,} | {r['reduction_percent']:.4f}% | {r['median_seconds']:.6f} | original bytes exact: {r['roundtrip_exact_bytes']} |")
        else:
            lines.append(f"| {r['name']} | PNG optimizer | {r['bytes']:,} | {r['reduction_percent']:.4f}% | {r['median_seconds']:.6f} | pixels exact: {r['pixel_exact']}; non-IDAT chunks exact: {r['non_idat_chunks_exact']} |")
    lines += [
        "", "## Interpretation", "",
        "- Generic gzip/Zstandard results are wrapped transport representations, not directly displayable PNG files.",
        "- PNG optimizer candidates remain PNG files. A candidate is fully acceptable only when decoded pixels and non-IDAT chunks are both exact.",
        "- Negative or zero reductions are retained; no method is silently discarded.",
        "- These are offline results. No network bytes saved are claimed.",
        "- Results apply only to this reference image and this hosted runner.", "",
    ]
    (OUT / "report.md").write_text("\n".join(lines), encoding="utf-8")
    print("\n".join(lines))

if __name__ == "__main__": main()
