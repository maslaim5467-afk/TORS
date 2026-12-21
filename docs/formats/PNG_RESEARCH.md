# TORS-PNG — Research Module

**Status:** Research prototype: PNG container inspector, not a supported TORS codec.  
**Language baseline:** C17.

## Purpose

This module begins format-specific PNG research inside the TORS system. Its
first tool inspects the PNG container, reports IHDR/IDAT information, and
validates chunk CRCs and selected structural constraints. It does not yet
decode pixels, recompress image data, or define a TORS transfer protocol.

## Current module

- Source: `formats/png/src/png_inspect.c`
- Public research API: `formats/png/include/tors/formats/png/png_inspect.h`
- CLI: `formats/png/tools/png_inspect.c`
- Tests: `formats/png/tests/test_png_inspect.c`
- Build target: `tors-format-png-research`
- Inspector target: `tors-format-png-inspect`

## Current inspection scope

The inspector currently checks:

- PNG signature;
- chunk boundaries and the 31-bit maximum chunk length;
- chunk type alphabetic bytes and the reserved bit;
- CRC for each chunk;
- IHDR presence, dimensions, legal bit-depth/color-type combinations,
  compression/filter methods, and interlace method;
- PLTE placement, size, and indexed-color palette bounds;
- contiguous IDAT sequence and required PLTE for indexed-color images;
- rejection of unknown critical chunks;
- zero-length IEND and absence of trailing bytes.

It reports dimensions, bit depth, color type, interlace method, chunk count,
and compressed IDAT payload bytes.

It does **not** decompress IDAT, reverse PNG scanline filters, decode pixels,
validate every ancillary-chunk rule or all cross-chunk semantic constraints,
or preserve ancillary metadata in a transformed representation. The
synthetic tests validate selected parser rules. The committed reference PNG
adds one real-world structural/CRC test, not proof of broad PNG compatibility.

## Reference corpus

The first reference sample is stored unchanged at:

`experiments/formats/png/corpus/archive-cc0.png`

Its provenance, license, byte count, and SHA-256 are recorded in the adjacent
`README.md`. The current CI runs the inspector against this real file as a
separate CTest case. Keep the baseline immutable; derived files belong in
separate experiment directories.

## Research plan

1. Expand the corpus across color types, bit depths, interlace modes, palettes,
   transparency, and ancillary chunks.
2. Validate the inspector against independent PNG implementations.
3. Implement bounded IDAT decompression and scanline reconstruction.
4. Measure existing PNG compression behavior before proposing a new method. The first screening run is recorded in `experiments/formats/png/baselines/report.md` with machine-readable data in `results.json`; it found negligible gains from generic wrappers, no gain from AdvanceCOMP, and a larger PNGCrush output.
5. Explore reversible filtering/prediction and entropy coding independently.
6. Specify a versioned TORS-PNG container/protocol only after experiments show
   which metadata and transformations are needed.
7. Require exact reconstruction and complete-container size comparisons
   against the original PNG and established baselines.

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

No compression ratio or network saving is claimed at this stage.
