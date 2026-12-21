# TORS-PNG v1.0 experiment

This directory stores the reproducible reference-image measurements for the
initial versioned TORS-PNG container. The protocol is a lossless byte-preserving
envelope: it uses GZIP only when the complete container, including its 36-byte
header, is smaller than the source PNG; otherwise it uses the RAW fallback.

The committed summary is in [report.md](report.md) and its machine-readable
form is [results.json](results.json). The pinned source image remains unchanged
in the corpus directory. The full candidate container and byte-exact restored
PNG are retained in the successful GitHub Actions artifact rather than
duplicated as large files in Git.

Protocol specification: [TORS-PNG v1.0](../../../../docs/formats/TORS_PNG_CONTAINER_V1.md)

Workflow: [PNG container reference trial](../../../../.github/workflows/png-container-v01.yml)

Successful run: https://github.com/maslaim5467-afk/TORS/actions/runs/50823061755
