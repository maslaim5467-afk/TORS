# PNG compression baseline experiments

This directory stores reproducible measurements for the immutable reference
image in `../corpus/archive-cc0.png`.

## Method families

- **Generic wrappers:** gzip level 9 and Zstandard level 19. These produce
  transport/archive streams, not displayable PNG files. The benchmark restores
  the original PNG and requires an exact SHA-256 and byte-count match.
- **PNG optimizers:** OptiPNG level 7, PNGCrush default search, and AdvanceCOMP
  advpng level 4. OxiPNG is attempted when available; absence is reported as
  `SKIPPED`. These produce PNG candidates. The benchmark checks decoded RGBA
  pixel equality and exact preservation of all non-IDAT chunk type/payload
  sequences.

**This first screening run used one execution per method** (not three); the recorded duration is therefore a single wall-clock observation, not a statistically stable median. The workflow uploads `report.md`, `results.json`, and candidate outputs as a 90-day Actions artifact. The reviewed report and machine-readable results are committed here; large generated candidate files remain in the Actions artifact.

## Reproducibility

Workflow: `.github/workflows/png-baselines.yml`

Script: `experiments/formats/png/tools/benchmark_baselines.py`

The run uses Ubuntu GitHub-hosted runners. Timing is environment-specific and
must not be treated as mobile-device performance.

## Interpretation limits

- Results apply only to this one 5472 × 3080 CC0 PNG.
- A wrapped gzip/Zstandard stream and a PNG file are different output types;
  compare them as separate categories.
- Pixel equality alone is insufficient for a complete-container comparison;
  non-IDAT chunks are checked independently.
- All measurements are offline. They do not demonstrate network savings.
- No TORS-PNG codec or protocol is implemented by this baseline harness.


## Recorded screening run — 2026-12-21

Reference: `Archive.png`, 5472 × 3080, 21,897,288 bytes,
SHA-256 `d23c44971761955f1db8c17cbb0f633e30779db48954faec8abc902552ba8d24`.

| Method | Output bytes | Size change | Time (s) | Validation / status |
|---|---:|---:|---:|---|
| gzip -9 wrapper | 21,885,581 | −11,707 (0.0535% smaller) | 0.631187 | Exact original-byte round trip |
| Zstandard -19 wrapper | 21,891,854 | −5,434 (0.0248% smaller) | 2.949899 | Exact original-byte round trip |
| OptiPNG -o7 | — | — | 120 s limit | Timed out |
| PNGCrush default | 22,528,513 | +631,225 (2.8827% larger) | 52.663255 | Pixels exact; non-IDAT chunks differ |
| AdvanceCOMP advpng -4 | 21,897,288 | 0 | 43.176838 | Pixels and non-IDAT chunks exact; output byte-identical |
| OxiPNG -o6 | — | — | — | Skipped; executable not installed |

The generic wrappers are not PNG files: their byte savings are only relevant
when the receiver accepts the wrapped representation and restores the original
PNG bytes. PNGCrush's pixel equality does not override its failed non-IDAT
chunk preservation check. The single-run timings are screening observations
from a GitHub-hosted runner, not device benchmarks.

Run: [GitHub Actions 50801577842](https://github.com/maslaim5467-afk/TORS/actions/runs/50801577842).
Full table: [report.md](./report.md); machine-readable data: [results.json](./results.json).
