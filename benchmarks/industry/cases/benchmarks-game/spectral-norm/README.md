# spectral-norm

## Common workload

Evaluate matrix A on demand, apply A followed by its transpose twice per iteration for ten iterations, then compute sqrt(dot(u,v)/dot(v,v)).

Small CLI arguments: `['100']`. The suite manifest pins the same official input/output fixtures for every entry. The performance profile uses the published larger arguments and an independently supplied output oracle.

Each language implements the workload in its own source folder. The runner compiles before measurement and verifies the exact output of every run using the common oracle.
