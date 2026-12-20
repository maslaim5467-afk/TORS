# TORS Research Goals & Methodology

## 1. Mission

TORS (Transfer Optimization & Reduction System) studies methods for reducing the number of bytes transferred to a user's device during real application workflows, with particular attention to metered mobile networks.

The research target is **network transfer volume**. Smaller files on disk, lower memory use, or post-download compression do not by themselves demonstrate reduced mobile data consumption.

Initial platforms are Android and Linux, sharing a portable C17 core with platform-specific adapters.

## 2. Problem statement

A user often needs only a subset or a lower-cost representation of the data an application could retrieve. Examples include an image at a display-appropriate resolution, a page of results rather than an entire collection, or a small update rather than a complete resource.

TORS investigates how to identify these opportunities and coordinate optimizations without corrupting data, violating service rules, weakening security, or creating an unacceptable user experience.

## 3. Primary research question

How much can actual network traffic be reduced in a defined application workflow while preserving required content, correctness, security, and usability?

Supporting questions:
- Which resource types account for the largest avoidable transfer volume?
- Which optimizations must execute at the origin, backend, CDN, gateway, or client?
- When can a resource be reused safely, and how should freshness be validated?
- When is selective or incremental retrieval supported by the remote service?
- What can packet-level observation reveal about traffic volume and flow behavior without inspecting encrypted payloads?
- What trade-offs appear in latency, CPU, memory, battery use, and visual quality?
- Can optimization strategies be selected from resource metadata and application requirements?

## 4. Scope

### In scope

- Image representation and delivery optimization.
- Compression of supported text and structured payloads.
- Cache reuse and conditional requests.
- Selective, deferred, and incremental retrieval.
- Transfer accounting and reproducible benchmarking.
- Modular APIs for integrating optimization strategies into applications or compatible network paths.
- Android and Linux platform adapters.
- Packet-level traffic accounting, flow observation, and routing experiments using supported OS interfaces.
- Evaluation of the differences between application-level byte counts and network-interface measurements.

### Out of scope for the initial research

- Claiming universal optimization of arbitrary applications or network traffic.
- Circumventing TLS, end-to-end encryption, authentication, or access controls.
- Modifying third-party services without authorization or protocol support.
- Treating bytes compressed after receipt as saved network traffic.
- Treating packet visibility as plaintext or application-content access.
- Optimizing only for compression ratio while ignoring correctness and user experience.

## 5. Foundational constraints

### 5.1 Optimization placement

Optimization must happen before the bytes being avoided cross the user's metered connection. Resizing an image on the phone after downloading the original does not reduce download usage. Requesting a suitably sized image from a supporting server or CDN can.

### 5.2 Cooperation and protocol support

Many useful strategies require cooperation from the application, origin service, backend, or CDN. A client-side engine can request supported representations and manage local reuse, but it cannot force a remote server to provide deltas, smaller images, or a custom encoding.

### 5.3 Platform network interfaces

Android VPNService and Linux TUN interfaces can support packet routing and measurement. They do not automatically expose decrypted HTTPS or end-to-end encrypted content. Network Research Mode is therefore a distinct research track from content-aware Application Integration Mode.

### 5.4 Security and privacy

TORS must respect transport encryption, application authentication, authorization boundaries, and end-to-end encryption. Any intermediary that processes plaintext must be explicitly authorized and designed with clear trust, privacy, and key-management assumptions. VPN routing must be user-consented and reversible.

### 5.5 Correctness

Lossless transformations must preserve the exact logical payload. Lossy transformations, especially image optimization, must declare their quality trade-offs and be evaluated against a defined acceptance threshold.

## 6. Research workstreams

### A. Image delivery optimization

Investigate suitable dimensions, image formats, encoder settings, thumbnail-first or progressive delivery, and reuse of unchanged variants. Measure transferred bytes, visual quality, decode cost, and time to useful display.

### B. Text and structured data

Investigate standard transport compression, compact serialization where both endpoints agree, removal of redundant fields only where the application contract permits it, and efficient handling of repeated structures. Measure wire bytes, decompression cost, compatibility, and semantic equivalence.

### C. Cache and resource reuse

Investigate cache keys, freshness, validators, conditional retrieval, invalidation, and storage limits. A cache entry is not reusable merely because its URL matches.

A cache hit counts as saved transfer only when it actually avoids a response body that would otherwise have crossed the metered link. Validation requests and response headers must still be counted.

### D. Selective and deferred retrieval

Investigate pagination, lazy loading, range requests, and fetching only fields or resources needed for the current view. The remote service must support the relevant behavior; arbitrary responses cannot safely be truncated.

### E. Delta transfer

Investigate transmitting changes relative to a known base representation. This requires reliable version identity, a compatible server-side mechanism, integrity validation, and a fallback to full retrieval when the base is unavailable or unsuitable.

### F. Network behavior and measurement

On Android and Linux, investigate packet and flow accounting through supported OS interfaces. Characterize traffic volume, direction, timing, flow counts, routing overhead, and measurement uncertainty.

Do not infer application payload semantics from encrypted packet data. Compare interface-level counters with application-level counters where both are available. Account for VPN encapsulation, retransmissions, protocol overhead, and unrelated background traffic.

## 7. Experimental method

Each experiment should define:
1. **Scenario:** the exact user workflow and content being retrieved.
2. **Baseline:** the same workflow without the proposed TORS optimization.
3. **Optimization:** the mechanism and where it executes.
4. **Environment:** device, OS/API or kernel version, network type, application/service version, and cache state.
5. **Correctness check:** whether the resulting content is equivalent or meets the declared quality threshold.
6. **Measurement point:** application, transport, virtual interface, or physical network interface.
7. **Trade-offs:** latency, CPU, memory, battery, and failure behavior.
8. **Reproducibility:** scripts, configuration, raw measurements, and repeated trials.

Baseline and optimized trials must use equivalent inputs and conditions. Cold-cache and warm-cache results should be reported separately. Background traffic should be isolated or accounted for.

## 8. Metrics

The primary metric is inbound bytes transferred over the explicitly named measurement boundary during the defined workflow.

Let B be baseline inbound bytes and T be TORS inbound bytes under the optimized workflow.

**Reduction (%) = ((B - T) / B) × 100**

A negative result means the optimized workflow transferred more data.

Also report outbound bytes, total bytes, request/flow counts, time to first useful content, completion time, CPU time, peak memory, energy impact where measurable, correctness, media quality, and fallback rates.

Application payload bytes, transport bytes, and interface bytes are different quantities. Reports must state which layer is measured. VPN encapsulation, retransmissions, and background traffic may make interface totals differ from application totals.

## 9. Initial milestones

1. **Portable core and baseline:** build the C17 core on Linux and establish repeatable application-level and interface-level measurements.
2. **First application optimization:** validate one server-supported mechanism, such as image representation selection or conditional cache reuse.
3. **Linux network research:** add TUN-based packet accounting and flow experiments.
4. **Android native integration:** compile the shared core for Android and expose a narrow JNI/Kotlin API.
5. **Android application validation:** repeat the application-integrated experiment on a physical device.
6. **Android VPN research:** add opt-in VPNService routing and packet-level accounting.
7. **Cross-platform evaluation:** compare savings, overhead, correctness, and platform limitations.

## 10. Evidence standard

A feature is not successful merely because it compiles or produces a smaller local file. A research claim requires a defined baseline, measurements at a stated network boundary, correctness or quality validation, documented test conditions, and repeatable results.

## 11. Expected outcome

The intended outcome is a modular, measurable transfer-optimization engine with a shared C core, Android and Linux adapters, and a body of experiments showing where meaningful reductions are possible, what cooperation is required, and what trade-offs result.

TORS should prefer a modest, reproducible saving over an impressive but unverified percentage.
