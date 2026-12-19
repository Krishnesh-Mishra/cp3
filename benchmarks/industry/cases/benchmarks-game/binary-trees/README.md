# binary-trees

## Common workload

Build full binary trees recursively, count every allocated node recursively, release temporary trees after checking, and keep one maximum-depth tree alive.

Small CLI arguments: `['10']`. The suite manifest pins the same official input/output fixtures for every entry. The performance profile uses the published larger arguments and an independently supplied output oracle.

Each language implements the workload in its own source folder. The runner compiles before measurement and verifies the exact output of every run using the common oracle.
