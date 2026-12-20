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

## Experiment 02 — localhost transfer baseline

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

## Evidence policy

A smaller encoded payload is not sufficient evidence by itself. An experiment
must also prove that the receiver obtained the intended content (or met a
predeclared lossy-quality threshold), and it must report transformation costs
and failures. Negative results are valid research outcomes and must be retained.
