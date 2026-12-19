# k-nucleotide

## Common workload

Extract record THREE, enumerate every overlapping window using base-four encoding and hash maps for each requested length, sort frequency rows by descending count and ascending key, then print fragment counts.

Small CLI arguments: `[]`. The suite manifest pins the same official input/output fixtures for every entry. The performance profile uses the published larger arguments and an independently supplied output oracle.

Each language implements the workload in its own source folder. The runner compiles before measurement and verifies the exact output of every run using the common oracle.
