# fannkuch-redux

## Common workload

Enumerate permutations by prefix rotation, copy each permutation, flip its prefix repeatedly until the first element is one, and accumulate alternating-sign checksum and maximum flips.

Small CLI arguments: `['7']`. The suite manifest pins the same official input/output fixtures for every entry. The performance profile uses the published larger arguments and an independently supplied output oracle.

Each language implements the workload in its own source folder. The runner compiles before measurement and verifies the exact output of every run using the common oracle.
