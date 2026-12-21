# TORS RAW12 R12A format-specific codec

## Purpose and classification

**TORS-R12A is a C17 lossless codec module for a narrowly defined RAW12
sample representation.** It is the format-specific optimization tool for the
12-bit packed RAW profile exercised by the current TORS experiment. It is not
a generic image compressor and is not a decoder for every camera RAW family.

The codec is deliberately separated from `tors_core`. Its source, public
header, tests, trial programs, build target, and workflow are grouped under
`formats/raw12/r12a/`. A different input family must be implemented in a
different module and must not add format-specific parsing or predictors to
this module.

## Supported input contract

The current tested file profile is:

- 12-bit unsigned sensor samples, values from 0 through 4095.
- Two samples packed into three bytes.
- Big-endian nibble order (the first sample occupies the high 12 bits).
- Row-major sample order.
- Dimensions and mosaic interpretation supplied separately as metadata.
- The real fixture is a 3280 × 3280 Lytro RAW frame with 10,758,400 samples.

The public codec API consumes one unpacked `uint16_t` per sample. The module
also exposes helpers to unpack and repack the tested 12-bit big-endian pair
layout. It does not currently parse DNG, CR2, CR3, NEF, ARW, ORF, RAF, or other
camera containers; it does not demosaic, alter color values, or interpret
metadata fields.

## Codec behaviour

R12A uses independent square blocks. For each block it evaluates four
reversible predictors based on same-Bayer-parity neighbours, selects a Rice
parameter for signed residuals, and stores the block using the smallest
representation among the tested predictor/Rice choices and packed 12-bit
sample fallback. Partial edge blocks are supported.

The R12A stream contains a 16-byte header with the `TR12` signature, codec
version, block-size selector, and image dimensions. Multi-byte dimensions are
little-endian. The current stream does not embed the original camera metadata
sidecar and does not yet include a stream checksum. The surrounding transfer
format must carry the required metadata and provide integrity protection.

## Public C API and module layout

Header:

`formats/raw12/r12a/include/tors/formats/raw12/r12a.h`

Implementation:

`formats/raw12/r12a/src/r12a.c`

Main functions:

- `tors_r12a_unpack_12be()` — unpack two big-endian 12-bit samples per 3 bytes.
- `tors_r12a_encode()` — encode using the compatibility default of 16 × 16 blocks.
- `tors_r12a_encode_with_tile_log2()` — encode with 8, 16, 32, or 64 pixel blocks.
- `tors_r12a_decode()` — reconstruct the exact unpacked sample array.
- `tors_r12a_pack_12be()` — repack samples into the original byte layout.

The module is built as the independent CMake library target
`tors-format-raw12-r12a`. Its test executable and two trial executables have
format-qualified target names. The real-file trial also links the older R12
prototype for historical comparison, but R12A itself is not part of
`tors_core`.

Build and test:

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel --target tors-format-raw12-r12a-tests tors-format-raw12-r12a-real-trial
ctest --test-dir build --output-on-failure
```

The pinned real-file workflow is
`.github/workflows/raw12-r12a.yml`. It validates source Git blob IDs,
performs the round trip, checks the SHA-256, records the report, and uploads
temporary candidates as a workflow artifact. The post-isolation run completed
successfully: [RAW workflow run 50795201920](https://github.com/maslaim5467-afk/TORS/actions/runs/50795201920).
The [full report](../../experiments/formats/raw12/r12a/report.txt) and
[SHA-256 verification](../../experiments/formats/raw12/r12a/roundtrip-sha256.txt)
are committed with the experiment.

## Measured result on the current fixture

The best tested block size is 32 × 32 for this one sample. Results below
include the unchanged JSON sidecar in every complete representation total.

| Method | Encoded RAW bytes | RAW + JSON bytes | Reduction vs original total |
|---|---:|---:|---:|
| Original packed RAW | 16,137,600 | 16,140,413 | 0% |
| **TORS-R12A, 32 × 32** | **11,532,255** | **11,535,068** | **28.533%** |
| zlib level 9 | 14,739,425 | 14,742,238 | 8.663% |
| Zstandard level 1 | 14,808,469 | 14,811,282 | 8.239% |
| Zstandard level 3 | 14,823,381 | 14,826,194 | 8.151% |
| Zstandard level 9 | 14,520,642 | 14,523,455 | 10.031% |
| Zstandard level 19 | 13,836,663 | 13,839,476 | 14.256% |

The best R12A candidate saved 4,605,345 bytes (28.533%) against the original
RAW plus unchanged sidecar. It was 2,304,408 bytes smaller than the best
Zstandard candidate in this run. The SHA-256 of the original packed RAW and
the reconstructed packed RAW matched:

`98adcc2ba507c3e2ed2861a43e853e121d45ff708d20bbc9e8b3a5064577340b`.

The post-isolation validation run
([workflow 50795201920](https://github.com/maslaim5467-afk/TORS/actions/runs/50795201920))
measured 1.169650 CPU seconds to encode and 0.148933 seconds to decode the
32 × 32 candidate on the hosted CI runner. These are single-run observations,
not mobile-device measurements or stable performance guarantees.

**Evidence boundary:** this result applies to one pinned Lytro RAW frame and
one tested packing convention. It does not establish a 28.5% saving for all
RAW files or camera brands. The next validation step is a multi-camera corpus
with distinct sensors, dimensions, bit packing, mosaic layouts, noise levels,
and sidecar metadata.

## Compression, exactness, and network claims

A candidate is accepted only if the decoded samples match exactly, the
repacked bytes match the source, and the complete candidate representation
(including unchanged sidecar metadata) is strictly smaller. Otherwise, the
caller must retain the original representation.

The current experiment downloads the original RAW file before encoding it.
It proves offline lossless compression, not fewer network bytes. To save
mobile data, an origin, backend, or authorized pre-transfer component must
encode the candidate and select it before sending it across the metered
connection. The receiver then decodes it and verifies integrity.

## Isolation rule for future formats

Future codecs should follow this independent layout:

```text
formats/
  <family>/
    <codec>/
      CMakeLists.txt
      include/tors/formats/<family>/<codec>.h
      src/
      tests/
      tools/
```

Each module owns its parser, format assumptions, public namespace, build
target, tests, trial tools, and experiment workflow. Only genuinely common,
format-neutral primitives may be promoted into shared libraries after more
than one module needs them. Do not put JPEG parsing, generic RAW container
support, or future format logic into the R12A source or header.
