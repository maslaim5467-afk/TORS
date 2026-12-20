# TORS Platform Integration Plan

**Status:** Initial platform plan. This document records intended integration boundaries; implementation status must be tracked separately.

## 1. Shared implementation

The TORS engine is written in portable C17. It owns resource planning, strategy selection, cache policy, transfer scheduling, integrity validation, and common metrics.

Platform adapters provide lifecycle and initialization, platform networking interfaces, resource and permission access, platform-specific byte and flow measurements, threading and event delivery, and integration with the host application.

The core must not include Android framework headers or Linux-only networking headers in its portable modules.

## 2. Android integration

### Application-integrated mode

- Android applications call a Kotlin-facing API.
- Kotlin delegates suitable operations to the native C core through a narrow JNI boundary.
- JNI calls validate inputs, manage native object lifetimes, and translate errors.
- The C core remains independent of Android UI and lifecycle APIs.
- The application or its backend supplies resource semantics and endpoint capabilities.

### Network research mode

- An opt-in Android service may use Android VPNService after the user grants the platform VPN consent.
- The VPN interface exposes IP packets through a TUN file descriptor.
- TORS may account for packet/flow metadata and perform explicitly configured routing or filtering.
- Per-application routing is subject to Android API support and VPN configuration.
- VPN operation must be measured for battery, latency, throughput, and compatibility.

**Encryption boundary:** VPN packet access does not imply access to HTTPS plaintext. No general TLS interception or certificate bypass is part of this design. Content-aware optimization requires application integration or an authorized endpoint.

## 3. Linux integration

### Application-integrated mode

- Applications link to or call a documented TORS C API.
- The first prototype should use a controlled test client and a cooperating test server.
- Standard sockets and transport mechanisms should be preferred until an experiment demonstrates a need for additional dependencies.

### Network research mode

- An optional Linux service may use TUN for packet-level experiments.
- TUN creation and route configuration normally require administrative privileges or capabilities such as CAP_NET_ADMIN.
- Route changes must be explicit, reversible, and cleaned up on shutdown.
- The data-processing service should run with the least privilege practical.
- Packet and flow observation must not be described as plaintext access.

## 4. Shared API boundary

The public API should initially cover:
- create and destroy a TORS context;
- configure limits and permitted modes;
- submit a resource request with explicit requirements;
- query endpoint capabilities;
- receive progress, metrics, and completion events;
- cancel an operation;
- retrieve structured error information.

The API must define ownership, threading, cancellation, and callback rules before it is considered stable.

## 5. Recommended development sequence

1. Portable C core with unit tests and a Linux build.
2. Linux application integration with a controlled origin/server.
3. Network byte measurement and baseline comparison.
4. One proven content optimization.
5. Linux TUN packet-accounting prototype.
6. Android native build and JNI integration.
7. Android application-integrated prototype.
8. Android VPNService research prototype.
9. Cross-platform benchmarks and documented limitations.

## 6. Acceptance criteria

A platform adapter is not complete merely because it builds. Each milestone needs reproducible build instructions, automated tests for portable logic, integration tests on the target OS, documented permissions and failure behavior, byte measurements at a stated network layer, correctness and fallback tests, and latency/resource-use measurements.

## 7. Explicit non-goals

- Bypassing TLS, certificate validation, or application authentication.
- Claiming that VPN/TUN alone can optimize arbitrary encrypted payloads.
- Silently rerouting user traffic.
- Making irreversible system routing changes.
- Granting the core unnecessary system privileges.
