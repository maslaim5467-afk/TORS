# TORS Experiments

This directory contains reproducible experiments. Every experiment must state its
measurement boundary and must validate the received content before reporting a
saving.

## Experiment 01 — localhost transfer baseline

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
