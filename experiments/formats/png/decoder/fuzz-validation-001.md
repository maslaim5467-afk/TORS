# TORS-PNG bounded fuzz validation — experiment 001

**Status: PASS — 7,622,725 libFuzzer executions with no crash or sanitizer report.**

## Harness

- Source: `formats/png/tests/fuzz_png.c`
- Engine: LLVM libFuzzer (Clang)
- Instrumentation: AddressSanitizer + UndefinedBehaviorSanitizer
- Entry points exercised: `tors_png_inspect()`,
  `tors_png_decode_scanlines()`, and `tors_png_decode_rgba8()`
- Time budget: 30 seconds
- Per-input timeout: 2 seconds
- Maximum input length: 1 MiB
- RSS limit: 1,024 MiB
- Maximum decoded pixel count: 262,144 pixels
- Maximum temporary packed output: 8 MiB
- Maximum RGBA8 output: 1 MiB

The explicit input and output limits keep mutation testing bounded and avoid
allowing arbitrary IHDR dimensions to cause unbounded allocations.

## Seed corpus

The workflow seeds libFuzzer with 15 pinned PNG Suite files already downloaded
and verified by Git blob identifiers. Seed sizes ranged from 154 to 1,594
bytes; combined seed size was 9,380 bytes.

The seeds cover grayscale, truecolor, indexed palette, alpha-bearing images,
Adam7, and tRNS transparency profiles.

## Observed result

- Executions: **7,622,725** in approximately 31 seconds.
- Final coverage counters: **273**.
- Final feature count: **585**.
- Final retained mutation corpus: 75 files / 15,400 bytes.
- Peak reported RSS: **452 MiB**.
- Crashes: none.
- AddressSanitizer findings: none.
- UndefinedBehaviorSanitizer findings: none.
- Timeout findings: none.

The workflow continued through the Pillow RGBA8 comparisons and the
sanitizer-built real-file decode step after fuzzing.

## Reproducibility

- Dedicated PNG workflow:
  https://github.com/maslaim5467-afk/TORS/actions/runs/50813658394
- Repository-wide C17 workflow:
  https://github.com/maslaim5467-afk/TORS/actions/runs/50813658402
- Commit: `8e7d23d6d045db484da70ea973cf22f96daa4528`

Both workflow runs completed with `conclusion=success`.

## Scope and limits

This is a short, bounded fuzz run over the listed seed corpus and dimensions.
It does not prove parser or decoder safety. The harness deliberately skips
inputs over 1 MiB and images over 262,144 pixels; it therefore does not fuzz
large-image allocation paths or the full 21.9 MB reference file. Longer
scheduled fuzzing, expanded malformed-chunk seeds, and additional compiler
targets remain useful future work.

No compression ratio or network saving is claimed.
