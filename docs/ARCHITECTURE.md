# TORS System Architecture

**Status:** Architecture baseline — proposed design, not a claim of implemented functionality.  
**Primary language:** C17 for the shared core.  
**Initial platforms:** Android and Linux.

## 1. Architectural decision

TORS will use one platform-independent C core with separate platform adapters for Android and Linux. Platform-specific permissions, lifecycle, network APIs, and integration mechanisms belong in those adapters, not in the shared core.

The project has two complementary operating modes:

1. **Application Integration Mode:** an application explicitly integrates the TORS API. This is the primary path for content-aware optimization because the application can provide resource semantics and, where necessary, cooperate with its backend.
2. **Network Research Mode:** TORS uses supported operating-system networking interfaces to observe, account for, route, and study traffic. This mode enables broader network research, but does not imply that encrypted application payloads can be transparently inspected or compressed.

The same core policy, cache, strategy, integrity, and measurement concepts should be reusable across both modes.

## 2. High-level architecture

    Applications
         |
    +----+----------------+
    |                     |
    Application API   Network Research
    |                     |
    +----------+----------+
               |
       +-----------------------+
       |    TORS Shared Core   |
       |          C17          |
       | Request Planner       |
       | Strategy Registry     |
       | Resource Metadata     |
       | Cache Coordinator     |
       | Transfer Scheduler    |
       | Integrity / Validation|
       | Metrics / Diagnostics |
       +-----------------------+
               |
       Platform Adapter API
          /            \
         /              \
    Android Adapter   Linux Adapter
    Kotlin + JNI      C + Linux APIs
         |                 |
    Android APIs       Linux APIs
    VPNService         TUN / sockets
    App lifecycle      routing / netlink
         \                 /
          +-------+-------+
                  |
           Network Interfaces
                  |
       Authorized Remote Services

This is a logical architecture. It does not require every deployment to enable both operating modes.

## 3. Shared Core — C17

The shared core owns portable policy and data-processing logic. It should not directly depend on Android framework classes, Linux-only headers, or a particular UI/runtime.

### 3.1 Core modules

- **Public C API:** stable entry points for initialization, configuration, resource requests, transfer events, and shutdown.
- **Request Planner:** turns application requirements and known endpoint capabilities into a transfer plan.
- **Strategy Registry:** registers available optimization strategies and their preconditions.
- **Resource Metadata:** tracks resource identity, representation, version, validators, integrity data, and freshness.
- **Cache Coordinator:** manages reusable resources while respecting authorization and representation boundaries.
- **Transfer Scheduler:** coordinates priorities, cancellation, retries, and bounded concurrency.
- **Integrity and Validation:** verifies complete results and safely handles invalid or incomplete data.
- **Metrics:** records byte counts, timings, selected strategies, and fallback outcomes.
- **Configuration and Policy:** defines limits, permitted modes, and strategy selection without embedding platform policy in algorithms.

### 3.2 Core portability rules

- Use C17 as the initial language baseline.
- Keep operating-system calls behind platform interfaces.
- Avoid mandatory heavyweight runtime dependencies.
- Define explicit ownership and lifetime rules for buffers and resources.
- Use bounded allocations and make failure paths explicit.
- Keep the public ABI small and versioned.
- Make modules independently testable with deterministic inputs.
- Do not expose sensitive payloads or credentials through diagnostic interfaces.

## 4. Platform adapters

### 4.1 Android

**Platform layer:** Kotlin for Android lifecycle and framework integration; C17 core compiled as a native library and accessed through JNI.

Responsibilities:
- Load, initialize, configure, and shut down the native core.
- Expose application integration APIs to Android applications.
- Manage Android lifecycle, permissions, foreground-service requirements, and user consent.
- Provide network accounting and platform-specific diagnostics.
- Implement an optional network research adapter using Android VPNService.
- Apply per-application routing rules where supported by the Android API and user-approved VPN configuration.

Important boundaries:
- VPNService provides a user-consented VPN interface; it does not grant arbitrary access to plaintext inside other applications.
- VPN mode can route IP packets through a TUN file descriptor. TORS can inspect packet-level properties available at that layer, account for bytes, and make permitted routing decisions.
- HTTPS and end-to-end encrypted payloads remain encrypted. TORS must not claim to compress or rewrite their application content without endpoint/application cooperation and an explicitly authorized design.
- VPN routing can affect battery, latency, compatibility, and connectivity. These costs must be measured.
- Android version differences and device/vendor behavior must be tested rather than assumed.

### 4.2 Linux

**Platform layer:** C17 daemon/service and Linux system interfaces.

Responsibilities:
- Provide a native application integration library.
- Run an optional user-configured network research service.
- Use TUN interfaces for packet-level routing experiments where authorized.
- Use sockets and supported Linux networking interfaces for transport and diagnostics.
- Integrate with routing and firewall configuration only through explicit, documented setup.
- Handle service lifecycle, privileges, and cleanup safely.

Important boundaries:
- Creating or configuring TUN devices and changing routes generally requires administrative privileges or capabilities such as CAP_NET_ADMIN.
- TUN provides IP packets, not automatic access to decrypted application data.
- TLS and end-to-end encryption remain intact unless the application or a specifically authorized endpoint participates in processing.
- The service should run with the least privilege practical and separate privileged setup from unprivileged processing where possible.

## 5. Operating modes

### Mode A — Application Integration

This is the primary content-aware optimization mode.

An integrated application supplies resource intent and requirements to TORS. TORS can then coordinate supported mechanisms such as:
- requesting an image variant with suitable dimensions;
- selecting a supported compressed representation;
- validating and reusing a cached resource;
- requesting only a needed page, range, or field;
- retrieving a delta from a compatible endpoint;
- validating the resulting content before returning it to the application.

The origin, backend, CDN, or application protocol must support the relevant behavior. TORS cannot force an unrelated remote service to generate a smaller representation or a delta.

### Mode B — Network Research

This mode studies traffic beyond applications directly integrated with TORS.

Depending on platform permissions and configuration, it can:
- account for traffic by interface, flow, or available application attribution;
- inspect packet headers and flow metadata exposed by the OS networking path;
- measure direction, volume, timing, and connection behavior;
- apply permitted routing, filtering, or traffic-shaping policies;
- identify candidate workflows for later application-level optimization.

It cannot generally inspect, rewrite, or compress arbitrary encrypted payloads. Packet routing is not equivalent to application-content control.

### Mode C — Cooperative Gateway / Backend

An authorized gateway, backend, origin, or CDN may participate in content transformation before data reaches the mobile connection. This mode can support transformations that a client-side observer cannot perform on encrypted traffic.

Any plaintext processing must have explicit authorization, documented trust boundaries, and suitable privacy and security controls.

## 6. Optimization strategy contract

Each strategy should declare:

| Property | Meaning |
|---|---|
| Identifier | Stable strategy name and version |
| Input types | Resource or request types supported |
| Execution location | Client, backend, origin, or CDN |
| Required capabilities | Endpoint and protocol support |
| Transformation | Lossless, lossy, or request-selection only |
| Preconditions | Metadata, cache, or base-version requirements |
| Correctness check | How output is validated |
| Fallback | Safe behavior when unsupported or unsuccessful |
| Cost profile | CPU, memory, latency, and storage expectations |
| Metrics | Measurements needed to evaluate the strategy |

A strategy must never be selected solely because it promises a high compression ratio. Correctness, compatibility, and measured end-to-end savings take priority.

## 7. Data path and trust boundaries

The application integration path and network research path must remain distinct:

- The **application path** can carry semantic information such as image dimensions, resource identity, and acceptable quality.
- The **network path** may only expose packet and flow information, depending on the OS and encryption.
- The **backend path** can transform content only when it is controlled by or authorized for the project.

The core should receive only the information required for its task. It should not assume that packet metadata can be converted into application-level meaning.

## 8. Measurement architecture

All modes should report measurements through a common metrics model where possible:

- inbound and outbound bytes;
- total bytes per defined workflow;
- flow and request counts where available;
- time to first useful content and completion time;
- CPU time, memory, and battery impact where measurable;
- selected optimization and fallback reason;
- integrity and quality outcomes.

Application-level request accounting and interface-level byte accounting are different measurement layers. They must not be presented as identical: link-layer overhead, retransmissions, VPN encapsulation, and background traffic can create differences. Reports must state exactly where bytes were counted.

## 9. Security, privacy, and failure handling

- Preserve TLS and end-to-end encryption boundaries.
- Never bypass authentication or access controls.
- Process plaintext only at explicitly authorized endpoints or within the integrated application.
- Isolate caches by user, authorization context, and representation.
- Avoid logging credentials, tokens, or unnecessary payload content.
- Require explicit user consent for VPN-based routing.
- Apply least privilege and clean up routes/interfaces on shutdown.
- Fall back to ordinary transfer when a strategy is unsupported, invalid, or fails.
- Reject corrupted or incomplete results rather than silently returning them.

## 10. Initial implementation order

1. **Portable C core skeleton:** build system, public API, lifecycle, configuration, logging policy, and unit-test harness.
2. **Linux application-integration prototype:** validate the core with a controlled client and server workflow.
3. **Measurement baseline:** compare ordinary transfer with the integrated TORS workflow at a clearly defined network measurement point.
4. **First optimization:** implement one server-supported optimization, preferably image representation selection or conditional cache reuse.
5. **Linux network research adapter:** add TUN-based packet accounting and flow experiments without content interception assumptions.
6. **Android native integration:** build the C core as an Android native library and expose a narrow JNI/Kotlin interface.
7. **Android application mode:** validate the same optimization workflow on a real Android device.
8. **Android VPN research mode:** add opt-in VPN routing and packet-level accounting after the application-integrated path is stable.
9. **Cross-platform comparison:** compare correctness, byte savings, latency, resource use, and platform-specific overhead.

## 11. Open decisions

The following should be decided using prototype evidence:
- exact public C API and ABI versioning;
- build-system choice and supported compiler versions;
- Android minimum API level;
- Linux distributions and kernel baseline;
- JNI boundary and threading model;
- cache persistence format;
- transport libraries, if any, after evaluating standard platform facilities;
- measurement method and treatment of VPN encapsulation and retransmissions.

## 12. Architecture decision rule

Build the portable core first, integrate it with an application-controlled workflow, and prove a measurable saving. Add broader packet-level research as a separate adapter. Do not confuse visibility into network packets with the ability to optimize encrypted application content.

The governing objective remains: **transfer fewer bytes over the user's metered connection while preserving the required content, correctness, security, and usability.**
