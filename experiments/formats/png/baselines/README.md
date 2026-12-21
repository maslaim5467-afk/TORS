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

Each installed method runs three times. Median wall-clock time is recorded.
The workflow uploads `report.md`, `results.json`, and candidate outputs as a
90-day Actions artifact. The final measured report should be committed here
after review; generated candidates are not committed by default.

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
