# PNG standard-compressor baseline

- Source: `experiments/formats/png/corpus/archive-cc0.png`
- Source bytes: **21,897,288**
- Source SHA-256: `d23c44971761955f1db8c17cbb0f633e30779db48954faec8abc902552ba8d24`
- Dimensions: 5472 × 3080
- Repeats per method: 1; times are single-run wall-clock observations.

| Method | Family | Output bytes | Reduction vs PNG | Seconds | Exactness checks |
|---|---|---:|---:|---:|---|
| gzip-9 | generic wrapper | 21,885,581 | 0.0535% | 0.631187 | Original bytes exact: PASS |
| zstd-19 | generic wrapper | 21,891,854 | 0.0248% | 2.949899 | Original bytes exact: PASS |
| optipng-o7 | PNG optimizer | — | — | 120 s limit | TIMEOUT |
| pngcrush default | PNG optimizer | 22,528,513 | -2.8827% | 52.663255 | Pixels exact: PASS; non-IDAT chunks exact: FAIL |
| advpng-4 | PNG optimizer | 21,897,288 | 0.0000% | 43.176838 | Pixels exact: PASS; non-IDAT chunks exact: PASS; output identical |
| oxipng-o6 | PNG optimizer | — | — | — | SKIPPED: executable not installed |

## Interpretation

- gzip and Zstandard wrap the original PNG; they are not displayable PNG candidates. Both restore the original bytes exactly.
- The generic wrappers save only 11,707 bytes (gzip) and 5,434 bytes (Zstandard) on this sample.
- AdvanceCOMP produced a byte-identical file and no size reduction after 43.18 seconds.
- PNGCrush preserved decoded pixels but enlarged the file by 631,225 bytes and failed the non-IDAT chunk equality check.
- OptiPNG exceeded its 120-second per-method limit. OxiPNG was not installed.
- One run on one hosted runner and one image is a screening result, not a general PNG performance claim.
- This is offline processing. It does not measure network savings.
- No TORS-PNG codec or protocol is implemented by this baseline.

Run: https://github.com/maslaim5467-afk/TORS/actions/runs/50801577842
