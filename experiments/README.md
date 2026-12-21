# TORS Experiments

This directory contains reproducible experiments. Every experiment must state its
measurement boundary and must validate the received content before reporting a
saving.

## Criterion 01 — pre-download size inspection

### Objective

Determine a resource's declared size before transferring its body, so a client
can make an informed retrieval decision without first downloading the resource.

### Initial observation

A public GitHub Git Trees API response reported the following blob metadata for
`imageio/test_images/IMG_0001__frame.raw`:

- Declared blob size: **16,137,600 bytes** (about 15.39 MiB).
- The size was read from repository metadata.
- The file body was **not downloaded** in that check.

This is a metadata-inspection demonstration, not yet an HTTP `HEAD` experiment
and not evidence of reduced network usage. Git object metadata and HTTP response
headers are different measurement paths.

### Implementation requirements

The first C17 implementation should:

1. Accept a resource URL.
2. Attempt an HTTP `HEAD` request and inspect `Content-Length`.
3. Record the response status, final URL, content type, and whether the size is
   known.
4. Handle redirects and servers that reject or misimplement `HEAD`.
5. If size is unavailable, report it as unknown; do not silently download the
   body just to discover its size.
6. Keep metadata/request bytes separate from resource-body bytes in metrics.

A later experiment may compare `HEAD` with a carefully bounded range request
where supported. Neither method guarantees that every server reports a usable
size. Dynamic responses, compression, chunked transfer, and content negotiation
can change what size means.

### Required measurements

Record request/response header bytes where measurable, resource-body bytes
(should be zero for a successful metadata-only check), status, declared length,
duration, and fallback behavior. Distinguish application-level counts from
transport/interface counters.

## Experiment 02 — TORS-R12 exact reversible RAW predictor

### Target sample

- Repository: `imageio/test_images`
- File: `IMG_0001__frame.raw`
- Git blob metadata size: **16,137,600 bytes**.
- Companion metadata describes a 3280 × 3280, 12-bit, big-endian packed
  Bayer/light-field RAW sample.
- The metadata-derived sample count is 10,758,400 and the packed 12-bit size
  computes to 16,137,600 bytes. The binary payload has not yet been downloaded
  and independently inspected, so the exact packing convention still requires
  verification against the actual bytes.

### Success criterion

The decoder must reconstruct every original 12-bit sensor sample exactly.
For the eventual packed-file round trip, the reconstructed original byte stream
must also match the source byte-for-byte (and SHA-256 must match). No pixel
values, bit depth, sample order, or source bytes may be altered. Metadata
preservation is not part of this first transform yet; the initial target is the
RAW sample payload only, with metadata handled separately and explicitly later.

### First implementation — prototype status

The initial C17 prototype is available in:

- `include/tors/tors_r12.h`
- `src/tors_r12.c`
- `tests/test_r12.c`

It accepts unpacked 12-bit samples (one `uint16_t` per pixel), applies a
reversible median edge predictor using same-Bayer-parity neighbors at offsets
of two pixels, maps signed residuals with ZigZag, and emits unsigned varints.
The decoder reconstructs samples in raster order.

This is currently a **predictor/residual transform**, not a complete file
container and not yet a proven compressor. It does not yet parse the source
packed-RAW byte layout, preserve the companion metadata, or include an entropy
coder. The next steps are to verify the actual packing, add safe unpack/pack
routines, run on the real sample, and compare the transform plus suitable
entropy coders against direct Zstandard and zlib baselines.

### Required measurements

For each candidate, record original payload bytes, transformed bytes, final
compressed bytes, encode/decode time, peak memory, and exact round-trip result.
A candidate is a compression success only if its final transmitted
representation is smaller than the original. Exact reconstruction with no
size reduction is a correctness success but not a compression success.

### Current prototype test

The synthetic unit test checks exact sample round-trip, rejects samples above
4095, and rejects a truncated residual stream. It does not constitute a result
on the 15.39 MiB target image.

## Image optimization research — exact lossless target

### Research goal

Develop and evaluate TORS's own image-optimization pipeline to reduce the number
of bytes transferred while preserving the decoded image exactly.

For this workstream, **lossless** means exact decoded pixel equality under a
predeclared comparison definition. A visually indistinguishable image is not
sufficient to claim losslessness.

### Candidate research directions

- Inspect image format, dimensions, bit depth, color model, alpha channel,
  metadata, and existing encoding before choosing a transformation.
- Test lossless re-encoding and format-specific optimization.
- Investigate whether nonessential metadata can be omitted, while explicitly
  defining whether metadata preservation is part of the required fidelity.
- Compare the candidate output against the original decoded pixel data and
  verify output integrity.
- Retain the original or fall back when optimization increases size, fails
  validation, or costs more than the expected benefit.

### Hard constraints

- No lossy quantization, chroma subsampling, resizing, or color alteration in
  the exact-lossless track.
- Do not assume every image can be made smaller. Already-compressed inputs may
  not benefit; a valid result may be zero savings or a larger output.
- Report the encoded byte reduction separately from metadata removal.
- Report CPU time, memory use, and end-to-end transfer impact as well as size.
- A transformation performed after the original image crossed the metered
  connection does not save that original transfer. To reduce mobile-data
  consumption, the smaller representation must be produced and selected before
  the bytes cross that connection (for example, by an integrated client and
  cooperating origin/server).

## Experiment 03 — localhost transfer baseline

### Purpose

Establish a controlled TCP loopback baseline before testing any optimization.
This experiment is intended to validate the measurement harness, not to claim
reduced mobile-data usage.

### Planned comparison

- **Baseline:** transfer the complete test payload.
- **Candidate:** transfer a transformed representation only when both endpoints
  explicitly support that representation.
- **Validation:** reconstruct the received payload and compare its length and
  content checksum with the original.
- **Measurements:** application bytes sent and received, transfer duration,
  transformation duration, and correctness result.

### Required reporting

Each result must identify:

- OS and kernel version;
- compiler and build configuration;
- payload generator and deterministic seed;
- payload size and content characteristics;
- whether the connection is localhost, LAN, or a metered interface;
- exactly which bytes are counted (application payload, protocol framing,
  transport, or interface counters);
- number of repetitions and summary statistics.

### Interpretation limits

A localhost result validates code paths and application-level accounting only.
It does not establish savings on a physical or metered network. TCP/IP headers,
retransmissions, VPN encapsulation, link-layer overhead, and unrelated traffic
are outside application-byte counters unless separately measured.

No result may be described as a reduction in mobile data usage unless it is
measured at the user's relevant metered network boundary under a documented,
repeatable workflow.

## Experiment 04 — reproducible JPEG download and lossless baseline

### Source image

- Wikimedia Commons file: [Public domain photography 04.jpg](https://commons.wikimedia.org/wiki/File:Public_domain_photography_04.jpg)
- Original dimensions: 3016 × 4032.
- Reported source size: 9.3 MB.
- License: CC0 1.0, according to the source file page.
- The source page and license must remain linked in any redistribution or experiment report.

### C17 implementation

- Program: `tools/tors_image_trial.c`
- Executable: `tors-image-trial`
- Dependencies: libcurl for HTTP(S) download and zlib for a lossless DEFLATE baseline.
- Manual workflow: `.github/workflows/image-trial.yml`
- Output directory: `experiments/test-images/`

Run locally after installing libcurl and zlib development packages:

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
mkdir -p experiments/test-images
./build/tors-image-trial "https://commons.wikimedia.org/wiki/Special:Redirect/file/Public_domain_photography_04.jpg" experiments/test-images
```

The program downloads the source image, saves the exact original bytes, creates a zlib-compressed candidate, decompresses that candidate, and checks byte-for-byte equality. The report records HTTP status, actual response-body bytes, original size, candidate size, and exact round-trip status.

### Critical interpretation

This first JPEG run is a **lossless compression baseline**, not a TORS-specific image codec and not proof of network savings. The candidate is created after the source download, so this run itself transfers the original image in full. JPEG is already compressed, and the zlib candidate may be larger than the original.

The current TORS-R12 predictor is designed for unpacked 12-bit Bayer samples and must not be applied to JPEG bytes. A JPEG-specific TORS method must be separately designed and validated before it can be compared. To demonstrate actual transfer savings, the candidate representation must be generated before delivery and then downloaded as the selected representation from a cooperating origin or test server.

### Expected artifacts

- `original.jpg` — downloaded source image.
- `candidate.zlib` — lossless DEFLATE stream of the original file bytes.
- `report.txt` — measurements and exact round-trip result.

The workflow can be started manually from the repository's Actions tab. It commits generated artifacts to this directory. The test intentionally retains a negative result if the candidate is larger.

## Experiment 05 — JPEG lossless Huffman optimization

### Hypothesis

Some JPEG files may contain non-optimal Huffman entropy tables. Rewriting the JPEG
with `jpegtran -optimize` may reduce the encoded file size without changing any
decoded pixel. This is a format-specific lossless baseline, not yet a TORS-native
codec.

### Method

- C17 driver: `tools/tors_jpeg_trial.c` (`tors-jpeg-trial`).
- Download source bytes using libcurl.
- Generate a candidate with
  `jpegtran -copy all -optimize` from libjpeg-turbo.
- Decode both files with the same `djpeg -pnm` implementation and compare the
  resulting PPM byte streams exactly.
- Preserve JPEG extra markers using `-copy all`; the later Experiment 07
  adds a byte-for-byte APP0-APP15/COM segment audit.
- Keep the candidate even when it is larger; the report records negative savings.

### Run

Install `libcurl4-openssl-dev`, `libjpeg-turbo-progs`, CMake, and a C17
compiler, then:

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
mkdir -p experiments/jpeg-lossless
./build/tors-jpeg-trial "https://commons.wikimedia.org/wiki/Special:Redirect/file/Public_domain_photography_04.jpg" experiments/jpeg-lossless
```

### Success criteria and limits

- `decoded_pixel_exact_match=PASS` is required for correctness.
- Compression success requires candidate JPEG bytes to be strictly smaller.
- This is an offline benchmark: the original is downloaded before the candidate
  is generated. It does not reduce bytes in this run.
- `-copy all` requests marker preservation, but exact metadata equivalence is
  not yet asserted. Pixel equality and metadata preservation are separate tests.
- This method is an established baseline from libjpeg-turbo; it is not claimed
  as a novel TORS algorithm.

### Artifacts

The manual workflow `.github/workflows/jpeg-trial.yml` stores the original JPEG,
optimized candidate, and report under `experiments/jpeg-lossless/`.


## Experiment 06 — sequential versus progressive JPEG representation

### Question

Can a JPEG be represented with fewer bytes by changing its entropy-coded
representation from sequential to progressive (or vice versa), while preserving
the decoded pixels exactly?

### Method

The C17 driver `tools/tors_jpeg_trial.c` now creates two candidates from the
same downloaded source:

1. Sequential Huffman optimization:
   `jpegtran -copy all -optimize`.
2. Progressive Huffman optimization:
   `jpegtran -copy all -progressive -optimize`.

Both candidates are decoded with the same `djpeg -pnm` decoder and compared
byte-for-byte against the decoded original. The driver also inspects the source
Start Of Frame marker to report whether the input is baseline or progressive
DCT (among other JPEG frame types). It selects the smallest candidate that
passes pixel equality; if neither is smaller, it retains a valid candidate and
reports the negative or zero reduction.

### Acceptance criteria

- Both candidates must decode to exactly the same PPM byte stream as the
  original under the same decoder.
- A compression win exists only if the selected candidate is strictly smaller.
- Metadata copying is requested with `-copy all`; see Experiment 07 for the
  APP0-APP15/COM marker audit and its explicitly limited scope.
- This is still an offline benchmark: candidates are created after downloading
  the original, so the experiment itself does not reduce network transfer.
- The method is a comparison of established libjpeg-turbo functionality, not
  a claim of a novel TORS codec.

### Artifacts

The JPEG workflow records the original, sequential candidate, progressive
candidate, selected candidate, and `jpegtran-report.txt` under
`experiments/jpeg-lossless/`. The workflow runs manually or automatically
when the JPEG trial driver or its workflow changes.


### Additional input — baseline/structure contrast sample

To avoid drawing conclusions from one progressive photograph alone, the workflow
also runs the same C17 driver against
[JPEG example JPG RIP 100.jpg](https://commons.wikimedia.org/wiki/File:JPEG_example_JPG_RIP_100.jpg)
from Wikimedia Commons. The file page identifies the author as Toytoy at
English Wikipedia and offers the image under CC BY-SA 3.0 (with additional
compatible license choices listed on the page). Attribution and license details
must accompany redistribution. The sample is 313 × 234 pixels and approximately
81 KB; it is a format-structure test, not a substitute for large photographic
corpora.

The C17 parser determines the actual SOF marker at runtime. We do not assume
this file is baseline merely from its name or age. The report's
`original_jpeg_frame_type` field is the evidence for its actual coding type.


### Observed results (2026-12-20)

| Input | Source frame type | Original bytes | Sequential bytes | Progressive bytes | Selected result |
|---|---:|---:|---:|---:|---|
| Public_domain_photography_04.jpg | SOF2 progressive | 9,747,864 | 10,256,527 | 9,747,864 | 0 bytes saved |
| JPEG_example_JPG_RIP_100.jpg | SOF0 baseline | 83,261 | 83,261 | 82,826 | 435 bytes saved (about 0.52%) |

All four candidate decodes matched the original decoded PPM byte stream exactly.
For the progressive source, the progressive candidate was also byte-for-byte
identical to the original. For the baseline sample, the progressive candidate
changed the JPEG bitstream while preserving decoded pixels and reduced its size
by 435 bytes.

These two samples demonstrate that the result depends on the source's existing
JPEG representation. They do not establish a general compression rate. The
second image is only 313 × 234 pixels; a larger and more diverse corpus is
required before drawing broader conclusions. The initial Experiment 06 reports
predate the completed marker-audit implementation; rerun results are recorded
separately after the corrected driver completes. Both runs generate candidates
after downloading the original, so neither run measures actual network savings.

## Experiment 07 — JPEG metadata marker audit

### Purpose

Close the metadata-preservation gap in the sequential/progressive JPEG trials.
The C17 JPEG driver now extracts and compares APP0-APP15 and COM marker
segments from the original and each candidate.

### Parser behavior

- Starts from the JPEG SOI marker and walks marker segments through EOI.
- Captures APP0-APP15 and COM segment marker, declared length, payload, and
  ordering into a temporary audit stream.
- Parses SOS headers and skips entropy-coded scan data correctly.
- Treats FF00 as a stuffed data byte and RST0-RST7 as restart markers.
- Resumes marker parsing when a non-stuffed, non-restart marker terminates a
  scan, so metadata between progressive scans is not silently skipped.
- Compares the extracted metadata streams byte-for-byte.

The comparison uses canonical FF marker prefixes. It verifies marker type,
segment length, payload bytes, and ordering. It does not compare the number of
FF fill bytes preceding a marker, nor does it claim equivalence of non-APP/COM
coding markers or all possible application-specific semantics.

### Strict candidate acceptance

A candidate is eligible for selection only when all of the following hold:

1. Decoded pixel stream exactly matches the original under the same decoder.
2. APP0-APP15 and COM metadata marker streams exactly match the original.
3. Candidate JPEG size is strictly smaller than the original.

If no candidate passes all three conditions with a strict size reduction, the
driver copies the original into the selected-candidate path. A zero-byte or
negative saving is not reported as a compression win.

### Current implementation status

The C17 implementation now reports separate sequential/progressive metadata
match results and removes temporary audit streams after comparison. The first
workflow run completed before the report fields were corrected, so its reports
cannot be used as evidence for metadata preservation. A fresh successful run
of the corrected driver is required before recording measured metadata results. The parser's audit scope is deliberately explicit: APPn/COM segment
identity and ordering are checked, but this is not yet a full semantic audit of
EXIF, ICC, XMP, IPTC, thumbnails, or every vendor-specific metadata convention.


## Experiment 08 — TORS-JP v0.1 container envelope

### Purpose

Introduce a small, versioned C17 container that carries an opaque metadata
section separately from an exact JPEG payload. Version 0.1 is deliberately an
envelope and correctness prototype, not a JPEG optimizer or a compression
format.

### Binary layout

All integer fields are unsigned little-endian values.

| Offset | Width | Field |
|---:|---:|---|
| 0 | 8 bytes | Magic: `TORSJP01` |
| 8 | 2 bytes | Version: 1 |
| 10 | 2 bytes | Flags: 0 (reserved; nonzero rejected) |
| 12 | 8 bytes | Metadata section length |
| 20 | 8 bytes | JPEG payload length |
| 28 | variable | Metadata bytes, followed by exact JPEG bytes |

The total container size must equal 28 + metadata length + JPEG length. Extra
trailing bytes, truncated sections, unsupported versions, unknown flags, and
invalid magic are rejected.

### C17 implementation

- Public API: `include/tors/tors_jp.h`
- Implementation: `src/tors_jp.c`
- Tests: `tests/test_jp.c`
- The module is part of `tors_core` and the test is registered with CTest.

The packer copies the caller-provided metadata bytes and JPEG bytes without
rewriting either section. The unpacker returns both sections byte-for-byte.
The API uses caller-owned buffers and does not allocate memory internally.

### Scope and limitations

The metadata section is currently opaque; v0.1 does not parse EXIF, ICC, XMP,
IPTC, or JPEG APP/COM markers, and it does not remove metadata from the JPEG
payload. The original JPEG is retained intact inside the payload. This choice
makes exact JPEG reconstruction testable before introducing a JPEG-aware
splitter and reinsertion map.

The envelope adds 28 bytes plus the supplied metadata length. It is therefore
not a compression success and is not expected to reduce transfer size. No
network savings are claimed. Later versions may define typed metadata records,
integrity checks, and a JPEG marker extraction/reconstruction layer, each with
independent tests and exact round-trip validation.

## Experiment 09 — TORS-JP typed metadata TLV records

### Purpose

Provide a deterministic binary structure for metadata values before writing a
JPEG marker extraction layer. The envelope itself remains wire-compatible with
TORS-JP v0.1: its metadata section can hold either arbitrary opaque bytes or a
sequence of TLV records. This addition does not change the envelope version or
the pack/unpack API.

### Record layout

Each record is encoded as:

| Field | Width | Encoding |
|---|---:|---|
| Type | 2 bytes | Unsigned little-endian; zero is reserved and rejected |
| Length | 4 bytes | Unsigned little-endian byte count |
| Value | Variable | Exact bytes, including possible zero bytes |

Records are concatenated without padding. Unknown nonzero types and duplicate
types are accepted, and their original order is retained. This is intentional:
the generic TLV layer does not silently discard information or impose
application-specific duplicate rules. Type identifiers have no assigned
meaning yet; a later metadata specification must define the registry and
semantic constraints.

### C17 API and validation

- `tors_jp_tlv_write` writes one record into a caller-provided buffer.
- `tors_jp_tlv_next` returns a view into the metadata buffer and advances an
  offset; it does not allocate or copy value bytes.
- A zero-length value is valid.
- Type zero, truncated headers, truncated values, and offsets outside the
  metadata buffer are rejected.
- End of the complete TLV stream is reported separately from malformed input.
- The iterator accepts unknown and duplicate types; callers can decide how to
  interpret them without changing the container parser.

### Limits

This is a record-framing utility, not yet an EXIF/ICC/XMP/IPTC parser or a
JPEG marker splitter. It has no checksum or authentication mechanism. The
current TORS-JP envelope still carries JPEG bytes intact and does not compress
them. No transfer reduction is claimed.


## Experiment 10 — TORS-JP v0.2 container integrity

### Change

The TORS-JP writer now emits envelope version 2. It retains the v0.1 magic,
flags, and two 64-bit section lengths, and adds a 32-bit CRC-32 field at offset
28. Metadata begins at offset 32, followed by the exact JPEG payload.

The CRC-32/ISO-HDLC calculation covers header bytes 8-27 (version, flags, and
declared lengths) plus the complete metadata and payload byte sequences. The
magic is validated separately. A checksum mismatch is rejected before output
buffers are modified.

### Backward compatibility

The unpacker accepts both formats:

- Version 1: 28-byte header, no checksum.
- Version 2: 32-byte header, CRC-32 required and verified.

New writes use version 2. Existing version 1 containers remain readable.

### Tests and limits

Tests cover normal version 2 pack/unpack, metadata corruption, payload
corruption, and reading a hand-built version 1 container. CRC-32 detects
accidental data corruption; it is not a cryptographic hash, message
authentication code, or signature, and provides no protection against a
maliciously modified container. The TORS-JP format still stores JPEG payload
bytes without compression or marker extraction, so this change does not claim
any size or network saving.


## Experiment 11 — exact JPEG APPn/COM marker extraction and reinsertion

### Objective

Test whether JPEG APP0-APP15 and COM marker segments can be moved into the
TORS-JP metadata stream without changing any byte of the original JPEG after
reconstruction. The stripped stream retains every other byte, and each metadata
record stores its byte offset into that stripped stream.

### Encoding

The metadata stream uses TLV type `TORS_JP_TLV_JPEG_MARKER` (0x0001). Its value
is an 8-byte little-endian insertion offset followed by the exact marker bytes.
Repeated 0xFF fill bytes, marker code, length bytes, and payload are retained.
When multiple markers share an insertion offset, their TLV order defines their
original order.

### Parser behavior

- Requires JPEG SOI and EOI markers.
- Walks length-delimited marker segments outside entropy-coded scans.
- Handles stuffed FF00 bytes and restart markers as scan data.
- Detects markers between progressive scans.
- Preserves non-metadata markers, scan headers, entropy bytes, EOI, and trailing
  bytes in the stripped stream.
- Extracts APP0-APP15 and COM segments as ordered offset records.
- Uses a measure pass before writing output buffers; no internal allocation is
  performed.

The restore operation validates TLV framing, marker type and declared length,
record ordering, and insertion offsets before reconstructing the byte stream.

### Acceptance criteria

The reconstructed JPEG must have exactly the same byte count and compare
byte-for-byte equal to the original. A valid marker extraction is not itself a
compression win. The future packed representation must also include container
framing and the integrity field in the transmitted-size comparison. No network
saving is claimed by this offline round-trip experiment.

### Initial test coverage and limits

The C17 unit test uses a synthetic marker stream with a repeated-FF marker
prefix, APP0, a COM marker between two scans, stuffed scan data, and a restart
marker. It verifies exact reconstruction and rejects a truncated segment and
an out-of-range reinsertion offset.

This is a structural parser prototype, not yet validated across a large real
JPEG corpus or all JPEG extensions. Unusual marker placement, hierarchical
JPEG modes, arithmetic coding, DNL use, and vendor-specific streams require
further corpus testing before claiming broad compatibility.


## Experiment 12 — real JPEG TORS-JP marker extraction and container round trip

### Objective

Run the C17 TORS-JP APP0-APP15/COM extraction and reinsertion implementation
against the two real JPEG samples already used in Experiments 05-07.

### Procedure

After the existing JPEG workflow downloads each source image, the separate
`tors-jp-jpeg-file-trial` executable:

1. Reads the exact downloaded JPEG bytes.
2. Extracts APP0-APP15 and COM segments into ordered offset-based TLV records.
3. Stores all remaining JPEG bytes as the stripped payload.
4. Packs the TLV metadata and stripped payload into a TORS-JP v0.2 container.
5. Unpacks the container, restores the JPEG markers, and requires exact
   byte-for-byte equality with the original.
6. Writes the stripped payload, TLV metadata, complete container, restored
   JPEG, report, and SHA-256 values for the original and restored JPEG.

The workflow records all artifacts under each sample's experiment directory.
The SHA-256 values must match as an independent integrity check in addition
to the C byte comparison.

### Required interpretation

The final comparison is the **complete TORS-JP container size** against the
original JPEG size. Metadata bytes, stripped payload bytes, 32-byte container
header, and CRC-32 are all included. A smaller stripped payload alone is not
a compression success.

This is an offline representation experiment: the original JPEG is downloaded
before extraction. Even if the container is smaller, this workflow itself does
not save network bytes. Network savings require producing the selected
container before delivery and transferring that container instead of the
original JPEG.

### Scope

The current parser is an experimental JPEG marker-stream parser. Two real
images provide initial integration evidence, not proof of compatibility with
all JPEG coding processes, application-specific metadata, or malformed files.


## Experiment 13 — TORS-R12A adaptive RAW predictor and Rice codec

### Hypothesis

The fixed TORS-R12 predictor uses one median-edge predictor and one varint
representation for every sample. This can be inefficient when local RAW regions
have different spatial structure. TORS-R12A tests a block-adaptive alternative:
choose a predictor and a Rice parameter independently for each 16x16 block.

### Algorithm

For each block, the encoder evaluates four reversible predictors on the four
Bayer-parity planes:

1. Same-parity left neighbour.
2. Same-parity upper neighbour.
3. Rounded mean of left and upper neighbours.
4. Median-edge predictor using left, upper, and upper-left neighbours.

Missing edge neighbours use the available predictor neighbour, or zero when
neither exists. Signed residuals are ZigZag mapped. For each predictor, Rice
parameters 0 through 13 are evaluated using the exact bit cost. The block uses
the lowest-byte-cost Rice representation only when it is strictly smaller than
packed 12-bit samples for that block. Otherwise it stores the samples directly
as packed 12-bit values.

Each block begins with one control byte (predictor mode and Rice parameter).
The stream has a 16-byte versioned header containing dimensions and tile size.
Payload bits are MSB-first; each block is zero-padded to the next byte boundary.
The decoder validates the header, mode, parameter, padding, residual range,
dimensions, and exact end-of-stream.

### Implementation

- API: \`include/tors/tors_r12a.h\`
- C17 implementation: \`src/tors_r12a.c\`
- Tests: \`tests/test_r12a.c\`
- Synthetic benchmark: \`tools/tors_r12a_trial.c\`
- Executable: \`tors-r12a-trial\`

TORS-R12 remains unchanged for backward comparison. R12A is a separate format
and must not be confused with the previous R12 varint stream.

### Acceptance and fallback

Exact sample reconstruction is mandatory. The benchmark compares the complete
R12A stream, including its 16-byte header and per-block control bytes, against
the theoretical packed 12-bit payload size. It also compares against the
previous R12 varint transform.

At the caller level, the original packed RAW representation must be retained
whenever the complete R12A candidate is not strictly smaller. This avoids
expanding incompressible data. A codec result that reconstructs exactly but is
larger is a correctness pass, not a compression success.

### Current scope and limitations

The first benchmark is synthetic and in-memory: smooth gradients, piecewise
edges, and deterministic noise at 256x256 pixels. It does not yet test the
previously identified 3280x3280 real RAW sample. That sample's packed byte
layout and endian convention must be verified before an end-to-end file test.
The R12A stream also does not yet include a complete RAW file container,
camera metadata, or cryptographic integrity field.

No mobile-network saving is claimed. The encoded candidate must be selected
before transmission, and later transfer testing must count the complete bytes
crossing the relevant network boundary.


### Observed synthetic results — 2026-12-21

GitHub Actions run [50790774324](https://github.com/maslaim5467-afk/TORS/actions/runs/50790774324)
completed successfully on Ubuntu 26.04 with GCC 15.2.0 using the CMake
Release configuration. All five CTest suites passed, including
\`tors-r12a-tests\`. The benchmark used 256 × 256 = 65,536 generated samples.

| Deterministic input | Packed 12-bit baseline | Previous R12 varint | R12A candidate | R12A + original fallback |
|---|---:|---:|---:|---:|
| Smooth gradient | 98,304 bytes | 65,540 bytes | 33,101 bytes | 33,101 bytes |
| Piecewise edges | 98,304 bytes | 65,552 bytes | 33,252 bytes | 33,252 bytes |
| Deterministic noise | 98,304 bytes | 129,063 bytes | 98,576 bytes | 98,304 bytes |

The measured reductions for the smooth and piecewise-edge patterns were
**66.328%** and **66.174%**, respectively, against the packed 12-bit baseline.
For deterministic noise, the R12A candidate was 272 bytes larger than the
baseline; the caller-side minimum-size policy therefore selected the original
packed representation and reported 0% saving. All three R12A decodes matched
the generated input sample arrays exactly.

These results demonstrate that block-local predictor and Rice-parameter
selection can help on the tested synthetic spatial patterns, while the
raw-block fallback avoids making the noisy case worse at the selection layer.
They are not evidence of similar gains on camera sensor data. The benchmark
does not measure encode/decode latency, peak memory, packed-file parsing,
camera metadata, or bytes transferred over a network. The next decisive test
is the real 3280 × 3280 RAW sample after its actual packing and byte order
have been independently verified.


## Experiment 14 — real packed RAW test for TORS-R12A

### Source and metadata

The source is \`IMG_0001__frame.raw\` from the public
[\`imageio/test_images\` repository](https://github.com/imageio/test_images).
Its companion JSON declares 3280 × 3280 pixels, \`rawPacked\` representation,
12 bits per pixel, big-endian pixel packing, a 2 × 2 mosaic
\`r,gr:gb,b\`, and upper-left pixel \`b\`.

The workflow pins both Git blob identifiers and verifies the downloaded files
against them before decoding. The expected RAW payload is 16,137,600 bytes.

### Packing interpretation

The first implementation uses this 12-bit big-endian pair layout:
\`b0 = sample0 >> 4\`,
\`b1 = ((sample0 & 0x0f) << 4) | (sample1 >> 8)\`,
\`b2 = sample1 & 0xff\`.

The C17 helpers \`tors_r12a_unpack_12be\` and \`tors_r12a_pack_12be\` handle
this representation. Byte-for-byte repacking is required before accepting a
compression measurement. This proves reversibility of the byte mapping, but
does not by itself prove every sensor sample's semantic interpretation.

### Measurements

The C17 trial compares original packed RAW, the earlier R12 varint transform,
R12A, and zlib best-compression as a generic lossless baseline. R12A output is
decoded, compared sample-for-sample, and repacked to the original byte layout.
The original JSON sidecar is preserved unchanged and included in combined
payload-plus-metadata size totals. The full R12A header and per-block control
bytes count toward the candidate size.

### Limits

The original RAW and JSON are downloaded before the offline experiment, so
this is not evidence of network savings. The test covers the RAW payload codec,
not a complete camera-file container. If R12A is not smaller, selection falls
back to the original representation.


## Experiment 15 — compare TORS-R12A against zlib and Zstandard on real RAW

**Format-specific module:** implementation, API scope, build isolation, and the
latest validated result are documented in
[docs/formats/RAW12_R12A.md](../docs/formats/RAW12_R12A.md). Source code, tests,
and trial tools now live under `formats/raw12/r12a/`; generated reports live
under `experiments/formats/raw12/r12a/`.


### Objective

Determine whether TORS-R12A's reduction on the selected real Lytro RAW
sample is competitive with strong general-purpose lossless compressors.

### Method

The exact same packed RAW payload is independently encoded by:

- TORS-R12A, including its format header and per-block control bytes;
- zlib DEFLATE at level 9;
- Zstandard at levels 1, 3, 9, and 19.

Every general-purpose candidate is decompressed in the same C17 trial and
compared byte-for-byte with the original packed RAW payload. The JSON sidecar
is unchanged and its byte count is added to every complete representation
total. The selected representation is the smallest fully validated payload;
the original is retained whenever no candidate is smaller.

### Required result fields

The report records all candidate sizes, Zstandard version and levels,
encode/decode CPU times, exact round-trip status, selected method, and combined
payload-plus-metadata totals. Candidate output files are retained as workflow
artifacts for reproducibility.

### Interpretation

This is an offline file-compression comparison, not a network-saving result.
A real transfer saving requires the winning representation to be selected
before the data crosses the metered connection. One RAW fixture is not enough
to generalize across sensor layouts, cameras, or packed-RAW conventions.

### Observed results — 2026-12-21

GitHub Actions run [50792823556](https://github.com/maslaim5467-afk/TORS/actions/runs/50792823556)
completed successfully. All candidates passed exact decompression checks and
the RAW sample plus metadata sidecar were included in each total.

| Method | Encoded RAW bytes | RAW + unchanged JSON bytes | Reduction vs original total |
|---|---:|---:|---:|
| Original packed RAW | 16,137,600 | 16,140,413 | 0% |
| TORS-R12A | 11,554,014 | 11,556,827 | **28.398%** |
| zlib level 9 | 14,739,425 | 14,742,238 | 8.663% |
| Zstandard level 1 | 14,808,469 | 14,811,282 | 8.239% |
| Zstandard level 3 | 14,823,381 | 14,826,194 | 8.151% |
| Zstandard level 9 | 14,520,642 | 14,523,455 | 10.031% |
| Zstandard level 19 | 13,836,663 | 13,839,476 | 14.256% |

On this sample, TORS-R12A produced a complete representation **2,282,649 bytes
(16.494%) smaller** than the best Zstandard candidate, level 19. The JSON
metadata sidecar was unchanged and counted equally for all methods.

All zlib and Zstandard outputs decompressed exactly to the original packed RAW
bytes. TORS-R12A reconstructed the original 12-bit samples and repacked to the
same byte stream; the original and reconstructed SHA-256 values matched:
\`98adcc2ba507c3e2ed2861a43e853e121d45ff708d20bbc9e8b3a5064577340b\`.

CPU times on the hosted CI runner were approximately 1.375 s encode / 0.176 s
decode for R12A, 0.507 s encode / 0.090 s decode for zlib level 9, and 4.986 s
encode / 0.032 s decode for Zstandard level 19. These timings are machine- and
build-specific and are not mobile-device performance measurements.

This is strong evidence for the tested Lytro frame, not a general result across
camera RAW formats. The next algorithmic experiment should tune R12A's block
size and predictor-selection strategy over more real RAW samples, while
preserving strict whole-file fallback and exact reconstruction.



### Observed real-RAW block-size sweep — 2026-12-21

GitHub Actions run [50793905181](https://github.com/maslaim5467-afk/TORS/actions/runs/50793905181)
completed successfully. The C17 trial encoded the same pinned 3280 × 3280 RAW
sample with four block sizes. Each candidate was decoded, compared sample by
sample, repacked to the original 12-bit big-endian layout, and compared
byte-for-byte with the source. All four passed.

| Block size | R12A bytes | Encode CPU seconds | Decode CPU seconds |
|---:|---:|---:|---:|
| 8 × 8 | 11,701,066 | 1.280079 | 0.161262 |
| 16 × 16 | 11,554,014 | 1.183221 | 0.157806 |
| 32 × 32 | **11,532,255** | 1.145887 | 0.149387 |
| 64 × 64 | 11,558,919 | 1.146166 | 0.149907 |

The smallest tested representation was 32 × 32. It is 21,759 bytes smaller
than the prior 16 × 16 configuration, a relative candidate-size reduction of
about 0.188%. Against the original packed RAW plus unchanged JSON sidecar,
the best candidate is 11,535,068 bytes versus 16,140,413 bytes, saving
4,605,345 bytes or **28.533%**.

For context, the same run produced 14,739,425 bytes with zlib level 9 and
13,836,663 bytes with Zstandard level 19. All candidates passed exact
round-trip validation. On this single runner, the 32 × 32 R12A candidate took
about 1.146 seconds to encode and 0.149 seconds to decode; timings are
single-run observations, not stable performance guarantees.

The best 32 × 32 choice is specific to this one RAW sample and these four
tested sizes. It is not yet a universal default. The older 16 × 16
\`tors_r12a_encode()\` API remains unchanged for compatibility; the extended
API allows callers to choose among the tested block sizes. The offline test
still downloads the original before encoding and therefore does not measure
network savings.


## RAW12 R12A module boundary

The R12A codec is a format-family-specific component, not part of the generic
`tors_core` library. Its CMake target, public header, implementation, tests,
and experiment tools are isolated under `formats/raw12/r12a/`. Future format
families should use their own `formats/<family>/<codec>/` module, distinct
public include namespace, target name, tests, and experiment workflow. Shared
interfaces should be introduced only after multiple format modules have
demonstrated a stable common contract.


### Post-isolation verification — 2026-12-21

After moving R12A into its independent format module, both automated workflows
completed successfully:

- [C17 build, unit tests, and synthetic benchmark](https://github.com/maslaim5467-afk/TORS/actions/runs/50795201909).
- [RAW12 R12A real-file experiment and exact reconstruction](https://github.com/maslaim5467-afk/TORS/actions/runs/50795201920).

The refreshed machine report and matching SHA-256 values are stored at
`experiments/formats/raw12/r12a/report.txt` and
`experiments/formats/raw12/r12a/roundtrip-sha256.txt`.


## Experiment 16 — TORS-PNG packed scanline decoder

### Purpose

Validate the first independent PNG scanline-decoder library against both
synthetic filter fixtures and one real reference image. The objective is exact
pixel reconstruction, not compression.

### Implementation

- Decoder library: `formats/png/src/png_decode.c`
- Public API: `formats/png/include/tors/formats/png/png_decode.h`
- Synthetic C tests: `formats/png/tests/test_png_decode.c`
- File decoder tool: `formats/png/tools/png_decode_file.c`
- Independent verifier: `experiments/formats/png/tools/verify_decoder_with_pillow.py`
- Technical notes: `docs/formats/PNG_RESEARCH.md`

The synthetic tests exercise all 25 first-row/second-row filter combinations
(0–4) on a 2×2 RGB8 image, two concatenated IDAT chunks, packed 1-bit
grayscale, packed 4-bit palette indices, 16-bit grayscale, RGBA8, rejection
of an invalid filter, corrupted zlib input, and Adam7 raster reconstruction
for RGB8 and packed 1-bit grayscale. The real non-interlaced image test
compares TORS output byte-for-byte with Pillow.

### Observed real-image result — 2026-12-21

Reference: `archive-cc0.png`, 5472 × 3080, 8-bit RGB, non-interlaced.

- Original PNG: 21,897,288 bytes.
- Decoded RGB scanline output: 50,561,280 bytes.
- Independent Pillow comparison: **PASS — every byte matched**.
- Decoded output SHA-256:
  `494eda2e8fafdcc95420dc6f70c634f4aaa8fd6f165f02171dd1299a7f4a7aba`.

The exact per-sample details are recorded in
[reference decode report](formats/png/decoder/reference-decode-001.md).
The dedicated CI run
[50805880161](https://github.com/maslaim5467-afk/TORS/actions/runs/50805880161)
and the C17 build/test run
[50805880166](https://github.com/maslaim5467-afk/TORS/actions/runs/50805880166)
both completed successfully.

### Limits

This validates one non-interlaced 8-bit RGB file, not all PNG profiles.
Adam7 is implemented and has separate synthetic and real-sample validation
under Experiment 17. Palette expansion, tRNS application, color management,
and TORS-PNG compression are not implemented. This is an offline decode and
correctness experiment; it does not reduce file size or establish network
savings.


## Experiment 17 — TORS-PNG Adam7 scanline reconstruction

### Purpose

Validate the seven-pass Adam7 reconstruction path using both synthetic
fixtures and an independently published PNG Suite test file. The decoder must
scatter pass samples into the final raster exactly, including packed data.

### Implementation

- Adam7 pass reconstruction: `formats/png/src/png_decode.c`
- Synthetic pass fixtures: `formats/png/tests/test_png_decode.c`
- Real sample acquisition and comparison: `.github/workflows/png-research.yml`
- Independent verifier: `experiments/formats/png/tools/verify_decoder_with_pillow.py`
- Provenance: `experiments/formats/png/corpus/README.md`

The C tests include Adam7 fixtures for 8×8 RGB8, 9×9 packed 1-bit grayscale,
5×7 16-bit grayscale, and 13×11 packed 4-bit palette indices. The workflow
also fetches four pinned PNG Suite samples (`basi6a08`, `basi0g04`,
`basi0g16`, and `basi3p04`), verifies each Git blob identifier, inspects
each structure, decodes with TORS, and compares every decoded byte with
Pillow.

### Observed result — 2026-12-21

Four PNG Suite samples were pinned at `gagern/pngjs2` commit
`7f456bacda07112e5047965cb4a0dfe1325c2190`. Each source Git blob and
SHA-256 is recorded in the
[Adam7 reference decode report](formats/png/decoder/adam7-pngsuite-001.md).

| Sample | Profile | Source bytes | Decoded bytes | Pillow comparison |
|---|---|---:|---:|---|
| `basi6a08.png` | 32×32, 8-bit RGBA | 361 | 4,096 | **PASS** |
| `basi0g04.png` | 32×32, 4-bit grayscale | 247 | 512 | **PASS** |
| `basi0g16.png` | 32×32, 16-bit grayscale | 299 | 2,048 | **PASS** |
| `basi3p04.png` | 32×32, 4-bit indexed palette | 327 | 512 | **PASS** |

Every decoded byte matched Pillow's independently decoded representation
for all four samples.
The dedicated PNG workflow
[50807573530](https://github.com/maslaim5467-afk/TORS/actions/runs/50807573530)
and the C17 build/test workflow
[50807573284](https://github.com/maslaim5467-afk/TORS/actions/runs/50807573284)
both completed successfully.

### Limits

This is exact reconstruction evidence for four real Adam7 profiles plus four
synthetic fixtures. It does not establish every Adam7 bit depth, color type,
or PNG ancillary-chunk behavior. Palette expansion, tRNS
application, color management, and TORS-PNG compression remain outside the
current decoder scope. No file-size or network-saving claim is made.


## Experiment 18 — TORS-PNG RGBA8 conversion and transparency handling

### Purpose

Add a display-oriented pixel conversion layer without changing the existing
packed scanline decoder. The new API expands PNG source samples into a tightly
packed RGBA8 raster and applies the PNG transparency mechanisms supported by
the format's core color types.

### Implementation

- API: `tors_png_decode_rgba8()` in
  `formats/png/include/tors/formats/png/png_decode.h`
- Implementation: `formats/png/src/png_decode.c`
- Structural validation: `formats/png/src/png_inspect.c`
- Synthetic decoder tests: `formats/png/tests/test_png_decode.c`
- Inspector tests: `formats/png/tests/test_png_inspect.c`

### Implemented behavior

- Grayscale samples at legal bit depths are expanded to 8-bit RGB channels.
- Truecolor RGB samples are copied/scaled to RGBA8.
- Indexed samples are expanded through PLTE.
- Palette alpha values are applied from tRNS; entries beyond the tRNS
  payload default to fully opaque.
- Grayscale and truecolor tRNS keys set matching pixels fully transparent.
- Gray-alpha and RGBA inputs preserve their alpha channels.
- 16-bit samples are rounded to 8-bit using
  `(sample × 255 + 32767) / 65535`.
- Invalid palette indices are rejected instead of reading outside PLTE.

The inspector additionally validates tRNS uniqueness, placement, legal
color-type usage, transparency-key lengths, grayscale/RGB key ranges, and
indexed transparency length relative to PLTE.

### Synthetic validation

The C tests include:
- 2-bit grayscale expansion with a matching transparent sample;
- RGB8 tRNS key matching;
- indexed palette expansion with opaque, partial, and fully transparent
  entries, plus default opacity for entries omitted from tRNS;
- gray-alpha conversion;
- invalid palette-index rejection;
- inspector rejection of malformed, duplicate, or forbidden tRNS chunks.

### Scope

This increment adds RGBA8 conversion but does not add ICC/color-profile
management, gamma correction, chromaticity handling, or a PNG encoder.
Sixteen-bit input is intentionally reduced to 8-bit by the documented
rounding formula. The packed scanline API remains the exact representation
path when callers need source sample depth and byte order preserved.

The synthetic conversion tests are not yet an independent real-image
comparison. A real PNG corpus with palette transparency and alpha-bearing
profiles must be compared against Pillow before broad RGBA8 compatibility is
claimed. No compression ratio or network saving is claimed.


## Experiment 18 — TORS-PNG RGBA8 conversion and transparency handling

### Purpose

Add a display-oriented pixel conversion layer without changing the existing
packed scanline decoder. The new API expands PNG source samples into a tightly
packed RGBA8 raster and applies the PNG transparency mechanisms supported by
the core PNG color types.

### Implementation

- API: `tors_png_decode_rgba8()` in
  `formats/png/include/tors/formats/png/png_decode.h`
- Implementation: `formats/png/src/png_decode.c`
- Structural validation: `formats/png/src/png_inspect.c`
- Synthetic C tests: `formats/png/tests/test_png_decode.c`
- Inspector tests: `formats/png/tests/test_png_inspect.c`
- RGBA8 command-line tool: `formats/png/tools/png_decode_rgba8_file.c`
- Independent verifier: `experiments/formats/png/tools/verify_rgba8_with_pillow.py`

### Implemented behavior

- Grayscale samples at legal bit depths are expanded to 8-bit RGB channels.
- Truecolor RGB samples are copied/scaled to RGBA8.
- Indexed samples are expanded through PLTE.
- Palette alpha values are applied from tRNS; entries beyond the tRNS
  payload default to fully opaque.
- Grayscale and truecolor tRNS keys set matching pixels fully transparent.
- Gray-alpha and RGBA inputs preserve their alpha channels.
- 16-bit samples are rounded to 8-bit using
  `(sample × 255 + 32767) / 65535`.
- Invalid palette indices are rejected instead of reading outside PLTE.
- Inspector checks tRNS uniqueness, placement, legal color-type usage,
  transparency-key lengths, grayscale/RGB key ranges, indexed transparency
  length relative to PLTE, and PLTE-before-tRNS order when PLTE is present.

### Synthetic validation

The C tests include:
- 2-bit grayscale expansion with a matching transparent sample;
- RGB8 tRNS key matching;
- indexed palette expansion with opaque, partial, and fully transparent
  entries, plus default opacity for entries omitted from tRNS;
- gray-alpha conversion;
- 16-bit grayscale conversion and transparent-key matching;
- RGBA8 output-size query and insufficient-capacity behavior;
- invalid palette-index rejection;
- inspector rejection of malformed, duplicate, forbidden, and misordered
  tRNS chunks.

### Real-image validation

The PNG workflow compares TORS RGBA8 output against Pillow's
`convert("RGBA")` output for six pinned PNG Suite samples. Every one of the
24,576 output bytes matched exactly across the six files.

| Sample | Profile | RGBA8 bytes | Result |
|---|---|---:|---|
| `tp0n0g08.png` | 8-bit grayscale + tRNS | 4,096 | **PASS** |
| `tp0n2c08.png` | 8-bit RGB + tRNS | 4,096 | **PASS** |
| `tp0n3p08.png` | 8-bit indexed palette + tRNS | 4,096 | **PASS** |
| `tp1n3p08.png` | 8-bit indexed palette + tRNS variant | 4,096 | **PASS** |
| `basi4a08.png` | 8-bit grayscale-alpha, Adam7 | 4,096 | **PASS** |
| `basi6a08.png` | 8-bit RGBA, Adam7 | 4,096 | **PASS** |

Input provenance, source hashes, output hashes, and exact comparison details
are recorded in
[RGBA8 PNG Suite report](formats/png/decoder/rgba8-pngsuite-001.md).

The dedicated PNG workflow
[50812615956](https://github.com/maslaim5467-afk/TORS/actions/runs/50812615956)
and C17 workflow
[50812616029](https://github.com/maslaim5467-afk/TORS/actions/runs/50812616029)
both completed successfully for commit
`af9ccdf63155bbf2b5ec6eacc202fba336a39ae0`.

### Scope

This increment adds RGBA8 conversion but does not add ICC/color-profile
management, gamma correction, chromaticity handling, or a PNG encoder.
Sixteen-bit input is intentionally reduced to 8-bit by the documented
rounding formula. The packed scanline API remains the exact representation
path when callers need source sample depth and byte order preserved.

The real comparison covers the six listed 32×32 PNG Suite samples only.
It does not establish all valid PNG combinations, every tRNS/alpha case,
or all ancillary-chunk behavior. No compression ratio or network saving is
claimed.


## Experiment 19 — PNG decoder AddressSanitizer and UndefinedBehaviorSanitizer

### Purpose

Run the PNG inspector and both decoder paths under memory and undefined
behavior instrumentation, first with synthetic tests and then with a broader
set of real PNG samples. This is a hardening step before compression work.

### Method

- Separate Debug build with `-fsanitize=address,undefined`.
- `-fno-omit-frame-pointer` enabled.
- AddressSanitizer leak detection enabled.
- ASan and UBSan halt on first report.
- Both PNG unit-test executables run under instrumentation.
- Sanitizer-built inspector, packed scanline CLI, and RGBA8 CLI run against
  ten real PNG inputs, including the 21.9 MB RGB reference, Adam7 profiles,
  palette samples, and tRNS transparency samples.

### Observed result — 2026-12-21

- Sanitizer build: **PASS**.
- PNG inspector/decoder unit tests: **PASS**.
- Real reference-image comparison: **PASS**.
- PNG Suite packed scanline comparisons: **PASS**.
- Six RGBA8 Pillow comparisons: **PASS**.
- Ten real files executed through the sanitizer-built tools: **PASS**.
- ASan findings: none.
- UBSan findings: none.
- LeakSanitizer findings: none.

The full method and reproducible run links are in
[PNG sanitizer validation report](formats/png/decoder/sanitizer-validation-001.md).

Dedicated PNG workflow
[50813339602](https://github.com/maslaim5467-afk/TORS/actions/runs/50813339602)
and repository-wide C17 workflow
[50813339618](https://github.com/maslaim5467-afk/TORS/actions/runs/50813339618)
both completed successfully for commit
`d2f6739fd3b66f2b68d178d12efd6567da3d8fd7`.

### Limits

This is dynamic-analysis evidence for the tested cases on one hosted Linux
environment. It is not a formal proof of memory safety and does not replace
fuzzing, malformed-input corpus expansion, or testing on other compilers and
architectures. No compression ratio or network saving is claimed.


## Experiment 20 — Bounded PNG parser and decoder fuzzing

### Purpose

Exercise the structural inspector, packed scanline decoder, and RGBA8 decoder
with mutated valid and invalid PNG inputs. The harness is bounded to prevent
arbitrary dimensions or compressed streams from causing unbounded allocations.

### Method

- Harness: `formats/png/tests/fuzz_png.c`
- Engine: Clang/LLVM libFuzzer.
- Instrumentation: AddressSanitizer + UndefinedBehaviorSanitizer.
- Seeds: 15 pinned PNG Suite files from the CI corpus.
- Input cap: 1 MiB.
- Pixel cap: 262,144 pixels.
- Packed output cap: 8 MiB.
- RGBA8 output cap: 1 MiB.
- Per-input timeout: 2 seconds.
- Total fuzz budget: 30 seconds.

### Observed result — 2026-12-21

- Executions: **7,622,725** in approximately 31 seconds.
- Coverage counters: **273**.
- Feature count: **585**.
- Retained corpus: 75 files / 15,400 bytes.
- Peak reported RSS: **452 MiB**.
- Crashes: none.
- ASan/UBSan findings: none.
- Timeouts: none.

The exact scope and limitations are recorded in
[PNG fuzz validation report](formats/png/decoder/fuzz-validation-001.md).

Dedicated PNG workflow
[50813658394](https://github.com/maslaim5467-afk/TORS/actions/runs/50813658394)
and repository-wide C17 workflow
[50813658402](https://github.com/maslaim5467-afk/TORS/actions/runs/50813658402)
both completed successfully for commit
`8e7d23d6d045db484da70ea973cf22f96daa4528`.

### Limits

This is an initial 30-second bounded run. Inputs above 1 MiB and images above
262,144 pixels are skipped by the harness. It is not a formal safety proof;
longer fuzz sessions, more malformed-chunk seeds, and other compiler targets
remain future work.


## PNG RGBA16 decoder increment

The PNG research module adds `tors_png_decode_rgba16()` with a fixed serialized
format: R, G, B, A channels, each 16-bit big-endian. Source 16-bit values are
preserved; lower-depth source samples and palette entries are expanded to the
16-bit range. Transparency keys are applied against the original source
samples. Adam7 input uses the existing scanline reconstruction.

The unit suite adds synthetic tests for grayscale, RGB, palette, gray-alpha,
RGBA, tRNS, and Adam7 behavior. CI also compares the decoded output from the
pinned 16-bit grayscale PNG Suite sample against Pillow's original integer
samples, and runs RGBA16 on the sanitizer corpus. The fuzz harness calls the
RGBA16 entry point with a 2 MiB output bound.

This remains a pixel-conversion API, not a byte-exact PNG round-trip or a PNG
compression codec. Real-file independent comparison is currently scoped to
one 16-bit grayscale sample; no compression ratio or network saving is
claimed.


### RGBA16 experiment record

The sample-scoped independent comparison and CI evidence for the 16-bit
precision-preserving pixel conversion are documented in
[RGBA16 PNG Suite experiment 001](formats/png/decoder/rgba16-pngsuite-001.md).


## Experiment 21 — TORS-PNG v1.0 byte-preserving container

### Purpose

Create the first versioned TORS-PNG binary envelope and test its complete
encoded size against the pinned 5472 × 3080 CC0 RGB8 PNG reference. The initial
milestone is exact-byte transport, checksummed framing, and automatic
compressed-versus-raw fallback; it is not yet a PNG-specific pixel codec.

### Protocol and implementation

- Specification: \`docs/formats/TORS_PNG_CONTAINER_V1.md\`
- C17 API: \`formats/png/include/tors/formats/png/png_container.h\`
- Implementation: \`formats/png/src/png_container.c\`
- File tool: \`formats/png/tools/png_container_file.c\`
- Tests: \`formats/png/tests/test_png_container.c\`
- Workflow: \`.github/workflows/png-container-v01.yml\`

The v1.0 envelope has a fixed 36-byte big-endian header with TPNG magic,
version, codec ID, flags, original and payload lengths, original PNG CRC-32,
and header CRC-32. Payload codec 0 stores the exact original PNG bytes; codec
1 stores one GZIP member. The encoder selects GZIP only if the entire container
including its header is strictly smaller than the input. Otherwise RAW fallback
preserves the source bytes with a 36-byte container overhead.

The implementation uses zlib GZIP with DEFLATE level 3 and maximum memory
level for this trial. The compression setting is an encoder implementation
choice, not a wire-format requirement.

### Observed result — 2026-12-21

Reference: \`archive-cc0.png\`, 5472 × 3080, RGB8, source size 21,897,288 bytes.

| Measurement | Result |
|---|---:|
| Selected payload codec | GZIP |
| GZIP payload | 21,882,077 bytes |
| Complete TORS-PNG header | 36 bytes |
| Complete TORS-PNG container | **21,882,113 bytes** |
| Net bytes saved vs original | **15,175 bytes** |
| Reduction vs original | **0.069301%** |
| Original SHA-256 | \`d23c44971761955f1db8c17cbb0f633e30779db48954faec8abc902552ba8d24\` |
| Restored SHA-256 | Identical |
| Byte-exact reconstruction | **PASS** |

For context, previous generic wrappers on this same PNG measured 21,885,581
bytes for gzip-9 (11,707 bytes saved; 0.0535%) and 21,891,854 bytes for
Zstandard-19 (5,434 bytes saved; 0.0248%). The complete v1.0 container was
3,468 bytes smaller than the earlier gzip-9 wrapper on this sample.

The full report and machine-readable data are committed at
\`experiments/formats/png/container-v01/report.md\` and
\`experiments/formats/png/container-v01/results.json\`. The large candidate
container and byte-exact restored PNG are retained in the Actions artifact.
The protocol run
[50823061755](https://github.com/maslaim5467-afk/TORS/actions/runs/50823061755)
and its build/test/reference trial completed successfully. The repository-wide
C17 workflow
[50823061748](https://github.com/maslaim5467-afk/TORS/actions/runs/50823061748)
also completed successfully.

### Interpretation and limits

This is a small positive result for one PNG, not evidence that the container
will reduce every PNG. The payload is still the original compressed PNG byte
stream wrapped in GZIP; no pixel predictor, residual coder, or PNG-specific
entropy codec is implemented. No color/ancillary metadata was stripped or
rewritten. The experiment is offline and does not measure network savings.
The next research increment should compare reversible PNG row filters and
predictors with suitable entropy coders, while retaining full-container size
accounting and exact fallback behavior.
