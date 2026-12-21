# TORS-PNG v1.0 reference-image trial

- Date: 2026-12-21
- Source: \`experiments/formats/png/corpus/archive-cc0.png\`
- Dimensions: 5472 × 3080, RGB8, non-interlaced
- Original PNG: **21,897,288 bytes**
- Source SHA-256: \`d23c44971761955f1db8c17cbb0f633e30779db48954faec8abc902552ba8d24\`
- Protocol: TORS-PNG v1.0, fixed 36-byte header
- Selected payload codec: **GZIP** (zlib DEFLATE level 3, maximum memory level)
- Compressed payload: **21,882,077 bytes**
- Complete protocol header: **36 bytes**
- Complete TORS-PNG container: **21,882,113 bytes**
- Net saving vs original: **15,175 bytes**
- Size reduction vs original: **0.069301%**
- Byte-exact reconstruction: **PASS**
- Restored SHA-256: \`d23c44971761955f1db8c17cbb0f633e30779db48954faec8abc902552ba8d24\`
- Header CRC-32: verified by decoder
- Original PNG CRC-32: \`f6b2987e\`, verified by decoder
- Workflow: [50823061755](https://github.com/maslaim5467-afk/TORS/actions/runs/50823061755)

## Comparison with previous baselines

| Method | Complete bytes | Bytes saved vs PNG | Reduction |
|---|---:|---:|---:|
| Original PNG | 21,897,288 | 0 | 0% |
| Previous gzip-9 wrapper | 21,885,581 | 11,707 | 0.0535% |
| Previous Zstandard-19 wrapper | 21,891,854 | 5,434 | 0.0248% |
| **TORS-PNG v1.0 (GZIP + 36-byte header)** | **21,882,113** | **15,175** | **0.069301%** |

The complete TORS-PNG v1.0 container was 3,468 bytes smaller than the earlier
gzip-9 wrapper result on this sample. Comparisons are one-run observations on
the same reference image and hosted CI environment.

## Interpretation

This is a small positive size result for the tested PNG. The payload remains
the original PNG byte stream wrapped in a GZIP member; the implementation does
not yet transform image pixels, predict rows, encode residuals, or provide a
PNG-specific entropy codec. No PNG metadata was intentionally removed or
rewritten. The 36-byte protocol header is included in the reported complete
container size.

The v1.0 format establishes versioned framing, codec identification, explicit
lengths, header and payload integrity checks, exact byte reconstruction, and
an encoder fallback rule. The encoder only selects GZIP when the complete
container is smaller than the source; otherwise it uses RAW fallback. RAW
fallback is safe for exactness but adds the fixed 36-byte header.

## Limitations

- One reference PNG does not establish a general compression ratio for PNG.
- The result is produced offline after the source image is already available.
  It does not measure network savings.
- No image-domain predictor/residual coding is implemented yet.
- Timing and peak-memory measurements were not part of this run.
- Broader malformed-container tests, cross-platform decoder tests, and a larger
  PNG corpus remain necessary before treating the protocol as mature.

The candidate container and byte-exact restored PNG are retained in the
successful Actions artifact for run 50823061755. They are not duplicated in
the Git repository to avoid committing two large binary files.
