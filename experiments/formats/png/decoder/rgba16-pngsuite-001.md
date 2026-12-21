# PNG RGBA16 conversion — PNG Suite experiment 001

**Status:** PASS for the tested sample and conversion profile. This is a pixel-conversion test, not a byte-for-byte PNG container round trip.

## Source

- Sample: `basi0g16.png` from the PNG Suite corpus in the pinned `gagern/pngjs2` test tree.
- Pinned source revision: `7f456bacda07112e5047965cb4a0dfe1325c2190`.
- Git blob ID: `a9f28165efd4a6eaab890f3f46eaab0812614046`.
- Source SHA-256: `d354026bdd0aa6ed7bedea7c92e5eef2ebbd4854848b8a0a48f562cc71bfe80f`.
- Dimensions: 32 × 32 (1,024 pixels).
- PNG profile: 16-bit grayscale, Adam7 interlacing (color type 0).
- License/provenance: PNG Suite test corpus; the exact upstream revision and file are pinned in the workflow.

## Output contract

The API `tors_png_decode_rgba16()` emits tightly packed RGBA pixels. Each channel is a 16-bit unsigned sample serialized as two big-endian bytes, in R, G, B, A order. Each pixel therefore occupies 8 bytes.

For 16-bit source data, the channel sample is retained exactly. The grayscale value is replicated to R, G, and B; alpha is opaque (`65535`). This conversion normalizes the source color type into RGBA and is not a byte-identical reconstruction of the PNG file.

## Independent comparison

The dedicated PNG workflow decoded the image with the new RGBA16 API and compared each output pixel against the original integer grayscale samples read by Pillow. The Pillow reference was not converted to RGBA8.

| Check | Observed result |
|---|---:|
| Decoder status | PASS |
| Independent Pillow comparison | PASS |
| Pixel samples compared | 1,024 |
| Output dimensions | 32 × 32 |
| Output size | 8,192 bytes |
| Output SHA-256 | `20d11e4ea6ebbc72542062f757cd6ad0c3e65e032a446f221f3efce6ea101f01` |

Every decoded pixel matched the Pillow 16-bit grayscale integer value in all three color channels; every alpha channel was `65535`.

## Synthetic C coverage

The decoder test suite also checks:

- exact 16-bit grayscale and RGB sample preservation;
- 16-bit grayscale and RGB `tRNS` key matching against source samples;
- exact 16-bit gray-alpha and RGBA channels;
- 8-bit expansion by ×257 and packed 2-bit grayscale scaling;
- indexed palette RGB and `tRNS` alpha expansion;
- Adam7 16-bit grayscale reconstruction;
- explicit big-endian serialization;
- output size query and undersized-buffer handling;
- rejection of RGBA16 size multiplication overflow before pixel allocation.

The final overflow-guard test was added after the successful dedicated PNG run described below; the subsequent repository-wide C17 workflow passed with that test included.

## Dynamic-analysis and fuzz evidence

The RGBA16 path is included in the bounded Clang/libFuzzer harness and in the sanitizer-built CLI executions. In the successful 30-second bounded run, the combined inspector/decoder harness completed 11,230,804 executions, reached 309 coverage counters and 642 features, and retained a corpus of 76 files (15,600 bytes). Peak reported RSS was 557 MiB. No crash, AddressSanitizer finding, UndefinedBehaviorSanitizer finding, or timeout was reported.

The separate sanitizer build, PNG inspector/decoder C tests, and executions of the ten configured real PNG inputs completed successfully. These are bounded dynamic-analysis results on a GitHub-hosted Linux runner, not a proof of memory safety or universal PNG compatibility.

## CI records

- PNG research workflow with RGBA16, precision/tRNS tests, Pillow comparison, sanitizer execution, and fuzzing: [run 50816230250](https://github.com/maslaim5467-afk/TORS/actions/runs/50816230250) — completed successfully.
- Repository-wide C17 workflow for that test expansion: [run 50816230111](https://github.com/maslaim5467-afk/TORS/actions/runs/50816230111) — completed successfully.
- The later checked output-size overflow test passed in repository-wide C17 workflow [run 50816694825](https://github.com/maslaim5467-afk/TORS/actions/runs/50816694825).
- The follow-up dedicated PNG workflow for the overflow-test revision was still queued/running at the time this report was written: [run 50816497346](https://github.com/maslaim5467-afk/TORS/actions/runs/50816497346). It is not counted as a successful run here.

## Limits

This result validates the tested 16-bit grayscale Adam7 sample and the listed synthetic cases only. The real independent comparison corpus still needs 16-bit RGB, 16-bit alpha-bearing images, palettes, and additional interlaced/non-interlaced sources.

The API performs pixel conversion; it does not preserve ancillary chunks, ICC profiles, gamma/chromaticity metadata, or the original compressed IDAT stream. No PNG compression codec, compression ratio, or network saving is claimed.
