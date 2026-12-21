# TORS-PNG container — version 1.0

**Status:** Initial research protocol; exact-byte wrapper with RAW fallback and
optional GZIP payload compression. It is not a PNG-specific image codec and is
not yet a general PNG support claim.

## Design goals

- Preserve the original PNG byte stream exactly.
- Make the complete encoded representation self-describing and versioned.
- Include all framing and integrity overhead in size measurements.
- Use a compressed representation only when it is smaller after the complete
  36-byte header is included.
- Keep the payload codec identifier independent of future image codecs.

## Binary layout

All multi-byte integer fields are unsigned and big-endian. The fixed header is
36 bytes. The payload immediately follows the header and occupies exactly the
number of bytes stated in the header.

| Offset | Size | Field | Version 1.0 meaning |
|---:|---:|---|---|
| 0 | 4 | Magic | ASCII TPNG |
| 4 | 1 | Major version | 1 |
| 5 | 1 | Minor version | 0 |
| 6 | 1 | Payload codec | 0 = raw PNG bytes; 1 = GZIP member (RFC 1952) |
| 7 | 1 | Flags | Bit 0 = exact original PNG bytes; all other bits reserved and zero |
| 8 | 2 | Header size | 36 |
| 10 | 2 | Reserved | Must be zero |
| 12 | 8 | Original size | Original PNG size in bytes |
| 20 | 8 | Payload size | Number of bytes after this header |
| 28 | 4 | Original CRC-32 | zlib/IEEE CRC-32 of the complete original PNG byte stream |
| 32 | 4 | Header CRC-32 | CRC-32 of header bytes 0 through 31 |

### Payload codecs

**Codec 0 — RAW:** Payload is the original PNG byte stream unchanged. Its
payload size must equal the original size.

**Codec 1 — GZIP:** Payload is one complete GZIP member that decompresses to
exactly the original PNG byte stream. The decoder rejects trailing bytes,
truncated streams, incorrect decompressed lengths, and checksum mismatches.

### Encoder selection rule

The encoder evaluates GZIP and chooses it only when:

    36 + gzip_size < original_png_size

Otherwise it selects RAW. This means the decision includes the complete
container header; a tiny payload saving that cannot pay for the header is not
presented as a size reduction. RAW remains an exact fallback, although its
container is 36 bytes larger than the original PNG.

## Decoder validation

A v1.0 decoder must:

1. Check magic, major/minor version, header length, flags, and reserved bytes.
2. Check the header CRC before trusting lengths.
3. Reject unknown codec identifiers.
4. Require the payload length to match the exact bytes remaining in the file.
5. For RAW, require payload_size == original_size.
6. For GZIP, require one complete member, exact input consumption, and exact
   decompressed size.
7. Verify the original PNG CRC-32 and validate the reconstructed PNG structure.

## Current implementation scope

The initial C17 implementation uses zlib's GZIP wrapper (DEFLATE level 3,
maximum zlib memory level) and a RAW fallback. The selected encoder settings
are implementation parameters, not wire-format requirements. It is intended
to establish versioning, framing,
byte-order, length checks, checksums, and exact fallback behavior before
adding image-domain coding tools.

The current implementation is deliberately narrow: one PNG stream per
container, no concatenated frames, no metadata extraction, no random access,
no chunk-level transformation, no color conversion, and no PNG-specific
prediction/entropy coding. Future codec IDs and optional TLV metadata require a
new protocol revision or a formally specified extension; v1.0 reserved fields
must not be repurposed silently.

## Validation

The C unit tests cover RAW selection, GZIP selection, exact byte reconstruction,
size query, header CRC rejection, payload checksum rejection, and bad magic.
The reference-image workflow runs the pinned 5472 × 3080 CC0 PNG through the
container, decodes it, checks byte-for-byte equality and SHA-256, and measures
the full container size including the header.

See the generated report under
experiments/formats/png/container-v01/latest/ after a successful reference
trial. Results are sample-specific and do not establish network savings.


## Observed reference-image trial — 2026-12-21

The pinned \`archive-cc0.png\` reference is 21,897,288 bytes. The v1.0 encoder
selected GZIP and produced a 21,882,077-byte payload. Adding the 36-byte header
gave a complete container of 21,882,113 bytes: 15,175 bytes (0.069301%) below
the original. The decoder reconstructed the original PNG byte-for-byte and
the SHA-256 values matched:
\`d23c44971761955f1db8c17cbb0f633e30779db48954faec8abc902552ba8d24\`.

This is one offline sample using a generic GZIP payload wrapper, not proof of
general PNG compression or network savings. The committed measurements are in
\`experiments/formats/png/container-v01/report.md\` and
\`experiments/formats/png/container-v01/results.json\`.
