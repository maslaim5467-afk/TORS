# TORS-PNG v1.0 experiment

This directory stores reproducible measurements for the initial versioned
TORS-PNG container. The protocol is a lossless byte-preserving envelope that
uses GZIP only if the full container (including its 36-byte header) is smaller
than the source PNG; otherwise it uses the RAW fallback.

The pinned source image remains unchanged in the corpus directory.
Workflow-generated reports, machine-readable results, and candidate
containers are written to latest/ as an Actions artifact and are not committed
automatically.

Specification: docs/formats/TORS_PNG_CONTAINER_V1.md

Workflow: .github/workflows/png-container-v01.yml
