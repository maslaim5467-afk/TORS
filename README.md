# TORS
## Transfer Optimization & Reduction System

**A cross-platform research project for reducing the amount of data users need to transfer.**

TORS investigates how software can deliver the information a user needs while transferring fewer bytes over the network. Its primary motivation is lowering mobile data consumption without sacrificing correctness, useful content, or an acceptable user experience.

> **Core principle:** A reduction in local file size is not a reduction in network usage unless fewer bytes cross the user's metered network connection.

## Platforms and implementation

- **Shared core:** C17, designed to remain platform-independent.
- **Android:** Kotlin platform layer with a native C core accessed through JNI; optional, user-consented VPN research mode using Android VPNService.
- **Linux:** native C integration and service layer; optional packet-level research through Linux TUN and networking interfaces.

Android and Linux are platform adapters around one shared engine, not separate implementations of the optimization logic.

## Two complementary operating modes

1. **Application Integration Mode:** applications explicitly use the TORS API. This is the primary mode for content-aware optimization such as supported image variants, compression, cache reuse, selective retrieval, and delta updates.
2. **Network Research Mode:** platform networking interfaces are used for traffic accounting, packet/flow observation, routing experiments, and measurement. This broadens the research scope but does not make arbitrary encrypted application payloads readable or modifiable.

An authorized backend, origin, or gateway may participate where content transformation must occur before data crosses the user's mobile connection.

## The problem

Applications transfer images, text, structured responses, repeated resources, and content that may not be needed immediately. Some of this traffic may be reduced through better representation, compression, caching, selective retrieval, or incremental updates.

The challenge is not simply to compress data. It is to determine where an optimization can technically and legally happen, which bytes can be avoided, and how to verify the result at the network boundary.

## Research objectives

- Reduce actual inbound network bytes in representative application workflows.
- Investigate image and text optimization while preserving acceptable quality and data semantics.
- Avoid retransferring resources that are already validly available.
- Retrieve only the content needed for the current interaction, where the application and service support it.
- Explore delta-based updates for resources that change incrementally.
- Research broader network behavior through platform-supported packet and flow interfaces.
- Build a modular C engine with Android and Linux adapters.
- Measure savings alongside latency, CPU, memory, quality, and correctness.

## A necessary technical constraint

A client cannot retroactively reduce bytes already received. If an origin server sends a full-size image through the mobile network, compressing it after receipt does not save the user's data allowance.

To reduce metered transfer, optimization must happen before the relevant bytes cross that connection. Depending on the use case, this may require origin, backend, or CDN support; application-level integration; an authorized intermediary; or a protocol that supports compression, caching, or incremental transfer.

VPN and TUN interfaces can provide packet-level routing and measurement capabilities. They do not, by themselves, decrypt HTTPS or end-to-end encrypted traffic. TORS will not claim transparent content optimization for arbitrary encrypted applications.

## Documentation

- [Research goals and methodology](docs/RESEARCH.md)
- [System architecture](docs/ARCHITECTURE.md)
- [Platform integration plan](docs/PLATFORM_INTEGRATION.md)
- [Format support matrix — tested and supported formats](docs/FORMAT_SUPPORT.md)
- [RAW 12-bit R12A format-specific codec](docs/formats/RAW12_R12A.md)
- [PNG research module and current inspection scope](docs/formats/PNG_RESEARCH.md)

## Project status

TORS is a research and engineering effort. Platform support and optimization mechanisms described here are design goals, not claims of completed implementation. The first milestone is a portable C core and a reproducible application-integrated experiment.

## Guiding question

**How can we transfer less data while still delivering the information the user actually needs?**

That question—not compression ratio in isolation—is the standard by which TORS should be designed and evaluated.
