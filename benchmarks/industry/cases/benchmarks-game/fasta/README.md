# fasta

## Common workload

Repeat the published ALU sequence, then generate the IUB and human-frequency records using the same seeded linear congruential generator and cumulative probability sampling. Wrap each record at 60 columns.

Small CLI arguments: `['1000']`. The suite manifest pins the same official input/output fixtures for every entry. The performance profile uses the published larger arguments and an independently supplied output oracle.

Each language implements the workload in its own source folder. The runner compiles before measurement and verifies the exact output of every run using the common oracle.
