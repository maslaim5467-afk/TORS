# TORS-PNG — Research Module

**Status:** Initial research scaffold. PNG is not yet a supported TORS format.  
**Language baseline:** C17.

## Purpose

This module begins format-specific PNG research inside the TORS system. Its
first tool inspects the PNG container, reports basic IHDR/IDAT information,
and validates chunk CRCs and structural boundaries. It does not decode pixels,
recompress image data, or define a TORS transfer protocol.

## Current module

- Source: `formats/png/src/png_inspect.c`
- Public research API: `formats/png/include/tors/formats/png/png_inspect.h`
- CLI: `formats/png/tools/png_inspect.c`
- Tests: `formats/png/tests/test_png_inspect.c`
- Build target: `tors-format-png-research`
- Inspector target: `tors-format-png-inspect`

## Current inspection scope

The initial inspector checks:

- PNG signature;
- chunk boundaries and lengths;
- CRC for each chunk;
- IHDR presence and basic structural fields;
- IDAT sequence contiguity;
- zero-length IEND and absence of trailing bytes;
- total IDAT payload size.

It reports dimensions, bit depth, color type, interlace method, chunk count,
and compressed IDAT payload bytes.

It does **not** yet validate every PNG semantic constraint, decompress IDAT,
reverse PNG scanline filters, decode pixels, validate palettes/transparency,
or preserve ancillary metadata in a transformed representation. The initial
tests use a deliberately minimal synthetic container and do not establish
compatibility with the full PNG ecosystem.

## Research plan

1. Build a corpus of valid PNG samples covering color types, bit depths,
   interlace modes, palettes, transparency, and ancillary chunks.
2. Validate the inspector against independent PNG implementations.
3. Implement bounded IDAT decompression and scanline reconstruction.
4. Measure existing PNG compression behavior before proposing a new method.
5. Explore reversible filtering/prediction and entropy coding independently.
6. Specify a versioned TORS-PNG container/protocol only after experiments show
   which metadata and transformations are needed.
7. Require exact reconstruction and complete-container size comparisons
   against the original PNG and established baselines.

## Acceptance rules

- A parser/tool being present does not mean PNG is supported.
- A protocol proposal is not a codec implementation.
- Any compression claim must include headers, indexes, metadata, and fallback
  overhead in the total candidate size.
- Exact reconstruction must be verified, preferably with byte equality and
  SHA-256.
- Network savings are claimed only when the smaller representation is selected
  before the data crosses the user's metered connection.
- Results remain scoped to the exact samples and profiles tested.

No compression ratio or network saving is claimed at this stage.
