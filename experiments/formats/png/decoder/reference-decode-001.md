# PNG reference decode — experiment 001

**Status: PASS — exact pixel-byte agreement with independent Pillow decode.**

## Input

- File: `experiments/formats/png/corpus/archive-cc0.png`
- Original file size: 21,897,288 bytes
- Original-file SHA-256:
  `d23c44971761955f1db8c17cbb0f633e30779db48954faec8abc902552ba8d24`
- Dimensions: 5472 × 3080
- PNG profile: 8-bit RGB (color type 2), non-interlaced

## Decoder output

- Decoded representation: unfiltered packed RGB scanline bytes
- Expected byte count: 5472 × 3080 × 3 = 50,561,280 bytes
- Actual byte count: 50,561,280 bytes
- SHA-256 of decoded output:
  `494eda2e8fafdcc95420dc6f70c634f4aaa8fd6f165f02171dd1299a7f4a7aba`

## Independent comparison

The C decoder tool `tors-format-png-decode-file` decoded the committed
reference image. The CI verifier then loaded the original image with Pillow
and compared the complete decoded RGB byte sequence against the C decoder
output.

Result: **50,561,280 of 50,561,280 bytes matched exactly**.

The test is reproducible in the `TORS PNG research module` GitHub Actions
workflow. Run:
[PNG research workflow](https://github.com/maslaim5467-afk/TORS/actions/runs/50805880161)

## Additional unit coverage

The synthetic C test exercises all 25 possible combinations of filter types
0–4 on the first and second rows of a 2×2 RGB8 image. Its compressed zlib
stream is split across two IDAT chunks, testing IDAT concatenation as well as
left, above, and upper-left predictor dependencies. An invalid filter value
is also rejected.

## Scope and limitations

This result demonstrates exact scanline reconstruction for **one real,
non-interlaced, 8-bit RGB PNG**. It does not establish compatibility with all
PNG profiles or files. Adam7 interlacing, full color conversion, palette
expansion, tRNS application, color management, and TORS-specific PNG
compression are not implemented.

This is an offline decode and correctness experiment. It does not reduce the
size of the PNG, define a TORS transfer representation, or measure network
savings. No compression ratio is claimed.
