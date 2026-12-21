# PNG Adam7 reference decode — experiment 001

**Status: PASS — exact pixel-byte agreement with independent Pillow decode.**

## Input provenance

- Test set: PNG Suite by Willem van Schaik.
- Mirrored test repository: https://github.com/gagern/pngjs2
- Pinned source commit: `7f456bacda07112e5047965cb4a0dfe1325c2190`
- File: `test/in/basi6a08.png`
- Original file size: 361 bytes.
- Git blob identifier (SHA-1): `aecb32e0d9e347ccdcab5d7fdad2dde7aef9da8a`
- Downloaded file SHA-256:
  `fe70ea20c8447e82abb7bc9dd05344a61a4631cc69e0974378df8f6263af0337`

The PNG Suite license file grants permission to use, copy, modify, and
distribute the images for any purpose without fee. Copyright is attributed to
Willem van Schaik (1996, 2011). The CI fetches the source at the pinned commit
and verifies the Git blob identifier before using the file.

## PNG profile

- Dimensions: 32 × 32 pixels.
- Bit depth: 8.
- Color type: 6 (RGBA).
- Interlace method: 1 (Adam7).
- PNG chunks: 4.
- Compressed IDAT payload: 288 bytes.

## Decoder output

- Decoded representation: packed RGBA raster scanlines.
- Expected byte count: 32 × 32 × 4 = 4,096 bytes.
- Actual byte count: 4,096 bytes.
- SHA-256 of decoded output:
  `2eb6a2cb3166e9c188add371157e9f81caa18fdf34d218844ed930b53b7431d2`

## Independent comparison

The C17 tool `tors-format-png-decode-file` decoded the pinned Adam7 sample.
The workflow then used Pillow to decode the same source PNG and compared the
complete RGBA byte sequence against the TORS output.

Result: **4,096 of 4,096 decoded bytes matched exactly**.

Reproducible run:
[TORS PNG research workflow](https://github.com/maslaim5467-afk/TORS/actions/runs/50807573530)

The same workflow also reruns the non-interlaced 5472×3080 RGB reference
comparison. Both the PNG-specific research workflow and the repository-wide
C17 build/test workflow completed successfully for commit
`f6dde9683100ada28e42f373e27444252e2f0783`.

## Synthetic Adam7 coverage

The C test suite additionally builds in-memory Adam7 fixtures for:
- 8×8 RGB8, exercising all seven passes and final raster placement;
- 9×9 packed 1-bit grayscale, exercising sub-byte sample scattering and odd
  dimensions.

The suite also retains coverage for filter dependencies, split IDAT streams,
packed non-interlaced samples, 16-bit grayscale, RGBA8, invalid filters, and
corrupted zlib input.

## Scope and limitations

This result demonstrates exact Adam7 reconstruction for **one real 32×32
8-bit RGBA sample**, in addition to the stated synthetic fixtures. It does not
establish all Adam7 color types, bit depths, or malformed-file behavior.
Palette expansion, tRNS application, color management, and TORS-PNG
compression are not implemented.

This is an offline decoder correctness experiment. It does not compress the
PNG, define a TORS transfer representation, or measure network savings.
