---
title: "nbody"
description: "Five plain bodies (Sun, Jupiter, Saturn, Uranus, Neptune), each {x, y, z, vx, vy, vz, mass} in f64, advanced STEPS = 200000 times with DT = 0.01. Each advance first loops over..."
---
Five plain bodies (Sun, Jupiter, Saturn, Uranus, Neptune), each
`{x, y, z, vx, vy, vz, mass}` in f64, advanced `STEPS = 200000` times with
`DT = 0.01`. Each advance first loops over all pairs `i < j`, then loops
over all bodies updating positions. The same constants, integration math,
loop order and folds are used in every entry; `sqrt` is used identically
everywhere (no `pow(x, 1.5)`), and no entry uses a library physics routine.

## Constants

Units are the canonical Computer Language Shootout / Benchmarks Game units:
positions in AU, time in years, `SOLAR_MASS = 39.47841760435743` (= 4*pi^2,
the Sun's 1.9885e30 kg folded into these units) and `DAYS_PER_YEAR = 365.24`.
Velocities are written as the published per-day literals times
`DAYS_PER_YEAR`, and masses as the published solar-mass fractions times
`SOLAR_MASS`. Every entry and the generating model use these identical
decimal literals:

| body | x | y | z | vx (per day) | vy (per day) | vz (per day) | mass fraction |
|---|---|---|---|---|---|---|---|
| Sun | 0.0 | 0.0 | 0.0 | 0.0 | 0.0 | 0.0 | 1 (x SOLAR_MASS) |
| Jupiter | 4.84143144e+00 | -1.16032004e+00 | -1.03622044e-01 | 1.66007664e-03 | 7.69901118e-03 | -6.90460016e-05 | 9.54791938e-04 |
| Saturn | 8.34336671e+00 | 4.12479856e+00 | -4.03523417e-01 | -2.76742510e-03 | 4.99852801e-03 | 2.30417297e-05 | 2.85885980e-04 |
| Uranus | 1.28943695e+01 | -1.51111514e+01 | -2.23307578e-01 | 2.96460137e-03 | 2.37847173e-03 | -2.96589568e-05 | 4.36624404e-05 |
| Neptune | 1.53796971e+01 | -2.59193146e+01 | 1.79258772e-01 | 2.68067772e-03 | 1.62824170e-03 | -9.51592254e-05 | 5.15138902e-05 |

Velocity literals are each multiplied by `DAYS_PER_YEAR` (365.24) and mass
fractions by `SOLAR_MASS` when the bodies are built. As in the canonical
set-up, the Sun's velocity is then set to zero the total momentum,
componentwise in body order: `sun.v = -(sum(m_i * v_i)) / SOLAR_MASS`,
giving Sun velocity approximately
(-0.00038766340719363033, -0.003275359032866099, 2.393573404463623e-05).

## Algorithm

For each pair `i < j` in each advance, with `dx = bj.x - bi.x` (likewise
`dy`, `dz`):

```
distSq = dx*dx + dy*dy + dz*dz
mag = DT / (distSq * sqrt(distSq))
bi.vx = bi.vx + dx * mag * bj.mass   (likewise vy, vz)
bj.vx = bj.vx - dx * mag * bi.mass   (likewise vy, vz)
```

Then, in body order, `b.x = b.x + b.vx * DT` (likewise `y`, `z`).

After all steps the total energy is

```
e = sum(0.5 * m * (vx*vx + vy*vy + vz*vz))
    - sum over i<j of (G * mi * mj / dist),  dist = sqrt(distSq),  G = 1.0
```

(final energy is approximately -0.16908371284054838). Quantization:
`q = int(abs(e) * 1e9)` (truncation toward zero), folded as
`total = (total * 31 + (q % 65521)) % 65521`. Then for each body in order,
`v = int(x * 1000.0)`, `norm = ((v % 65521) + 65521) % 65521`, and
`total = (total * 31 + norm) % 65521`.

Goose has no references, so its bodies live in a global pool array
(`bodies: Body[>..]`, pushed in `make_bodies()`); the advance, energy and
fold loops are otherwise the same. Goose supports f64 and `sqrt` (via
`import math`), so no fixed-point representation is used anywhere.

Expected stdout (2 lines): `5` then `56247`.
Run: `python benchmarks/runner/run_benchmark.py --only nbody`

## Deviations

- Units / G: the specified advance formula `mag = DT / (distSq *
  sqrt(distSq))` is the canonical AU/year formula, in which G is folded
  to 1 and `SOLAR_MASS = 39.47841760435743` (4*pi^2). The SI value
  `G = 6.67e-11` and SI masses/positions cannot be combined with that
  formula, and SI energies (~1e35) would overflow the `int(abs(e) * 1e9)`
  quantization in fixed-width integer casts. This benchmark therefore
  uses the canonical AU/year units consistently throughout, with `G = 1.0`
  in the potential-energy term; `DT = 0.01` years and `STEPS = 200000`
  are as specified.
- The momentum offset (above) is part of the canonical initial
  conditions; it was not spelled out in the task text.
- Positions are updated in a separate loop after all pairs, as specified
  (the canonical Python entry interleaves the position update per body).
- cp3 writes the quantizers in its native idiom,
  `parseTo<i64>(Math.trunc(...))`, and `1000000000.0` for `1e9`; the value
  is exact in f64. cp3 verification passed: building in the entry folder
  with `cp3c build src/index.cp3 --show-runtime` and running the produced
  executable prints `5` / `56247`.

## Results

_Updated 2026-12-09T15:14:55 by `python benchmarks/runner/run_benchmark.py --only nbody --reps 3`._

```text
  * nbody  expected = 5
56247 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%         vs cp3  RSS MiB  bin KiB
  --------------------------------------------------------------------------
  rust        24.27    23.21   230.3  128.8  16.87x faster      4.7      843
  cpp         30.86    28.75   162.6  103.5  13.26x faster      5.2       23
  goose       34.43    27.99   180.8  106.6  11.89x faster      4.3       59
  go          47.09    40.45   691.9  144.0   8.69x faster      6.1     1755
  java        92.64    84.87   101.7    9.1   4.42x faster     39.3        3
  js          103.8    90.74   115.0   11.8   3.94x faster     40.2        -
  cp3         409.4    244.9   431.9   28.2       baseline      6.1      550
  python     1130.7   1129.7  1180.4    2.5   2.76x slower     11.5        -
    +  output verified: 8/8 match oracle '5\n56247'

gate: BIG WARN (fix this): nbody: cp3 409 ms is 13.26x cpp (31 ms), tripwire 1.20x
gate: BIG WARN (fix this): nbody: cp3 409 ms is 16.87x rust (24 ms), tripwire 1.20x
gate: BIG WARN (fix this): nbody: cp3 409 ms is 8.69x go (47 ms), tripwire 1.00x
gate: BIG WARN (fix this): nbody: cp3 409 ms is 3.94x js (104 ms), tripwire 1.00x
gate: BIG WARN (fix this): nbody: cp3 409 ms is 4.42x java (93 ms), tripwire 1.00x
```
