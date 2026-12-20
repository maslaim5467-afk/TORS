# TORS Research Goals & Methodology

## 1. Mission

TORS (Transfer Optimization & Reduction System) studies methods for reducing the number of bytes transferred to a user's device during real application workflows, with particular attention to metered mobile networks.

The research target is **network transfer volume**. Smaller files on disk, lower memory use, or post-download compression do not by themselves demonstrate reduced mobile data consumption.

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

### Out of scope for the initial research

- Claiming universal optimization of arbitrary applications or network traffic.
- Circumventing TLS, end-to-end encryption, authentication, or access controls.
- Modifying third-party services without authorization or protocol support.
- Treating bytes compressed after receipt as saved network traffic.
- Optimizing only for compression ratio while ignoring correctness and user experience.

## 5. Foundational constraints

### 5.1 Optimization placement

Optimization must happen before the bytes being avoided cross the user's metered connection. Resizing an image on the phone after downloading the original does not reduce download usage. Requesting a suitably sized image from a supporting server or CDN can.

### 5.2 Cooperation and protocol support

Many useful strategies require cooperation from the application, origin service, backend, or CDN. A client-side engine can request supported representations and manage local reuse, but it cannot force a remote server to provide deltas, smaller images, or a custom encoding.

### 5.3 Security and privacy

TORS must respect transport encryption, application authentication, authorization boundaries, and end-to-end encryption. Any intermediary that processes plaintext must be explicitly authorized and designed with clear trust, privacy, and key-management assumptions.

### 5.4 Correctness

Lossless transformations must preserve the exact logical payload. Lossy transformations, especially image optimization, must declare their quality trade-offs and be evaluated against a defined acceptance threshold.

## 6. Research workstreams

### A. Image delivery optimization

Investigate:
- choosing dimensions based on rendered size and device needs;
- suitable image formats and encoder settings;
- thumbnail-first or progressive delivery;
- avoiding repeated retrieval of unchanged image variants.

Measure transferred bytes, visual quality, decode cost, and time to useful display.

### B. Text and structured data

Investigate:
- standard transport compression where supported;
- compact serialization where both endpoints agree;
- eliminating redundant fields only when the application contract permits it;
- efficient handling of repeated structures.

Measure wire bytes, decompression cost, compatibility, and semantic equivalence.

### C. Cache and resource reuse

Investigate cache keys, freshness, validators, conditional retrieval, invalidation, and storage limits. A cache entry is not reusable merely because its URL matches.

A cache hit counts as saved transfer only when it actually avoids a response body that would otherwise have crossed the metered link. Validation requests and response headers must still be counted.

### D. Selective and deferred retrieval

Investigate pagination, lazy loading, range requests, and fetching only fields or resources needed for the current view. The remote service must support the relevant behavior; arbitrary responses cannot safely be truncated.

### E. Delta transfer

Investigate transmitting changes relative to a known base representation. This requires reliable version identity, a compatible server-side mechanism, integrity validation, and a fallback to full retrieval when the base is unavailable or unsuitable.

## 7. Experimental method

Each experiment should define:

1. **Scenario:** the exact user workflow and content being retrieved.
2. **Baseline:** the same workflow without the proposed TORS optimization.
3. **Optimization:** the mechanism and where it executes.
4. **Environment:** device, network type, application/service version, and relevant cache state.
5. **Correctness check:** whether the resulting content is equivalent or meets the declared quality threshold.
6. **Measurement:** bytes transferred at the device's network boundary, separated by direction and, where possible, by protocol or request.
7. **Trade-offs:** latency, CPU, memory, battery, and failure behavior.
8. **Reproducibility:** scripts, configuration, raw measurements, and repeated trials.

Baseline and optimized trials must use equivalent inputs and conditions. Cold-cache and warm-cache results should be reported separately. Background traffic should be isolated or accounted for.

## 8. Metrics

The primary metric is inbound bytes transferred over the measured network interface during the defined workflow.

Let B be baseline inbound bytes and T be TORS inbound bytes under the optimized workflow.

**Reduction (%) = ((B - T) / B) × 100**

A negative result means the optimized workflow transferred more data.

Also report:
- outbound bytes;
- total bytes (inbound + outbound);
- request and response counts;
- time to first useful content and total completion time;
- CPU time and peak memory;
- energy or battery impact when measurable;
- output correctness and, for lossy media, quality;
- failure and fallback rates.

Do not compare a baseline that downloads more content than the optimized trial unless that difference is the explicit behavior being studied and is clearly documented.

## 9. Initial milestones

### Milestone 1 — Baseline and instrumentation
Choose a controlled workflow, record unoptimized traffic, and create a repeatable measurement procedure.

### Milestone 2 — First validated optimization
Select one feasible path—such as server-supported image variants, standard response compression, or conditional cache validation—and demonstrate a measured reduction.

### Milestone 3 — Strategy interface
Define common interfaces for resource description, strategy selection, transformation or request planning, integrity checks, and metrics.

### Milestone 4 — Comparative evaluation
Compare multiple strategies on identical workloads and document their trade-offs.

### Milestone 5 — Generalization
Evaluate additional data types and integration models. Generalize claims only to scenarios supported by evidence.

## 10. Evidence standard

A feature is not successful merely because it compiles or produces a smaller local file. A research claim requires a defined baseline, measurements of actual transferred bytes, correctness or quality validation, documented test conditions, and repeatable results.

## 11. Expected outcome

The intended outcome is a modular, measurable transfer-optimization engine and a body of experiments showing where meaningful reductions are possible, what cooperation is required, and what trade-offs result.

TORS should prefer a modest, reproducible saving over an impressive but unverified percentage.
