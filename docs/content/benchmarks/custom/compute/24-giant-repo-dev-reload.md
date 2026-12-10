---
title: "giant-repo-dev-reload"
---
This case has no README in the repository. The case directory (`benchmarks/custom/compute/giant-repo-dev-reload/`) contains: __pycache__, cp3, cpp, gen_fixture.py, go, java, js, python, runner.py, rust.

## Results

_Updated 2026-12-03T23:32:18 by `python benchmarks/runner/run_benchmark.py --reps 10 --seconds 10`._

```text
  ◆ giant-repo-dev-reload  expected = Hello, world! | one edit -> build -> rerun cycle; median/best/p95 across 10 alternating ed…
  lang    median ms  best ms   p95 ms    CV%         vs cp3  RSS MiB  bin KiB
  ───────────────────────────────────────────────────────────────────────────
  python      318.9    274.7    432.4   16.1  12.75x faster        -        -
  js          383.9    346.0    445.4    7.8  10.59x faster        -        -
  rust        856.8    735.2   7190.6  136.6   4.74x faster        -        -
  cpp         919.8    858.5   4000.7   78.7   4.42x faster        -        -
  java       1853.7   1736.2   1949.0    4.1   2.19x faster        -        -
  go         1927.7   1771.9   7615.9   72.7   2.11x faster        -        -
  cp3        4065.6   2777.9  57467.3  166.6       baseline        -        -
    ✗  cpp output 'Hi, world!'; expected 'Hello, world!'
    ✗  rust output 'Hi, world!'; expected 'Hello, world!'
    ✗  go output 'Hi, world!'; expected 'Hello, world!'
    ✗  js output 'Hi, world!'; expected 'Hello, world!'
    ✗  python output 'Hi, world!'; expected 'Hello, world!'
    ✗  java output 'Hi, world!'; expected 'Hello, world!'
    ✗  cp3 output 'Hi, world!'; expected 'Hello, world!'

gate: BIG WARN (fix this): giant-repo-dev-reload: cp3 4066 ms is 4.42x cpp (920 ms), tripwire 1.20x
gate: BIG WARN (fix this): giant-repo-dev-reload: cp3 4066 ms is 4.74x rust (857 ms), tripwire 1.20x
gate: BIG WARN (fix this): giant-repo-dev-reload: cp3 4066 ms is 2.11x go (1928 ms), tripwire 1.00x
gate: BIG WARN (fix this): giant-repo-dev-reload: cp3 4066 ms is 10.59x js (384 ms), tripwire 1.00x
gate: BIG WARN (fix this): giant-repo-dev-reload: cp3 4066 ms is 12.75x python (319 ms), tripwire 1.00x
gate: BIG WARN (fix this): giant-repo-dev-reload: cp3 4066 ms is 2.19x java (1854 ms), tripwire 1.00x
```
