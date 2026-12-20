# TORS
## Transfer Optimization & Reduction System

**A research project for reducing the amount of data users need to transfer.**

TORS investigates how software can deliver the information a user needs while transferring fewer bytes over the network. Its primary motivation is lowering mobile data consumption without sacrificing correctness, useful content, or an acceptable user experience.

> **Core principle:** A reduction in local file size is not a reduction in network usage unless fewer bytes cross the user's metered network connection.

## The problem

Applications transfer images, text, structured responses, repeated resources, and content that may not be needed immediately. Some of this traffic may be reduced through better representation, compression, caching, selective retrieval, or incremental updates.

The challenge is not simply to compress data. It is to determine where an optimization can technically and legally happen, which bytes can be avoided, and how to verify the result at the network boundary.

## Research objectives

- Reduce actual inbound network bytes in representative application workflows.
- Investigate image and text optimization while preserving acceptable quality and data semantics.
- Avoid retransferring resources that are already validly available.
- Retrieve only the content needed for the current interaction, where the application and service support it.
- Explore delta-based updates for resources that change incrementally.
- Build a modular engine that can select and coordinate suitable optimization strategies.
- Measure savings alongside latency, CPU, memory, quality, and correctness.

## A necessary technical constraint

A client cannot retroactively reduce bytes already received. If an origin server sends a full-size image through the mobile network, compressing it after receipt does not save the user's data allowance.

To reduce metered transfer, optimization must happen before the relevant bytes cross that connection. Depending on the use case, this may require origin, backend, or CDN support; application-level integration; an authorized intermediary; or a protocol that supports compression, caching, or incremental transfer.

TORS will not assume it can inspect or modify arbitrary HTTPS or end-to-end encrypted traffic. Security, authorization, and protocol compatibility are design requirements.

## Initial research areas

1. **Image delivery:** appropriate dimensions, modern encodings, quality selection, thumbnails, and progressive retrieval.
2. **Text and structured payloads:** transport compression, compact serialization, and removal of genuinely redundant representation overhead.
3. **Caching and reuse:** validators, freshness, cache keys, and avoiding unnecessary downloads.
4. **Selective retrieval:** pagination, range requests, lazy loading, and request shaping where supported.
5. **Delta transfer:** transmitting changes instead of complete resources when a reliable base version and compatible protocol exist.
6. **Measurement:** reproducible comparison of baseline and optimized traffic at the network interface.

## Project status

TORS is currently a research and engineering effort. The topics above are research directions, not claims that these capabilities have already been implemented.

The first milestone is to establish a reproducible baseline and validate one optimization path end to end. Implementation choices should follow measured results rather than assumptions.

## Documentation

- [Research goals and methodology](docs/RESEARCH.md)
- [Conceptual architecture](docs/ARCHITECTURE.md)

## Guiding question

**How can we transfer less data while still delivering the information the user actually needs?**

That question—not compression ratio in isolation—is the standard by which TORS should be designed and evaluated.
