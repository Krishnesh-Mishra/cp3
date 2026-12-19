# reverse-complement

## Common workload

Read one FASTA record at a time, translate every nucleotide with the same complement table, reverse the record, and emit lines of 60 bytes.

Small CLI arguments: `[]`. The suite manifest pins the same official input/output fixtures for every entry. The performance profile uses the published larger arguments and an independently supplied output oracle.

Each language implements the workload in its own source folder. The runner compiles before measurement and verifies the exact output of every run using the common oracle.
