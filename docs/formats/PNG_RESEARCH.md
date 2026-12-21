# TORS-PNG — Research Module

**Status:** Research prototype: structural inspector, packed/RGBA decoders, and TORS-PNG v1.0 byte-preserving container; no PNG-specific pixel-domain codec.  
**Language baseline:** C17.

## Purpose

This module begins format-specific PNG research inside the TORS system. Its
inspector validates the PNG container, reports IHDR/IDAT information, and
checks chunk CRCs and selected structural constraints. A separate decoder library reconstructs non-interlaced and Adam7-interlaced
packed raster scanlines and converts decoded pixels to RGBA8 or RGBA16;
color management and PNG-specific pixel-domain recompression remain
unimplemented. A first versioned byte-preserving transfer envelope is now under
validation.

## Current module

- Source: `formats/png/src/png_inspect.c`
- Public research API: `formats/png/include/tors/formats/png/png_inspect.h`
- CLI: `formats/png/tools/png_inspect.c`
- Decoder library: `formats/png/src/png_decode.c`
- Decoder API: `formats/png/include/tors/formats/png/png_decode.h`
- Decoder tests: `formats/png/tests/test_png_decode.c`
- Packed scanline file tool: `formats/png/tools/png_decode_file.c`
- RGBA8 file tool: `formats/png/tools/png_decode_rgba8_file.c`
- RGBA16 file tool: `formats/png/tools/png_decode_rgba16_file.c`
- Container library: `formats/png/src/png_container.c`
- Container API: `formats/png/include/tors/formats/png/png_container.h`
- Container file tool: `formats/png/tools/png_container_file.c`
- Packed verifier: `experiments/formats/png/tools/verify_decoder_with_pillow.py`
- RGBA8 verifier: `experiments/formats/png/tools/verify_rgba8_with_pillow.py`
- RGBA16 verifier: `experiments/formats/png/tools/verify_rgba16_with_pillow.py`
- Tests: `formats/png/tests/test_png_inspect.c`
- Build targets: `tors-format-png-research`, `tors-format-png-decoder`, `tors-format-png-container`
- Tools: `tors-format-png-inspect`, `tors-format-png-decode-file`,
  `tors-format-png-decode-rgba8-file`, `tors-format-png-decode-rgba16-file`,
  `tors-format-png-container-file`

## Current inspection scope

The inspector currently checks:

- PNG signature;
- chunk boundaries and the 31-bit maximum chunk length;
- chunk type alphabetic bytes and the reserved bit;
- CRC for each chunk;
- IHDR presence, dimensions, legal bit-depth/color-type combinations,
  compression/filter methods, and interlace method;
- PLTE placement, size, and indexed-color palette bounds;
- tRNS placement, uniqueness, legal color-type usage, key lengths, and palette-alpha bounds;
- contiguous IDAT sequence and required PLTE for indexed-color images;
- rejection of unknown critical chunks;
- zero-length IEND and absence of trailing bytes.

It reports dimensions, bit depth, color type, interlace method, chunk count,
and compressed IDAT payload bytes.

The inspector itself does **not** decompress IDAT or decode pixels. It also
does not validate every ancillary-chunk rule or all cross-chunk semantic
constraints, or preserve ancillary metadata in a transformed representation. The
synthetic tests validate selected parser rules. The committed reference PNG
adds one real-world structural/CRC test, not proof of broad PNG compatibility.

## Reference corpus

The first reference sample is stored unchanged at:

`experiments/formats/png/corpus/archive-cc0.png`

Its provenance, license, byte count, and SHA-256 are recorded in the adjacent
`README.md`. The current CI runs the inspector against this real file as a
separate CTest case. Keep the baseline immutable; derived files belong in
separate experiment directories.

## First decoder library increment

A separate static library target, `tors-format-png-decoder`, provides
`tors_png_decode_scanlines()`. It validates the container through the
structural inspector, concatenates the IDAT sequence, inflates the zlib stream
to the exact expected filtered size, and reverses PNG filters 0–4.

The C tests exercise all 25 combinations of first-row and second-row
filters on a 2×2 RGB8 image. This exercises the left, above, and upper-left
predictor dependencies across rows. The fixture splits its zlib stream across
two IDAT chunks. Additional fixtures verify packed 1-bit grayscale, packed
4-bit palette indices, 16-bit grayscale byte order, and RGBA8 filtering. The
suite also checks that a zlib header corruption (with the PNG CRC recomputed)
returns a zlib error, and Adam7 fixtures verify all seven passes are scattered into the final
raster layout.

The scanline output is the unfiltered packed raster: sample bit depth and
byte order are retained, palette indices remain indices, and no display color
conversion is performed. Both non-interlaced and Adam7 scanline layouts are
supported. Palette expansion and tRNS handling are provided separately by the
RGBA8 API described below. Color management and TORS-specific compression
remain unimplemented.


### RGBA8 conversion increment

The decoder now exposes `tors_png_decode_rgba8()` in addition to the packed
scanline API. The new API returns exactly `width × height × 4` bytes in
RGBA channel order. It supports the five PNG color types accepted by the
inspector, including sub-byte grayscale expansion, indexed palette lookup,
palette alpha from `tRNS`, grayscale/truecolor transparent color keys, and
existing alpha channels. Sixteen-bit samples are rounded to 8-bit using
`(sample × 255 + 32767) / 65535`.

The inspector rejects duplicate or misplaced `tRNS` chunks, invalid
transparency-key lengths, `tRNS` on alpha-bearing color types, and indexed
transparency data longer than the palette. Synthetic C tests cover 2-bit and
16-bit grayscale transparency, RGB transparency keys, indexed palette alpha
including the opaque default for unspecified entries, gray-alpha conversion,
output sizing, and invalid palette indices.

Real-image RGBA8 comparisons are recorded for six pinned PNG Suite samples:
grayscale with tRNS, RGB with tRNS, two indexed-palette transparency
variants, grayscale-alpha Adam7, and RGBA Adam7. All six 4,096-byte outputs
matched Pillow exactly. See
[RGBA8 experiment 001](../../experiments/formats/png/decoder/rgba8-pngsuite-001.md).
This remains sample-scoped validation, not a claim of complete PNG support.

### Real reference-image comparison

The dedicated PNG workflow decodes the committed 5472×3080 reference image
and compares every reconstructed packed scanline byte against an independent
Pillow decode. The sample is 8-bit RGB (color type 2), non-interlaced. All
50,561,280 decoded bytes matched exactly. The decoded output SHA-256 is
`494eda2e8fafdcc95420dc6f70c634f4aaa8fd6f165f02171dd1299a7f4a7aba`.

The complete sample details and reproducible workflow are recorded in
[PNG reference decode experiment 001](../../experiments/formats/png/decoder/reference-decode-001.md).
This validates one real image and profile, not full PNG compatibility. The
module remains a research library, not a declaration that PNG is fully
supported.

### Real Adam7 corpus comparison

The dedicated PNG workflow fetches four pinned PNG Suite Adam7 samples:
8-bit RGBA, 4-bit grayscale, 16-bit grayscale, and 4-bit indexed palette.
Each source file is checked against its Git blob identifier before decoding.
All four complete decoded sample streams match an independent Pillow decode
byte-for-byte. The output sizes are 4,096, 512, 2,048, and 512 bytes
respectively.

The exact source revisions, input and output hashes, sizes, license, and test
results are recorded in
[Adam7 experiment 001](../../experiments/formats/png/decoder/adam7-pngsuite-001.md).
This validates four small real PNG Suite samples plus the synthetic fixtures;
it does not prove compatibility with every Adam7 profile or all
ancillary-chunk behavior.

### Memory and undefined-behavior checks

The dedicated PNG workflow builds a separate Debug configuration with
AddressSanitizer and UndefinedBehaviorSanitizer, runs the PNG unit tests, and
then executes the sanitizer-built inspector, packed decoder, and RGBA8 decoder
on ten real corpus inputs. Leak detection and halt-on-error are enabled.
The unit tests and all ten real-file executions passed without sanitizer
reports on the GitHub-hosted Linux runner.

The exact command line, sample scope, and run links are recorded in
[sanitizer experiment 001](../../experiments/formats/png/decoder/sanitizer-validation-001.md).
This is useful dynamic-analysis evidence, not a formal proof of memory safety
or a substitute for fuzzing and cross-platform validation.

### Bounded fuzzing

The PNG workflow compiles a Clang/libFuzzer harness with AddressSanitizer and
UndefinedBehaviorSanitizer. It exercises the inspector, packed scanline
decoder, RGBA8 decoder, and RGBA16 decoder using 15 pinned PNG Suite seed files. The harness
caps input length at 1 MiB, decoded dimensions at 262,144 pixels, and output
allocations to explicit limits.

The initial 30-second run completed 7,622,725 executions. With RGBA16 added
to the harness, a later 30-second run completed 11,230,804 executions, reached
309 coverage counters and 642 features, and reported no crash, sanitizer
finding, or timeout; peak reported RSS was 557 MiB. The later run is recorded
in [RGBA16 experiment 001](../../experiments/formats/png/decoder/rgba16-pngsuite-001.md);
the original run and limits remain in
[fuzz experiment 001](../../experiments/formats/png/decoder/fuzz-validation-001.md).

This is bounded initial fuzz evidence, not proof of safety. Large input files
and images above the harness limits are deliberately excluded.

### RGBA16 precision-preserving conversion increment

The decoder exposes `tors_png_decode_rgba16()`. Its output is tightly packed
RGBA with **two big-endian bytes per channel**, for exactly
`width × height × 8` bytes. The serialized byte order is fixed and independent
of host endianness.

Sixteen-bit grayscale, truecolor, gray-alpha, and RGBA source samples retain
their exact 16-bit values. Eight-bit samples are expanded by multiplication
by 257; 1-, 2-, and 4-bit grayscale samples are scaled across 0..65535.
Palette RGB values and palette `tRNS` alpha values are expanded from 8 to 16
bits by multiplication by 257. Grayscale and truecolor `tRNS` keys are
matched against original source samples before conversion. Adam7 input is
reconstructed through the existing packed scanline decoder.

Synthetic tests cover 16-bit grayscale and RGB transparency keys, exact
16-bit RGB/gray-alpha/RGBA channels, packed 2-bit grayscale, indexed palette
transparency, 8-bit gray-alpha/RGBA expansion, Adam7 16-bit grayscale, byte
order, output sizing, undersized buffers, and checked size-overflow rejection. The bounded libFuzzer harness also exercises RGBA16 with an explicit
2 MiB output cap.

A real 16-bit grayscale PNG Suite sample (`basi0g16.png`) is decoded and
compared sample-for-sample against Pillow's lossless integer grayscale values;
the verifier does not convert the reference to RGBA8. All 1,024 pixel samples
matched. The 8,192-byte RGBA16 output SHA-256 is
`20d11e4ea6ebbc72542062f757cd6ad0c3e65e032a446f221f3efce6ea101f01`.
See [RGBA16 experiment 001](../../experiments/formats/png/decoder/rgba16-pngsuite-001.md)
for the pinned input, full hash, synthetic test scope, and CI records. This is
one real grayscale/Adam7 profile plus synthetic coverage; it does not establish
complete PNG compatibility or color-management correctness.

This is a precision-preserving pixel conversion, not a byte-exact reconstruction
of the original PNG container: palette expansion, transparency application,
and color-type normalization intentionally produce RGBA pixels. The packed
scanline API remains available for preserving source sample representation.
No PNG-specific pixel encoder or image-domain compression ratio is claimed.
The separately specified TORS-PNG v1.0 byte-preserving envelope is described
below; its measured reference-image result must be read from its own experiment.

## Research plan

1. Expand the corpus across color types, bit depths, interlace modes, palettes,
   transparency, and ancillary chunks.
2. Validate the inspector against independent PNG implementations.
3. Validate RGBA8 conversion against independent decoders across real grayscale, truecolor, palette, transparency, and alpha-channel samples. Extend malformed-file coverage and retain packed-scanline exactness tests across the PNG Suite corpus.
4. Measure existing PNG compression behavior before proposing a new method. The first screening run is recorded in `experiments/formats/png/baselines/report.md` with machine-readable data in `results.json`; it found negligible gains from generic wrappers, no gain from AdvanceCOMP, and a larger PNGCrush output.
5. Explore reversible filtering/prediction and entropy coding independently.
6. Evolve the versioned TORS-PNG envelope using measured payload needs while
   keeping the container and payload codec independently versioned.
7. Develop reversible PNG-specific prediction and entropy coding, then compare
   complete containers against the original PNG and established baselines.
8. Require exact reconstruction and complete-container size comparisons,
   including all headers, metadata, indexes, and fallback overhead.

## Acceptance rules

- A parser/tool being present does not mean PNG is supported.
- A protocol proposal is not a codec implementation.
- A compression claim must include headers, indexes, metadata, and fallback
  overhead in the total candidate size.
- Exact reconstruction must be verified, preferably with byte equality and
  SHA-256.
- Network savings are claimed only when the smaller representation is selected
  before the data crosses the user's metered connection.
- Results remain scoped to the exact samples and profiles tested.

No general PNG compression ratio or network saving is claimed. The v1.0
container's reference-image result is sample-specific and offline.


## TORS-PNG container v1.0

The first protocol increment is a fixed 36-byte, big-endian envelope. It
carries the TPNG magic, major/minor version, payload codec identifier, exact
byte-preservation flag, original and payload lengths, original PNG CRC-32,
and header CRC-32. Payload codec 0 stores the original PNG bytes unchanged;
codec 1 stores one GZIP member. The encoder selects GZIP only when the entire
container, including its 36-byte header, is smaller than the original PNG.
Otherwise it retains the source as a RAW fallback.

This is deliberately a transport/container prototype, **not** a PNG-specific
pixel compression codec. It establishes versioning, framing, checksums,
fallback selection, and byte-exact reconstruction before more advanced image
coding is introduced. It currently handles one PNG byte stream per container
and does not extract/rewrite PNG metadata or implement chunk-level transforms.

Specification: [TORS-PNG container v1.0](TORS_PNG_CONTAINER_V1.md)

### Observed reference-image result — 2026-12-21

On the pinned 5472 × 3080 RGB8 reference (21,897,288 bytes), the v1.0 encoder
selected GZIP. The compressed payload was 21,882,077 bytes; after adding the
complete 36-byte header, the TORS-PNG container measured 21,882,113 bytes.
This saved 15,175 bytes, or 0.069301%, against the original PNG. The decoded
PNG matched the source byte-for-byte; both SHA-256 values were
`d23c44971761955f1db8c17cbb0f633e30779db48954faec8abc902552ba8d24`.

This was a small positive size result for one already-compressed PNG, not a
PNG-specific codec result. The payload is the original PNG byte stream wrapped
in GZIP. See the [complete report](../../experiments/formats/png/container-v01/report.md),
[machine-readable results](../../experiments/formats/png/container-v01/results.json),
[protocol specification](TORS_PNG_CONTAINER_V1.md), and
[successful reference workflow](https://github.com/maslaim5467-afk/TORS/actions/runs/50823061755).

The earlier generic baseline GZIP wrapper measured 21,885,581 bytes and
Zstandard-19 measured 21,891,854 bytes on the same source. TORS-PNG v1.0's
complete container was 3,468 bytes smaller than that earlier GZIP wrapper.
These are offline measurements on one sample; no network savings were measured.
