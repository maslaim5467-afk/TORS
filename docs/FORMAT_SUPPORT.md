# TORS — Format Support Matrix

This page is the public, plain-language index of file formats that TORS has
tested and the formats for which it currently has an implemented codec.

**Important:** "Tested" does not automatically mean "supported". A format is
listed as supported only when TORS has a dedicated implementation with a
documented input scope and reproducible correctness tests. Results are tied to
the exact sample and profile described in the linked experiment; they are not
universal guarantees for every file with the same extension.

## Format status at a glance

| Format / profile | What it means in simple terms | Status in TORS | What has been verified |
|---|---|---|---|
| **RAW12 packed (12-bit, big-endian pairs)** | Unprocessed camera sensor samples stored as 12-bit values, with two samples packed into every three bytes. | **Experimentally supported — TORS-R12A** | A real 3280 × 3280 Lytro RAW sample was encoded and reconstructed exactly. The complete representation, including its unchanged JSON metadata sidecar, was 28.533% smaller than the original in that experiment. |
| **JPEG (baseline and progressive samples)** | A common compressed image format used by cameras, websites, and phones. | **Tested — no TORS JPEG codec support yet** | Lossless generic compression and JPEG representation/metadata experiments were run. Results were sample-dependent; some candidates were unchanged or larger. No general JPEG size-reduction capability is claimed. |
| **PNG (Portable Network Graphics)** | A lossless image format commonly used for screenshots, graphics, icons, and images with transparency. | **Research prototype — structural inspector, packed scanline decoder, and RGBA8/RGBA16 conversion; no TORS PNG compression codec yet** | Exact Pillow byte comparisons pass for one 5472×3080 non-interlaced 8-bit RGB reference, four real 32×32 Adam7 scanline profiles, and six real 32×32 RGBA8 conversion profiles (grayscale/RGB tRNS, indexed transparency, grayscale-alpha Adam7, and RGBA Adam7). Every tested output byte matched Pillow. Synthetic tests cover low-bit grayscale, RGB transparency keys, palette alpha, gray-alpha, 16-bit grayscale-to-RGBA8 rounding, invalid palette indices, and malformed tRNS structure. Compression baselines: gzip saves 11,707 bytes (0.0535%) as a wrapped stream; Zstandard saves 5,434 bytes (0.0248%) as a wrapped stream; AdvanceCOMP makes no change; PNGCrush grows the file by 631,225 bytes (2.8827%) and changes non-IDAT chunks; OptiPNG times out at 120 s; OxiPNG was unavailable. The PNG unit tests and ten real-file executions also pass under AddressSanitizer and UndefinedBehaviorSanitizer on the hosted Linux runner. A bounded 30-second libFuzzer run completed 7.6 million executions without crashes or sanitizer findings. RGBA16 has been compared sample-for-sample against the lossless 16-bit integer values of a real 32×32 grayscale Adam7 PNG Suite sample (1,024 pixels; 8,192-byte output; SHA-256 recorded). No TORS-PNG compression protocol or full PNG compatibility claim exists yet. [Non-interlaced decode report](../experiments/formats/png/decoder/reference-decode-001.md); [Adam7 decode report](../experiments/formats/png/decoder/adam7-pngsuite-001.md); [RGBA8 report](../experiments/formats/png/decoder/rgba8-pngsuite-001.md); [RGBA16 report](../experiments/formats/png/decoder/rgba16-pngsuite-001.md); [sanitizer report](../experiments/formats/png/decoder/sanitizer-validation-001.md); [fuzz report](../experiments/formats/png/decoder/fuzz-validation-001.md). |

## Current supported format: RAW12

The first format-specific codec implemented in TORS is **TORS-R12A**, for the
specific packed RAW12 sample representation described above.

- Dedicated module: `formats/raw12/r12a/`
- Technical specification and API: [TORS RAW12 R12A](formats/RAW12_R12A.md)
- Real-file experiment report: [R12A report](../experiments/formats/raw12/r12a/report.txt)
- Exact reconstruction hashes: [SHA-256 verification](../experiments/formats/raw12/r12a/roundtrip-sha256.txt)
- Reproducible run: [RAW12 R12A GitHub Actions workflow](https://github.com/maslaim5467-afk/TORS/actions/runs/50795201920)

### What "RAW12 supported" means

TORS-R12A currently targets 12-bit unsigned samples packed two per three
bytes in the tested big-endian nibble order. It does **not** mean that TORS can
read every camera RAW container. DNG, CR2, CR3, NEF, ARW, ORF, RAF, and other
camera-specific formats have not thereby become supported. Their container
parsing, metadata interpretation, and packing conventions require separate
work and validation.

### Measured result for the first supported profile

| Measurement | Result |
|---|---:|
| Original RAW payload | 16,137,600 bytes |
| Original payload + unchanged JSON sidecar | 16,140,413 bytes |
| TORS-R12A payload + same sidecar | 11,535,068 bytes |
| Total bytes saved | 4,605,345 bytes |
| Reduction in complete representation | **28.533%** |
| Reconstructed packed RAW SHA-256 | Identical to original |

This is a lossless, exact reconstruction result for one real sample. It is not
a promise that every RAW12 file will achieve the same reduction. The original
file was downloaded before the experiment encoded it, so this is an offline
compression result—not a measurement of reduced network traffic. Network
savings require the encoded representation to be selected before transmission
over the user's metered connection.

## Tested formats that are not yet supported

### JPEG

TORS has tested JPEG samples using generic DEFLATE compression, sequential
and progressive Huffman optimization, and an envelope/metadata extraction
prototype. The tests confirmed that exact pixel or byte reconstruction is
possible for the tested cases, but the complete candidate was not consistently
smaller than the original. Therefore JPEG is recorded as **tested**, not
**supported by a TORS JPEG codec**.

See the [experiment history](../experiments/README.md) for per-sample results.

## Status definitions

- **Experimentally supported:** TORS has a dedicated format-specific module and
  reproducible tests for the explicitly stated input profile. This is not a
  claim of universal compatibility with every variant of that format.
- **Tested:** one or more experiments have been run, but there is no supported
  TORS codec meeting the project's acceptance criteria yet.
- **Research prototype:** a format-specific parser or research tool exists and
  has reproducible tests, but no supported TORS codec exists yet.
- **Planned / not tested:** research is intended or under consideration, but
  no reproducible experiment has validated it.

## How this table is maintained

Whenever a new format experiment begins or a format-specific codec is added,
update this page with:

1. The format and exact profile tested.
2. A plain-language description.
3. Its status (tested, experimentally supported, or planned).
4. A link to its module and reproducible report.
5. The measured result and any important limitations.

A failed or neutral result should remain visible. TORS distinguishes
experimentation from support and does not hide negative results.
