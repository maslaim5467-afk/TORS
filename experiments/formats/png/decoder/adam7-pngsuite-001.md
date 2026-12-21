# PNG Adam7 reference decode — PNG Suite corpus 001

**Status: PASS — exact pixel-byte agreement with independent Pillow decode on all four real samples.**

## Input provenance

- Test set: PNG Suite by Willem van Schaik.
- Mirrored test repository: https://github.com/gagern/pngjs2
- Pinned source commit: `7f456bacda07112e5047965cb4a0dfe1325c2190`
- License: PNG Suite license permits use, copying, modification, and
  distribution of these images for any purpose without fee. Copyright is
  attributed to Willem van Schaik (1996, 2011).
- License file:
  https://github.com/gagern/pngjs2/blob/7f456bacda07112e5047965cb4a0dfe1325c2190/test/in/PngSuite.LICENSE

The CI downloads each sample from the pinned commit and verifies its Git blob
identifier before inspection or decoding.

## Results

All samples are 32×32 pixels and use Adam7 interlacing.

| Sample | Profile | Input bytes | Git blob SHA-1 | Input SHA-256 | Decoded bytes | Decoded SHA-256 |
|---|---|---:|---|---|---:|---|
| `basi6a08.png` | 8-bit RGBA (type 6) | 361 | `aecb32e0d9e347ccdcab5d7fdad2dde7aef9da8a` | `fe70ea20c8447e82abb7bc9dd05344a61a4631cc69e0974378df8f6263af0337` | 4,096 | `2eb6a2cb3166e9c188add371157e9f81caa18fdf34d218844ed930b53b7431d2` |
| `basi0g04.png` | 4-bit grayscale (type 0) | 247 | `3853273f93e5960e0642ca62f6d6ce7433654928` | `0cce4212157dae7c0f71f5f72cef39cecab3347de455da0ace7de83eebd47849` | 512 | `dfa3b06b3e297bd2683030b6467133e79f657b141a91a53a0198e14da1aed72e` |
| `basi0g16.png` | 16-bit grayscale (type 0) | 299 | `a9f28165efd4a6eaab890f3f46eaab0812614046` | `d354026bdd0aa6ed7bedea7c92e5eef2ebbd4854848b8a0a48f562cc71bfe80f` | 2,048 | `bd5ce54014a325deabcef479b7b62639f5bd651e00741eaaa1dd37a66091778c` |
| `basi3p04.png` | 4-bit indexed palette (type 3) | 327 | `b4e888e2477d4fbaa3c8ed16a8007d40e58cd52c` | `78890ee2c4da71e460b5a1527efe7dc17d673ebe997f49ca1b4dcd7347d21e56` | 512 | `3d959587e025c4462461e49ffc7b592daf8d180bfe0e3cbe12913b41993c23b5` |

**Independent pixel comparison: PASS for all four files.** The TORS scanline
output matched Pillow's independently decoded sample bytes exactly for every
file.

## Synthetic Adam7 coverage

The C test suite also creates in-memory Adam7 fixtures for:
- 8×8 RGB8, exercising all seven passes and final raster placement;
- 9×9 packed 1-bit grayscale, exercising sub-byte scattering and odd image
  dimensions;
- 5×7 16-bit grayscale, checking preservation of big-endian sample bytes;
- 13×11 packed 4-bit palette indices, checking palette-index scattering and
  packed output rows.

Non-interlaced synthetic coverage includes filter dependencies, split IDAT
streams, 1-bit grayscale, 4-bit palette, 16-bit grayscale, RGBA8, invalid
filters, and corrupted zlib input.

## Reproducibility

The pinned acquisition, Git blob checks, inspection, decode, and Pillow
comparisons are part of:
[TORS PNG research workflow](https://github.com/maslaim5467-afk/TORS/actions/runs/50808185755).

The PNG research workflow and repository-wide C17 build/test workflow both
completed successfully for commit
`c0512da313057887e29a3bd5651c4e9c552ab9fa`.

## Scope and limitations

This validates four small, real Adam7 samples plus synthetic fixtures. It does
not prove every valid PNG combination, every ancillary-chunk rule, or all
malformed-file cases. The decoder returns packed samples and indices; it does
not perform palette expansion, tRNS application, color management, or display
color conversion. TORS-PNG compression has not been implemented.

This is an offline decoder correctness experiment. It does not compress the
PNG, define a TORS transfer representation, or measure network savings.
