# mandelbrot

## Common workload

For each pixel, iterate the same scalar complex recurrence up to 50 iterations with an escape radius of two. Pack the membership bits in PBM row order.

Small CLI arguments: `['200']`. The suite manifest pins the same official input/output fixtures for every entry. The performance profile uses the published larger arguments and an independently supplied output oracle.

Each language implements the workload in its own source folder. The runner compiles before measurement and verifies the exact output of every run using the common oracle.
