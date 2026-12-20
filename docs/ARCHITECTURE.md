# TORS Conceptual Architecture

**Status:** Initial design hypothesis. This document describes proposed boundaries and responsibilities; it is not a description of completed implementation.

## 1. Design objective

TORS should separate optimization policy from the mechanisms used to communicate with remote services. Each strategy should be independently testable, measurable, and integrated only where the application or remote endpoint supports it.

The architecture must make optimization placement explicit. A client-side component can choose what to request and reuse valid local resources, but transformations of server-produced content generally need to happen at the origin, backend, CDN, or another authorized point before delivery.

## 2. Conceptual data path

    Application / User Workflow
              |
              v
       TORS Integration API
              |
              v
         Request Planner
              |
       +------+------+
       |             |
       v             v
    Resource      Cache
    Metadata   Coordinator
       |             |
       v             |
    Strategy Selector
       |
       v
    Optimization Plan
       |
       v
    Compatible Transport Adapter
       |
       v
    Authorized Origin / Backend / CDN
       |
       v
    Network Transfer
       |
       v
    Integrity & Result Validation
       |
       v
    Application

This is a logical view. Deployments may place components on the client, in an application backend, or at the origin service.

## 3. Proposed components

### 3.1 Integration API

Provides a stable interface for an application to describe a resource request and its requirements, such as resource identity, expected data type, required dimensions or quality constraints, freshness requirements, and whether partial or deferred content is acceptable.

The API must not silently weaken application semantics.

### 3.2 Request Planner

Builds a request plan from application requirements, resource metadata, cache state, and available server capabilities. It may request a specific representation, validate a cached resource, retrieve a bounded subset, request an incremental update, or fall back to an ordinary full request.

### 3.3 Resource Metadata

Tracks information needed for safe decisions:
- stable resource identity;
- representation and content type;
- version or validator;
- dimensions or encoding parameters where relevant;
- integrity information;
- freshness and cache policy.

Metadata must be scoped correctly to avoid mixing users, authorization contexts, or representation variants.

### 3.4 Cache Coordinator

Manages reusable resources and their validity. It must respect freshness directives, authorization boundaries, representation dimensions, and explicit invalidation.

A cache entry is not reusable merely because its URL matches.

### 3.5 Strategy Selector

Chooses among registered strategies based on declared capabilities and constraints. A strategy should declare what data it can optimize, where it must execute, required endpoint support, whether it is lossless or lossy, expected resource costs, and fallback behavior.

### 3.6 Optimization Strategies

Initial strategy families:
- image representation selection;
- text and structured-payload compression;
- cache validation and reuse;
- selective retrieval;
- delta retrieval.

Strategies should be modular and independently testable. The engine must not assume every server supports every mechanism.

### 3.7 Transport Adapter

Connects the planned operation to a supported network stack or application transport. It handles protocol-specific details without bypassing TLS or application security.

The adapter should expose enough instrumentation to count actual transferred bytes while avoiding collection of unnecessary sensitive payload content.

### 3.8 Integrity and Result Validation

Checks that received content is complete and valid. For incremental transfer, it verifies the base version and resulting representation. On mismatch, missing base data, or failed validation, it should use a safe fallback.

### 3.9 Metrics and Diagnostics

Records experiment-relevant measurements: inbound and outbound bytes, request counts, timing, selected strategy and fallback reason, CPU and memory costs, and validation outcome.

Diagnostics should avoid logging credentials, private payloads, or other sensitive data.

## 4. Execution and deployment models

### Model A — Application-integrated client

The application calls TORS directly and requests supported representations from its backend or CDN. This is the preferred initial model because the application can provide resource semantics and the server can explicitly support optimization.

### Model B — Cooperative backend or gateway

A backend or authorized gateway performs transformations before data is sent over the user's mobile connection. This can support services routed through infrastructure controlled by the project owner.

### Model C — Local cache and request coordination

A client component reuses valid local resources and avoids unnecessary requests where application and protocol behavior permit. This saves transfer only when it prevents a response body or resource from being downloaded.

### Explicit limitation — Arbitrary encrypted traffic

TORS must not assume it can inspect or rewrite arbitrary HTTPS or end-to-end encrypted connections. A transparent proxy cannot optimize encrypted payloads without an authorized trust arrangement and endpoint cooperation. Bypassing encryption or access controls is not an architecture strategy.

## 5. Strategy contract

A future strategy interface should conceptually declare:

| Property | Purpose |
|---|---|
| Identifier | Stable strategy name |
| Supported resource types | Inputs it can handle |
| Execution location | Client, backend, origin, or CDN |
| Required capabilities | Endpoint or protocol support |
| Transformation class | Lossless, lossy, or request-only |
| Preconditions | Metadata, base version, or cache requirements |
| Output validation | How correctness is checked |
| Fallback | Safe behavior when optimization is unavailable |
| Metrics | Measurements needed to evaluate the strategy |

No concrete ABI or programming-language interface is fixed yet. It should be designed after the first validated experiment.

## 6. Failure handling

The system should fail safely:
- unsupported capability → ordinary request;
- stale or invalid cache entry → revalidate or fetch;
- unavailable delta base → full resource retrieval;
- integrity failure → reject the result and use a safe retry or fallback;
- strategy error → record the reason and continue without that optimization when possible.

An optimization must never silently return incomplete or corrupted application data.

## 7. Security and privacy requirements

- Preserve TLS and end-to-end encryption boundaries.
- Process plaintext only at explicitly authorized endpoints.
- Respect authentication and per-user authorization.
- Isolate cache entries by identity and representation context.
- Avoid storing credentials or sensitive payloads in diagnostics.
- Make data retention and telemetry minimal and explicit.

## 8. Open design questions

1. Which first workload offers a measurable saving with minimal server changes?
2. Should the first prototype be an application library, a backend component, or a combination?
3. Which language and runtime best fit the initial integration target?
4. What instrumentation can measure bytes accurately on target mobile platforms?
5. Which standard protocols and formats cover the first use cases without inventing a new protocol?
6. What quality and latency thresholds are acceptable for image optimization?

## 9. Architecture decision rule

Do not introduce a custom protocol, compression format, or complex intermediary until a baseline experiment demonstrates that existing mechanisms are insufficient.

Prefer explicit endpoint cooperation, standard mechanisms, modular strategies, measurable outcomes, and safe fallback behavior.
