# n-body

## Common workload

Initialize the five published bodies, offset total momentum, perform symplectic Euler pairwise velocity and position updates, and print energies before and after the steps.

Small CLI arguments: `['1000']`. The suite manifest pins the same official input/output fixtures for every entry. The performance profile uses the published larger arguments and an independently supplied output oracle.

Each language implements the workload in its own source folder. The runner compiles before measurement and verifies the exact output of every run using the common oracle.
