# TORS-PNG sanitizer validation — experiment 001

**Status: PASS — PNG tests and real corpus decode completed under ASan/UBSan.**

## Instrumentation

The PNG workflow now builds a separate Debug configuration using GCC
AddressSanitizer and UndefinedBehaviorSanitizer:

```sh
cmake -S . -B build-sanitize -DCMAKE_BUILD_TYPE=Debug \
  -DCMAKE_C_FLAGS="-fsanitize=address,undefined -fno-omit-frame-pointer" \
  -DCMAKE_EXE_LINKER_FLAGS="-fsanitize=address,undefined"
cmake --build build-sanitize --parallel --target \
  tors-format-png-inspect tors-format-png-tests \
  tors-format-png-decoder-tests tors-format-png-decode-file \
  tors-format-png-decode-rgba8-file
ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 \
UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
  ctest --test-dir build-sanitize --output-on-failure \
  -R "^tors-format-png-(tests|decoder-tests)$"
```

The same sanitizer-built inspector and both decoder command-line tools are
then run against ten real corpus inputs:
- committed 5472×3080 CC0 RGB reference;
- Adam7 RGBA, grayscale, 16-bit grayscale, and indexed palette samples;
- grayscale tRNS, RGB tRNS, two indexed tRNS variants, and grayscale-alpha
  Adam7 samples.

For every input, the workflow runs structural inspection, packed scanline
decode, and RGBA8 decode. Leak detection and halt-on-error are enabled.

## Result

- Sanitizer build: **PASS**.
- PNG inspector and decoder unit tests: **PASS**.
- Real reference-image Pillow comparison: **PASS**.
- PNG Suite packed scanline comparisons: **PASS**.
- PNG Suite RGBA8 comparisons: **PASS**, six samples.
- Sanitized real-corpus executions: **PASS**, ten inputs.
- AddressSanitizer reports: none.
- UndefinedBehaviorSanitizer reports: none.
- LeakSanitizer reports: none.

## Reproducibility

- Dedicated PNG workflow:
  https://github.com/maslaim5467-afk/TORS/actions/runs/50813339602
- Repository-wide C17 workflow:
  https://github.com/maslaim5467-afk/TORS/actions/runs/50813339618
- Commit: `d2f6739fd3b66f2b68d178d12efd6567da3d8fd7`

Both workflow runs completed with `conclusion=success`.

## Scope

This provides sanitizer evidence for the listed tests and ten real files on the
GitHub-hosted Linux runner. It is not a formal proof of memory safety and does
not replace fuzzing, broader malformed-input testing, or testing on other
compilers and architectures. No PNG compression or network-saving claim is
made.
