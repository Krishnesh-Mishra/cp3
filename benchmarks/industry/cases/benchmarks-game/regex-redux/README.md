# regex-redux

## Common workload

Strip FASTA headers and line breaks, count each of the nine non-overlapping regex patterns independently, apply the five ordered substitutions, and print the three lengths.

Small CLI arguments: `[]`. The suite manifest pins the same official input/output fixtures for every entry. The performance profile uses the published larger arguments and an independently supplied output oracle.

Each language implements the workload in its own source folder. The runner compiles before measurement and verifies the exact output of every run using the common oracle.
