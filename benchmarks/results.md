

## Latest results by test

<!-- latest-by-test:start -->
<!-- test:health-server:start -->
### health-server
_Updated 2026-11-20T19:16:00 by `python benchmarks/runner/run_benchmark.py`._

```text
  * health-server  median boot/req/s; pooled latency p50/p95; CV = run-to-run variation %
  lang        ok/run  boot ms  p50 ms  p95 ms   req/s  RPS CV%  errors  vs cp3  RSS MiB  bin KiB
  ----------------------------------------------------------------------------------------------
  rust           1/1    520.9    0.11    0.23  11,215        -       0       -      9.0     2154
  cpp            1/1     58.2    0.22    0.49   8,796        -       0       -      6.4       65
  dotnet         1/1    573.4    0.26    0.53   8,078        -       0       -    238.4        8
  go             1/1    529.7    0.15    0.48   7,437        -       0       -     70.4    15630
  python         1/1    517.7    0.21    0.41   6,713        -       0       -     23.8        -
  js-fastify     1/1   2081.6    0.17    0.28   6,243        -       0       -     68.1        -
  js             1/1   5202.1    0.34    0.94   4,009        -       0       -     63.6        -
  java           0/1        -       -       -  no run        -       0       -        -        -
  cp3            0/1        -       -       -  no run        -       0       -        -        -
  goose          0/1        -       -       -  no run        -       0       -        -        -
    ! cp3  not runnable yet: src/index.cp3:20:1: warning: CP3521: parseTo with a non-literal string argument outside a try block
           can throw SyntaxError/RangeError at runtime
```
<!-- test:health-server:end -->

<!-- test:health-server-multi:start -->
### health-server-multi
_Updated 2026-11-20T19:17:27 by `python benchmarks/runner/run_benchmark.py`._

```text
  * health-server-multi  median boot/req/s; pooled latency p50/p95; CV = run-to-run variation %
  lang        ok/run  boot ms  p50 ms  p95 ms   req/s  RPS CV%  errors  vs cp3  RSS MiB  bin KiB
  ----------------------------------------------------------------------------------------------
  js-fastify     1/1   1553.3    0.16    0.35  67,244        -       0       -     54.6        -
  python         1/1    512.2    0.20    0.50  62,500        -       0       -     22.6        -
  cpp            1/1    508.3    0.09    0.45  56,242        -      12       -      6.5       66
  rust           1/1    521.9    0.13    0.50  56,134        -       0       -     10.4     2154
  go             1/1    542.8    0.35    0.52  50,821        -       0       -     74.1    15630
  dotnet         1/1    561.3    0.22    0.33  26,734        -       0       -    350.4        9
  js             1/1   1564.1    0.26    0.45  25,568        -       0       -     50.4        -
  java           0/1        -       -       -  no run        -       0       -        -        -
  cp3            0/1        -       -       -  no run        -       0       -        -        -
  goose          0/1        -       -       -  no run        -       0       -        -        -
    ! cp3  not runnable yet: src/index.cp3:21:1: warning: CP3521: parseTo with a non-literal string argument outside a try block
           can throw SyntaxError/RangeError at runtime
```
<!-- test:health-server-multi:end -->

<!-- test:compute-single:start -->
### compute-single
_Updated 2026-11-20T19:25:22 by `python benchmarks/runner/run_benchmark.py`._

```text
  * compute-single  expected = 131434424 (total Collatz steps for 1..1,000,000) | median/best/p95 ms; CV = variation %
  lang    median ms  best ms   p95 ms   CV%         vs cp3  RSS MiB  bin KiB
  --------------------------------------------------------------------------
  rust        189.9    187.3    200.0  30.5   2.40x faster      4.7      839
  cpp         267.3    260.7    273.6  10.4   1.71x faster      4.7       22
  go          284.2    280.5    290.0  33.2   1.61x faster      6.1     1750
  java        365.2    358.3    776.5  40.7   1.25x faster     39.3        1
  cp3         456.3    451.4    619.2  19.8       baseline      5.9      414
  js         1560.5   1544.9   1574.2   0.8   3.42x slower     38.5        -
  python    27613.2  26710.5  28193.0   6.1  60.52x slower     11.0        -
    +  output verified: 7/7 match oracle '131434424'

gate: BIG WARN (fix this): compute-single: cp3 456 ms is 1.71x cpp (267 ms), tripwire 1.20x
gate: BIG WARN (fix this): compute-single: cp3 456 ms is 2.40x rust (190 ms), tripwire 1.20x
gate: BIG WARN (fix this): compute-single: cp3 456 ms is 1.61x go (284 ms), tripwire 1.00x
gate: BIG WARN (fix this): compute-single: cp3 456 ms is 1.25x java (365 ms), tripwire 1.00x
```
<!-- test:compute-single:end -->

<!-- test:compute-single-int:start -->
### compute-single-int
_Updated 2026-11-20T19:33:24 by `python benchmarks/runner/run_benchmark.py`._

```text
  * compute-single-int  expected = 131434424 (total Collatz steps for 1..1,000,000) | median/best/p95 ms; CV = variation %
  lang    median ms  best ms   p95 ms   CV%         vs cp3  RSS MiB  bin KiB
  --------------------------------------------------------------------------
  rust        186.9    184.6    191.8  31.5   2.44x faster      4.7      839
  cpp         263.5    257.6    266.3  10.2   1.73x faster      4.7       22
  go          280.6    276.8    296.9  33.2   1.62x faster      6.1     1750
  cp3         455.2    449.5    620.9  18.5       baseline      5.9      414
  java        763.9    371.0    779.5  34.2   1.68x slower     39.3        1
  js         1530.3   1518.9   1542.6   0.7   3.36x slower     38.6        -
  python    28044.9  27007.2  28486.5   2.4  61.61x slower     11.0        -
    +  output verified: 7/7 match oracle '131434424'

gate: BIG WARN (fix this): compute-single-int: cp3 455 ms is 1.73x cpp (263 ms), tripwire 1.20x
gate: BIG WARN (fix this): compute-single-int: cp3 455 ms is 2.44x rust (187 ms), tripwire 1.20x
gate: BIG WARN (fix this): compute-single-int: cp3 455 ms is 1.62x go (281 ms), tripwire 1.00x
```
<!-- test:compute-single-int:end -->

<!-- test:compute-multi:start -->
### compute-multi
_Updated 2026-11-20T19:34:16 by `python benchmarks/runner/run_benchmark.py`._

```text
  * compute-multi  expected = 131434424 (same total split across all cores) | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%         vs cp3  RSS MiB  bin KiB
  --------------------------------------------------------------------------
  rust        34.81    29.79   43.93  115.7  18.88x faster      4.9      849
  go          47.92    40.58   61.63  124.0  13.71x faster      7.1     1759
  cpp         48.48    41.82   55.69   51.0  13.55x faster      5.0       24
  java        135.0    120.0   168.0   11.4   4.87x faster     41.8        1
  js          334.7    308.2   345.6    6.0   1.96x faster    286.1        -
  cp3         657.2    454.4   995.5   33.3       baseline      6.1      696
  python     1478.4   1427.9  1569.3    4.3   2.25x slower     19.9        -
    +  output verified: 7/7 match oracle '131434424'

gate: BIG WARN (fix this) multi-core compute-multi: cp3 657 ms is 13.55x cpp (48 ms); multi-core rows must be faster than cpp (target < 1.00x)
gate: BIG WARN (fix this): compute-multi: cp3 657 ms is 18.88x rust (35 ms), tripwire 1.20x
gate: BIG WARN (fix this): compute-multi: cp3 657 ms is 13.71x go (48 ms), tripwire 1.00x
gate: BIG WARN (fix this): compute-multi: cp3 657 ms is 1.96x js (335 ms), tripwire 1.00x
gate: BIG WARN (fix this): compute-multi: cp3 657 ms is 4.87x java (135 ms), tripwire 1.00x
```
<!-- test:compute-multi:end -->

<!-- test:hello-world:start -->
### hello-world
_Updated 2026-11-20T19:34:26 by `python benchmarks/runner/run_benchmark.py`._

```text
  * hello-world  expected = Hello, world! | spawn -> exit wall time; 15 runs | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%        vs cp3  RSS MiB  bin KiB
  -------------------------------------------------------------------------
  rust        15.47    11.47   21.84  197.1  1.21x faster      4.7      839
  cp3         18.66    13.01   100.3  179.4      baseline      5.9      410
  cpp         19.36    10.74   22.47  107.8  1.04x slower      5.1       22
  go          19.73    11.45   22.46  227.0  1.06x slower      5.8     1750
  python      33.02    31.30   37.73   24.7  1.77x slower     11.0        -
  js          62.35    54.54   76.94   12.7  3.34x slower     35.4        -
  java        66.38    60.76   80.98    9.6  3.56x slower     39.0        0
    +  output verified: 7/7 match oracle 'Hello, world!'

gate: BIG WARN (fix this): hello-world: cp3 19 ms is 1.21x rust (15 ms), tripwire 1.20x
```
<!-- test:hello-world:end -->

<!-- test:dev-reload:start -->
### dev-reload
_Updated 2026-11-20T19:36:27 by `python benchmarks/runner/run_benchmark.py`._

```text
  * dev-reload  expected = Hello, world! | one edit -> build -> rerun cycle; median/best/p95 across 15 alternating edits | medi..
  lang    median ms  best ms  p95 ms    CV%         vs cp3  RSS MiB  bin KiB
  --------------------------------------------------------------------------
  python      36.34    32.89   45.20   15.2  37.24x faster        -        -
  js          61.11    56.10   67.11   12.9  22.14x faster        -        -
  java        565.4    514.0   611.2    7.8   2.39x faster        -        -
  cpp         733.1    693.3   763.6    3.6   1.85x faster        -        -
  rust        928.2    700.3  1021.4   25.5   1.46x faster        -        -
  cp3        1353.0   1282.9  1452.9   38.7       baseline        -        -
  go         1867.6   1800.1  1986.6  215.7   1.38x slower        -        -
    +  output verified: 7/7 match oracle 'Hello, world!'

gate: BIG WARN (fix this): dev-reload: cp3 1353 ms is 1.85x cpp (733 ms), tripwire 1.20x
gate: BIG WARN (fix this): dev-reload: cp3 1353 ms is 1.46x rust (928 ms), tripwire 1.20x
gate: BIG WARN (fix this): dev-reload: cp3 1353 ms is 22.14x js (61 ms), tripwire 1.00x
gate: BIG WARN (fix this): dev-reload: cp3 1353 ms is 37.24x python (36 ms), tripwire 1.00x
gate: BIG WARN (fix this): dev-reload: cp3 1353 ms is 2.39x java (565 ms), tripwire 1.00x
```
<!-- test:dev-reload:end -->

<!-- test:giant-repo-dev-reload:start -->
### giant-repo-dev-reload
_Updated 2026-11-20T19:39:30 by `python benchmarks/runner/run_benchmark.py`._

```text
  * giant-repo-dev-reload  expected = Hello, world! | one edit -> build -> rerun cycle; median/best/p95 across 15 alternating e..
  lang    median ms  best ms  p95 ms    CV%        vs cp3  RSS MiB  bin KiB
  -------------------------------------------------------------------------
  python      260.8    229.7   337.0   16.4  8.39x faster        -        -
  js          344.0    328.7   368.0    4.6  6.36x faster        -        -
  cpp         792.4    759.0   818.3  119.0  2.76x faster        -        -
  rust        853.4    823.2   917.1  112.4  2.56x faster        -        -
  java       1675.5   1551.1  2725.9   29.4  1.31x faster        -        -
  go         1897.6   1785.2  2078.3   45.7  1.15x faster        -        -
  cp3        2186.9   1978.1  4384.4  176.6      baseline        -        -
    +  output verified: 7/7 match oracle 'Hello, world!'

gate: BIG WARN (fix this): giant-repo-dev-reload: cp3 2187 ms is 2.76x cpp (792 ms), tripwire 1.20x
gate: BIG WARN (fix this): giant-repo-dev-reload: cp3 2187 ms is 2.56x rust (853 ms), tripwire 1.20x
gate: BIG WARN (fix this): giant-repo-dev-reload: cp3 2187 ms is 1.15x go (1898 ms), tripwire 1.00x
gate: BIG WARN (fix this): giant-repo-dev-reload: cp3 2187 ms is 6.36x js (344 ms), tripwire 1.00x
gate: BIG WARN (fix this): giant-repo-dev-reload: cp3 2187 ms is 8.39x python (261 ms), tripwire 1.00x
gate: BIG WARN (fix this): giant-repo-dev-reload: cp3 2187 ms is 1.31x java (1676 ms), tripwire 1.00x
```
<!-- test:giant-repo-dev-reload:end -->

<!-- test:string-churn:start -->
### string-churn
_Updated 2026-11-20T19:43:12 by `python benchmarks/runner/run_benchmark.py`._

```text
  * string-churn  expected = 852167 | scale: default (50000 iterations) | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms   CV%  vs cp3  RSS MiB  bin KiB
  ------------------------------------------------------------------
  rust        371.0    366.5   380.4  16.1       -      5.0      842
  cpp        1684.3   1665.5  2393.9  44.1       -      5.1       26
  python     1859.3   1825.2  1895.1   1.4       -     11.2        -
  js         2583.3   2539.0  3065.9  55.9       -     46.6        -
  java       2731.1   2605.4  2796.4   2.3       -    553.2        2
  go         4581.5   3651.2  5148.5  12.6       -     80.7     1765
  cp3             -        -       -     -       -        -        -
    ! cp3  not runnable yet: src/index.cp3:39:1: error: CP3411: type mismatch: native mode has no implicit numeric conversion from
           'usize' to 'number'
    +  output verified: 6/6 match oracle '852167'
```
<!-- test:string-churn:end -->

<!-- test:sha256-churn:start -->
### sha256-churn
_Updated 2026-11-20T19:43:27 by `python benchmarks/runner/run_benchmark.py`._

```text
  * sha256-churn  expected = 218229 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%  vs cp3  RSS MiB  bin KiB
  -------------------------------------------------------------------
  go          62.74    55.98   75.42  117.4       -      6.0     1922
  python      117.7    95.71   138.7   14.6       -     13.4        -
  js          130.4    111.4   146.3    9.1       -     42.1        -
  java        354.9    170.6   369.4   18.9       -     50.0        1
  cp3             -        -       -      -       -        -        -
    ! cp3  not runnable yet: src/index.cp3:29:1: error: CP3411: type mismatch: native mode has no implicit numeric conversion from
           'usize' to 'number'
    +  output verified: 4/4 match oracle '218229'
```
<!-- test:sha256-churn:end -->

<!-- test:buffer-copy:start -->
### buffer-copy
_Updated 2026-11-20T19:43:43 by `python benchmarks/runner/run_benchmark.py`._

```text
  * buffer-copy  expected = 688024 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%  vs cp3  RSS MiB  bin KiB
  -------------------------------------------------------------------
  cpp         21.36    14.94   123.2   86.8       -      4.8       24
  rust        24.08    22.24   35.04  143.8       -      4.8      841
  python      64.20    60.94   91.62   15.7       -     11.7        -
  go          73.19    58.13   80.44  125.0       -     54.7     1752
  java        156.3    117.1   171.4   14.9       -    264.6        1
  js          244.0    225.4   262.2    5.7       -    116.0        -
  cp3             -        -       -      -       -        -        -
    ! cp3  not runnable yet: src/index.cp3:33:1: error: CP3411: type mismatch: native mode has no implicit numeric conversion from
           'usize' to 'number'
    +  output verified: 6/6 match oracle '688024'
```
<!-- test:buffer-copy:end -->

<!-- test:typed-array-sum:start -->
### typed-array-sum
_Updated 2026-11-20T19:44:16 by `python benchmarks/runner/run_benchmark.py`._

```text
  * typed-array-sum  expected = 135618465 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%  vs cp3  RSS MiB  bin KiB
  -------------------------------------------------------------------
  cpp         29.62    25.50   35.14   75.7       -     13.3       24
  rust        37.16    33.33   49.94  102.2       -     13.3      843
  go          42.11    35.07   48.93  148.0       -     15.7     1750
  js          100.3    93.06   123.5   12.0       -     49.3        -
  java        114.1    104.7   132.3   13.5       -     48.6        1
  python     1473.9   1453.9  1495.8    1.1       -     20.2        -
  cp3             -        -       -      -       -        -        -
    ! cp3  not runnable yet: src/index.cp3:29:1: error: CP3401: type mismatch: cannot construct 'Float64Array' from 'usize'
           (expected a length, an array, a typed array or an ArrayBuffer)
    +  output verified: 6/6 match oracle '135618465'
```
<!-- test:typed-array-sum:end -->

<!-- test:math-kernel:start -->
### math-kernel
_Updated 2026-11-20T19:45:32 by `python benchmarks/runner/run_benchmark.py`._

```text
  * math-kernel  expected = 177047762 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%         vs cp3  RSS MiB  bin KiB
  --------------------------------------------------------------------------
  cpp         39.81    36.69   46.01   62.6   1.26x faster      4.7       23
  rust        48.00    44.98   52.69   97.5   1.04x faster      4.7      840
  cp3         50.09    45.28   111.4  110.1       baseline      5.4      430
  go          119.6    109.9   125.8   75.0   2.39x slower      6.0     1762
  js          156.2    138.9   166.2    6.3   3.12x slower     40.2        -
  java        169.8    151.2   185.6    8.3   3.39x slower     39.3        1
  python     3259.2   3102.4  5300.0   46.3  65.07x slower     11.2        -
    +  output verified: 7/7 match oracle '177047762'

gate: BIG WARN (fix this): math-kernel: cp3 50 ms is 1.26x cpp (40 ms), tripwire 1.20x
```
<!-- test:math-kernel:end -->

<!-- test:word-frequency:start -->
### word-frequency
_Updated 2026-11-20T19:46:03 by `python benchmarks/runner/run_benchmark.py`._

```text
  * word-frequency  expected = 37425343 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%        vs cp3  RSS MiB  bin KiB
  -------------------------------------------------------------------------
  go          49.11    43.12   51.93  137.8  2.10x faster      6.1     1762
  cpp         67.04    65.65   71.63   38.9  1.54x faster      4.8       26
  rust        67.73    64.43   71.37   73.2  1.52x faster      4.8      847
  cp3         103.2    98.99   108.9   43.5      baseline      6.4      713
  java        144.1    141.7   149.5    2.7  1.40x slower     72.9        1
  js          233.8    223.1   244.0    3.2  2.26x slower     38.8        -
  python      661.8    649.6   682.3    1.6  6.41x slower     11.1        -
    +  output verified: 7/7 match oracle '37425343'

gate: BIG WARN (fix this): word-frequency: cp3 103 ms is 1.54x cpp (67 ms), tripwire 1.20x
gate: BIG WARN (fix this): word-frequency: cp3 103 ms is 1.52x rust (68 ms), tripwire 1.20x
gate: BIG WARN (fix this): word-frequency: cp3 103 ms is 2.10x go (49 ms), tripwire 1.00x
```
<!-- test:word-frequency:end -->

<!-- test:object-churn:start -->
### object-churn
_Updated 2026-11-20T19:47:16 by `python benchmarks/runner/run_benchmark.py`._

```text
  * object-churn  expected = 90641269 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms   CV%         vs cp3  RSS MiB  bin KiB
  -------------------------------------------------------------------------
  go          69.20    65.47   79.35  98.7  13.40x faster     46.5     1751
  rust        150.8    146.7   158.0  13.9   6.15x faster     62.5      841
  java        193.1    166.4   252.6  18.2   4.80x faster    126.6        1
  cpp         357.4    351.6   375.7   8.4   2.59x faster     62.5       23
  js          424.9    404.5   447.9   3.1   2.18x faster    303.9        -
  cp3         927.3    898.4  1247.5  27.9       baseline    196.9      422
  python     1800.5   1737.8  1866.4   2.8   1.94x slower    233.9        -
    +  output verified: 7/7 match oracle '90641269'

gate: BIG WARN (fix this): object-churn: cp3 927 ms is 2.59x cpp (357 ms), tripwire 1.20x
gate: BIG WARN (fix this): object-churn: cp3 927 ms is 6.15x rust (151 ms), tripwire 1.20x
gate: BIG WARN (fix this): object-churn: cp3 927 ms is 13.40x go (69 ms), tripwire 1.00x
gate: BIG WARN (fix this): object-churn: cp3 927 ms is 2.18x js (425 ms), tripwire 1.00x
gate: BIG WARN (fix this): object-churn: cp3 927 ms is 4.80x java (193 ms), tripwire 1.00x
```
<!-- test:object-churn:end -->

<!-- test:array-growth:start -->
### array-growth
_Updated 2026-11-20T19:48:11 by `python benchmarks/runner/run_benchmark.py`._

```text
  * array-growth  expected = 200000010000000 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms   CV%         vs cp3  RSS MiB  bin KiB
  -------------------------------------------------------------------------
  cp3         81.51    76.30   224.9  71.0       baseline    158.1      416
  cpp         130.8    122.3   153.0  22.6   1.60x slower    261.2       23
  rust        149.3    142.3   173.7  39.6   1.83x slower    261.7      840
  go          231.1    205.0   280.1  34.4   2.84x slower    654.3     1750
  java        242.7    232.6   261.0   4.3   2.98x slower    554.9        1
  js          346.4    341.2   352.2   1.2   4.25x slower    363.6        -
  python     1797.8   1766.3  1841.6   1.1  22.05x slower    831.7        -
    +  output verified: 7/7 match oracle '200000010000000'
```
<!-- test:array-growth:end -->

<!-- test:closure-capture:start -->
### closure-capture
_Updated 2026-11-20T19:48:55 by `python benchmarks/runner/run_benchmark.py`._

```text
  * closure-capture  expected = 16666688333331 998521500000 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%  vs cp3  RSS MiB  bin KiB
  -------------------------------------------------------------------
  rust        20.86    18.66   25.82  162.5       -      4.8      840
  go          25.16    20.50   30.00  200.1       -      6.2     1752
  cpp         85.65    82.23   91.50   21.2       -    182.9       24
  java        142.5    139.9   156.6    4.9       -     78.7        2
  js          798.3    781.8   814.2    1.9       -    293.3        -
  python     1463.2   1453.4  1539.3    3.4       -     11.5        -
  cp3             -        -       -      -       -        -        -
    ! cp3  not runnable yet: src/index.cp3:47:1: error: CP3411: type mismatch: native mode has no implicit numeric conversion from
           'usize' to 'i64'
    +  output verified: 6/6 match oracle '16666688333331 998521500000'
```
<!-- test:closure-capture:end -->

<!-- test:interface-dispatch:start -->
### interface-dispatch
_Updated 2026-11-20T19:49:54 by `python benchmarks/runner/run_benchmark.py`._

```text
  * interface-dispatch  expected = 37999986 66000000 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%         vs cp3  RSS MiB  bin KiB
  --------------------------------------------------------------------------
  go          57.57    51.56   62.52  120.5  12.58x faster     63.8     1754
  rust        133.8    126.8   153.1   38.9   5.41x faster     91.2      841
  cpp         155.2    149.8   162.1   18.2   4.67x faster    111.6       25
  java        190.3    179.7   208.3    5.4   3.80x faster    154.6        2
  js          555.2    524.7   575.3    3.0   1.30x faster    388.8        -
  cp3         724.1    718.6   858.4    9.4       baseline    327.4      428
  python     1555.5   1528.4  1609.0    1.7   2.15x slower    236.8        -
    +  output verified: 7/7 match oracle '37999986 66000000'

gate: BIG WARN (fix this): interface-dispatch: cp3 724 ms is 4.67x cpp (155 ms), tripwire 1.20x
gate: BIG WARN (fix this): interface-dispatch: cp3 724 ms is 5.41x rust (134 ms), tripwire 1.20x
gate: BIG WARN (fix this): interface-dispatch: cp3 724 ms is 12.58x go (58 ms), tripwire 1.00x
gate: BIG WARN (fix this): interface-dispatch: cp3 724 ms is 1.30x js (555 ms), tripwire 1.00x
gate: BIG WARN (fix this): interface-dispatch: cp3 724 ms is 3.80x java (190 ms), tripwire 1.00x
```
<!-- test:interface-dispatch:end -->

<!-- test:generics-mono:start -->
### generics-mono
_Updated 2026-11-20T19:50:22 by `python benchmarks/runner/run_benchmark.py`._

```text
  * generics-mono  expected = 998986007 998986007 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%         vs cp3  RSS MiB  bin KiB
  --------------------------------------------------------------------------
  rust        28.42    27.06   36.36  129.7  13.07x faster      4.7      839
  cpp         28.76    26.49   31.90   65.9  12.91x faster      4.7       22
  go          32.42    26.11   38.51  181.0  11.45x faster      6.1     1750
  js          90.48    82.50   115.4   11.7   4.10x faster     40.5        -
  java        110.6    101.9   132.9   10.5   3.36x faster     54.0        2
  cp3         371.3    366.0   520.2   22.7       baseline      5.6      424
  python      624.8    620.0   632.2    1.1   1.68x slower     11.2        -
    +  output verified: 7/7 match oracle '998986007 998986007'

gate: BIG WARN (fix this): generics-mono: cp3 371 ms is 12.91x cpp (29 ms), tripwire 1.20x
gate: BIG WARN (fix this): generics-mono: cp3 371 ms is 13.07x rust (28 ms), tripwire 1.20x
gate: BIG WARN (fix this): generics-mono: cp3 371 ms is 11.45x go (32 ms), tripwire 1.00x
gate: BIG WARN (fix this): generics-mono: cp3 371 ms is 4.10x js (90 ms), tripwire 1.00x
gate: BIG WARN (fix this): generics-mono: cp3 371 ms is 3.36x java (111 ms), tripwire 1.00x
```
<!-- test:generics-mono:end -->

<!-- test:json-roundtrip:start -->
### json-roundtrip
_Updated 2026-11-20T19:50:50 by `python benchmarks/runner/run_benchmark.py`._

```text
  * json-roundtrip  expected = 664346 | 20,000 parse+stringify round trips of one 310-byte record | median/best/p95 ms; CV = va..
  lang    median ms  best ms  p95 ms   CV%        vs cp3  RSS MiB  bin KiB
  ------------------------------------------------------------------------
  js          111.7    105.1   119.1   4.2  1.02x faster     40.8        -
  cp3         113.9    111.5   324.7  52.9      baseline      5.6      792
  go          150.3    146.5   162.1  65.2  1.32x slower     14.3     2154
  java        220.8    217.2   237.2   3.7  1.94x slower    153.5        4
  python      277.2    270.5   282.5   2.7  2.43x slower     12.6        -
    +  output verified: 5/5 match oracle '664346'

gate: BIG WARN (fix this): json-roundtrip: cp3 114 ms is 1.02x js (112 ms), tripwire 1.00x
```
<!-- test:json-roundtrip:end -->

<!-- test:async-fanout:start -->
### async-fanout
_Updated 2026-11-20T19:51:45 by `python benchmarks/runner/run_benchmark.py`._

```text
  * async-fanout  expected = 99898 | 10,000-timer fan-out joined at once, then 10,000 chained awaits | median/best/p95 ms; CV =..
  lang    median ms  best ms  p95 ms    CV%         vs cp3  RSS MiB  bin KiB
  --------------------------------------------------------------------------
  go          18.41    15.48   25.53  228.1   1.09x faster     10.8     1760
  cp3         20.09    17.50   176.6  175.3       baseline      9.7      814
  js          79.45    75.22   86.77    5.5   3.96x slower     51.3        -
  java        204.4    187.8   217.9    5.0  10.17x slower     99.6        3
  python      249.9    245.6   258.0   51.0  12.44x slower     35.5        -
    +  output verified: 5/5 match oracle '99898'

gate: BIG WARN (fix this): async-fanout: cp3 20 ms is 1.09x go (18 ms), tripwire 1.00x
```
<!-- test:async-fanout:end -->

<!-- test:env-injection:start -->
### env-injection
_Updated 2026-11-20T19:52:17 by `python benchmarks/runner/run_benchmark.py`._

```text
  * env-injection  expected = 133644 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%        vs cp3  RSS MiB  bin KiB
  -------------------------------------------------------------------------
  cp3         93.87    87.76  1210.9  172.1      baseline      7.3      718
  java        123.0    116.1   138.3    5.6  1.31x slower     61.9        1
  rust        138.8    132.4   140.9   35.1  1.48x slower      4.8      840
  cpp         155.3    151.3   164.0   15.7  1.65x slower      4.7       23
  go          165.7    161.5   171.5   47.1  1.77x slower     12.5     1755
  js          333.1    326.0   339.3    1.3  3.55x slower     40.5        -
  python      375.3    370.7   381.7    2.3  4.00x slower     11.1        -
    +  output verified: 7/7 match oracle '133644'
```
<!-- test:env-injection:end -->

<!-- test:file-roundtrip:start -->
### file-roundtrip
_Updated 2026-11-20T21:00:05 by `python benchmarks/runner/run_benchmark.py`._

```text
  * file-roundtrip  expected = 698140 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms   CV%  vs cp3  RSS MiB  bin KiB
  ------------------------------------------------------------------
  java        211.4    201.3   223.9   3.3       -     43.7        2
  rust        326.6    206.9   551.2  61.4       -      5.1      842
  js          359.2    331.5   386.2   5.3       -     40.9        -
  python      425.0    380.8   469.4   7.7       -     13.9        -
  go          529.8    318.7  1269.4  55.1       -     10.5     1900
  cpp        1276.8   1162.4  1406.7   9.5       -      5.8       35
  cp3             -        -       -     -       -        -        -
    x cpp  run failed: [runner] command timed out after 900s and was killed
    ! cp3  not runnable yet: src/index.cp3:35:1: error: CP3414: the type 'number' is not available in native mode; use 'f64'
    +  output verified: 6/6 match oracle '698140'
```
<!-- test:file-roundtrip:end -->

<!-- test:path-join:start -->
### path-join
_Updated 2026-11-20T21:00:54 by `python benchmarks/runner/run_benchmark.py`._

```text
  * path-join  expected = 425577 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms   CV%        vs cp3  RSS MiB  bin KiB
  ------------------------------------------------------------------------
  go          77.22    69.19   87.21  81.4  3.53x faster     11.9     1768
  rust        216.2    203.0   297.8  26.0  1.26x faster      4.7      841
  cp3         272.9    264.7   418.6  29.9      baseline      5.5      436
  java        327.4    317.7   337.7   2.1  1.20x slower    152.1        1
  js          409.0    403.2   429.8   2.4  1.50x slower     42.1        -
  cpp         554.7    543.7   563.5   5.6  2.03x slower      5.0       33
  python      776.1    770.0   803.9   1.9  2.84x slower     11.0        -
    +  output verified: 7/7 match oracle '425577'

gate: BIG WARN (fix this): path-join: cp3 273 ms is 1.26x rust (216 ms), tripwire 1.20x
gate: BIG WARN (fix this): path-join: cp3 273 ms is 3.53x go (77 ms), tripwire 1.00x
```
<!-- test:path-join:end -->

<!-- test:date-format:start -->
### date-format
_Updated 2026-11-20T21:01:06 by `python benchmarks/runner/run_benchmark.py`._

```text
  * date-format  expected = 796897 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%  vs cp3  RSS MiB  bin KiB
  -------------------------------------------------------------------
  cpp         28.95    24.15   39.77   76.5       -      4.8       51
  go          32.10    30.36   38.99  174.4       -      7.7     1815
  js          94.95    88.52   110.6   10.2       -     40.8        -
  java        121.9    98.74   134.4    9.2       -     54.5        2
  python      201.8    197.0   212.3    7.2       -     11.2        -
  cp3             -        -       -      -       -        -        -
    ! cp3  not runnable yet: src/index.cp3:62:1: error: CP3411: type mismatch: native mode has no implicit numeric conversion from
           'i64' to 'i32'
    +  output verified: 5/5 match oracle '796897'
```
<!-- test:date-format:end -->

<!-- test:os-probe:start -->
### os-probe
_Updated 2026-11-20T21:02:07 by `python benchmarks/runner/run_benchmark.py`._

```text
  * os-probe  expected = 208981 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms   CV%  vs cp3  RSS MiB  bin KiB
  ------------------------------------------------------------------
  java        203.2    199.5   215.9   3.0       -     43.4        2
  cpp         240.9    235.9   246.1  11.9       -      4.8       24
  go          502.1    496.1   512.1  20.0       -     12.1     1758
  python      664.2    644.0   674.7   2.6       -     14.2        -
  js         2077.8   1989.1  2302.4   5.6       -     42.2        -
  cp3             -        -       -     -       -        -        -
    ! cp3  not runnable yet: src/index.cp3:34:1: error: CP3411: type mismatch: native mode has no implicit numeric conversion from
           'number' to 'i64'
    +  output verified: 5/5 match oracle '208981'
```
<!-- test:os-probe:end -->

<!-- test:binary-trees:start -->
### binary-trees
_Updated 2026-11-20T21:02:37 by `python benchmarks/runner/run_benchmark.py`._

```text
  * binary-trees  expected = 1348958 | full binary trees to depth 13, recursive build and check | median/best/p95 ms; CV = vari..
  lang    median ms  best ms  p95 ms   CV%        vs cp3  RSS MiB  bin KiB
  ------------------------------------------------------------------------
  rust        49.06    43.66   56.50  91.1  9.41x faster      5.2      841
  cpp         72.41    69.40   75.85  29.2  6.38x faster      5.8       36
  go          80.39    74.66   91.60  91.4  5.74x faster     12.2     1751
  java        90.56    85.88   105.3   7.5  5.10x faster     60.4        1
  js          166.6    155.4   172.8   5.8  2.77x faster     44.9        -
  python      289.7    283.1   603.5  33.3  1.59x faster     12.7        -
  cp3         461.7    345.4   857.3  42.0      baseline      9.6      429
    +  output verified: 7/7 match oracle '1348958'

gate: BIG WARN (fix this): binary-trees: cp3 462 ms is 6.38x cpp (72 ms), tripwire 1.20x
gate: BIG WARN (fix this): binary-trees: cp3 462 ms is 9.41x rust (49 ms), tripwire 1.20x
gate: BIG WARN (fix this): binary-trees: cp3 462 ms is 5.74x go (80 ms), tripwire 1.00x
gate: BIG WARN (fix this): binary-trees: cp3 462 ms is 2.77x js (167 ms), tripwire 1.00x
gate: BIG WARN (fix this): binary-trees: cp3 462 ms is 1.59x python (290 ms), tripwire 1.00x
gate: BIG WARN (fix this): binary-trees: cp3 462 ms is 5.10x java (91 ms), tripwire 1.00x
```
<!-- test:binary-trees:end -->

<!-- test:map-churn:start -->
### map-churn
_Updated 2026-11-20T21:02:52 by `python benchmarks/runner/run_benchmark.py`._

```text
  * map-churn  expected = 942471769 | 100,000-key hash map, delete/reinsert/update churn | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%        vs cp3  RSS MiB  bin KiB
  -------------------------------------------------------------------------
  rust        17.42    14.26   30.86  169.9  1.50x faster      6.8      847
  go          21.96    18.86   25.37  207.1  1.19x faster      8.2     1756
  cpp         24.22    20.63   32.57   98.8  1.08x faster      9.5       24
  cp3         26.16    19.28   154.7  164.1      baseline     11.5      700
  python      71.24    66.97   74.73    7.9  2.72x slower     24.0        -
  js          80.89    75.04   92.22    8.3  3.09x slower     47.2        -
  java        109.4    99.81   125.6    7.6  4.18x slower     71.2        1
    +  output verified: 7/7 match oracle '942471769'

gate: WARN map-churn: cp3 26 ms is 1.08x cpp (24 ms), watch 1.05x
gate: BIG WARN (fix this): map-churn: cp3 26 ms is 1.50x rust (17 ms), tripwire 1.20x
gate: BIG WARN (fix this): map-churn: cp3 26 ms is 1.19x go (22 ms), tripwire 1.00x
```
<!-- test:map-churn:end -->

<!-- test:utf8-text:start -->
### utf8-text
_Updated 2026-11-20T21:03:44 by `python benchmarks/runner/run_benchmark.py`._

```text
  * utf8-text  expected = 78156718 | 417,792-byte UTF-8 text, 32 manual decode rounds | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%  vs cp3  RSS MiB  bin KiB
  -------------------------------------------------------------------
  rust        51.84    47.97   57.01   85.8       -      5.1      841
  go          53.77    49.75   74.42  126.1       -      6.6     1756
  cpp         57.96    53.25   63.26   44.3       -      5.1       24
  java        125.0    114.7   131.0    5.2       -     42.4        2
  js          199.6    190.7   215.6    4.6       -     41.0        -
  python     2196.9   2176.4  3380.6   41.1       -     12.7        -
  cp3             -        -       -      -       -        -        -
    ! cp3  not runnable yet: src/index.cp3:25:1: error: CP3411: type mismatch: native mode has no implicit numeric conversion from
           'usize' to 'number'
    +  output verified: 6/6 match oracle '78156718'
```
<!-- test:utf8-text:end -->

<!-- test:regex-scan:start -->
### regex-scan
_Updated 2026-11-20T21:04:03 by `python benchmarks/runner/run_benchmark.py`._

```text
  * regex-scan  expected = 735703090 | 240,000-byte text, global [0-9]+ scan, 8 rounds | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms   CV%  vs cp3  RSS MiB  bin KiB
  ------------------------------------------------------------------
  cpp         60.47    57.72   65.98  43.2       -      5.3      124
  js          77.81    72.27   84.65   9.8       -     42.5        -
  python      95.77    91.44   105.7   7.5       -     15.3        -
  go          99.89    93.42   116.6  74.0       -     12.3     2074
  java        126.4    103.8   139.4   8.6       -     55.1        1
  cp3             -        -       -     -       -        -        -
    ! cp3  not runnable yet: src/index.cp3:24:1: error: CP3411: type mismatch: native mode has no implicit numeric conversion from
           'usize' to 'number'
    +  output verified: 5/5 match oracle '735703090'
```
<!-- test:regex-scan:end -->

<!-- test:json-parse-large:start -->
### json-parse-large
_Updated 2026-11-20T21:04:25 by `python benchmarks/runner/run_benchmark.py`._

```text
  * json-parse-large  expected = 613781 | 204,472-byte JSON record, 20 parse rounds | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms   CV%        vs cp3  RSS MiB  bin KiB
  ------------------------------------------------------------------------
  cp3         52.96    50.17   280.3  98.7      baseline     10.5      770
  js          87.76    82.49   92.61   5.5  1.66x slower     52.1        -
  python      127.8    123.5   137.0   6.4  2.41x slower     16.6        -
  go          127.9    119.4   149.2  55.6  2.41x slower     14.9     2154
  java        186.2    173.4   201.5   5.2  3.52x slower    132.3        3
    +  output verified: 5/5 match oracle '613781'
```
<!-- test:json-parse-large:end -->

<!-- test:deep-recursion:start -->
### deep-recursion
_Updated 2026-11-20T21:04:40 by `python benchmarks/runner/run_benchmark.py`._

```text
  * deep-recursion  expected = 292249866 | 5,000-deep recursion, 200 rounds | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%        vs cp3  RSS MiB  bin KiB
  -------------------------------------------------------------------------
  rust        13.51    12.83   16.60  192.6  1.30x faster      4.3      839
  go          14.51    12.43   18.94  250.0  1.21x faster      4.1     1750
  cp3         17.54    11.71   129.7  165.7      baseline      6.2      414
  cpp         18.01    13.59   24.38  111.3  1.03x slower      4.3       22
  js          67.39    61.12   70.22    4.5  3.84x slower     38.5        -
  java        70.29    64.48   81.06    7.7  4.01x slower     38.9        1
  python      156.5    152.4   161.5    6.4  8.92x slower     11.7        -
    +  output verified: 7/7 match oracle '292249866'

gate: BIG WARN (fix this): deep-recursion: cp3 18 ms is 1.30x rust (14 ms), tripwire 1.20x
gate: BIG WARN (fix this): deep-recursion: cp3 18 ms is 1.21x go (15 ms), tripwire 1.00x
```
<!-- test:deep-recursion:end -->

<!-- test:exception-cost:start -->
### exception-cost
_Updated 2026-11-20T21:05:55 by `python benchmarks/runner/run_benchmark.py`._

```text
  * exception-cost  expected = 446742259 446742259 | 1,000,000 throw/catch vs sentinel-return iterations | median/best/p95 ms; ..
  lang    median ms  best ms  p95 ms   CV%        vs cp3  RSS MiB  bin KiB
  ------------------------------------------------------------------------
  java        301.6    256.8   471.2  25.4  3.84x faster    191.6        1
  python      402.1    391.5   420.0   2.5  2.88x faster     11.1        -
  cpp         607.0    601.2   615.1   4.2  1.91x faster      4.9       23
  cp3        1157.7   1151.2  1322.6   8.0      baseline      5.9      426
  js         1693.5   1505.5  2430.2  46.2  1.46x slower     40.5        -
    +  output verified: 5/5 match oracle '446742259 446742259'

gate: BIG WARN (fix this): exception-cost: cp3 1158 ms is 1.91x cpp (607 ms), tripwire 1.20x
gate: BIG WARN (fix this): exception-cost: cp3 1158 ms is 2.88x python (402 ms), tripwire 1.00x
gate: BIG WARN (fix this): exception-cost: cp3 1158 ms is 3.84x java (302 ms), tripwire 1.00x
```
<!-- test:exception-cost:end -->

<!-- test:file-big:start -->
### file-big
_Updated 2026-11-20T21:06:31 by `python benchmarks/runner/run_benchmark.py`._

```text
  * file-big  expected = 779913 | 8 MiB file, 8 write/read rounds | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms   CV%  vs cp3  RSS MiB  bin KiB
  ------------------------------------------------------------------
  js          196.9    191.1   209.8   3.5       -    111.3        -
  java        260.5    238.2   294.3   7.3       -    137.1        2
  cpp         309.6    258.6   377.4  12.3       -     21.2       33
  go          320.8    271.9   354.5  36.3       -     47.4     1891
  rust        336.2    261.2   417.3  20.1       -     20.8      842
  python      586.8    516.9   654.6   7.1       -     37.7        -
  cp3             -        -       -     -       -        -        -
    ! cp3  not runnable yet: src/index.cp3:27:1: error: CP3411: type mismatch: native mode has no implicit numeric conversion from
           'usize' to 'number'
    +  output verified: 6/6 match oracle '779913'
```
<!-- test:file-big:end -->

<!-- test:tree-walk:start -->
### tree-walk
_Updated 2026-11-20T21:06:44 by `python benchmarks/runner/run_benchmark.py`._

```text
  * tree-walk  expected = 16383
66134180 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%        vs cp3  RSS MiB  bin KiB
  -------------------------------------------------------------------------
  cpp         12.98    10.49   18.85  145.9  1.97x faster      4.7       71
  go          13.29     9.82   16.70  260.2  1.93x faster      6.2     1752
  rust        16.84     9.14   25.52  185.5  1.52x faster      4.9      841
  cp3         25.59    20.36   159.6  155.8      baseline      7.3      419
  python      66.05    62.71   71.35   12.0  2.58x slower     12.6        -
  js          72.56    67.97   82.33    7.3  2.84x slower     43.8        -
  java        88.37    75.28   98.61    9.7  3.45x slower     38.8        1
    +  output verified: 7/7 match oracle '16383\n66134180'

gate: BIG WARN (fix this): tree-walk: cp3 26 ms is 1.97x cpp (13 ms), tripwire 1.20x
gate: BIG WARN (fix this): tree-walk: cp3 26 ms is 1.52x rust (17 ms), tripwire 1.20x
gate: BIG WARN (fix this): tree-walk: cp3 26 ms is 1.93x go (13 ms), tripwire 1.00x
```
<!-- test:tree-walk:end -->

<!-- test:graph-bfs:start -->
### graph-bfs
_Updated 2026-11-20T21:07:18 by `python benchmarks/runner/run_benchmark.py`._

```text
  * graph-bfs  cross-check only (no oracle yet) | graph-bfs | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%        vs cp3  RSS MiB  bin KiB
  -------------------------------------------------------------------------
  go          28.26    25.20   37.75  185.4  2.70x faster     12.9     1751
  rust        36.09    32.05   39.02  118.3  2.11x faster     11.0      841
  cpp         42.27    38.74   51.65   54.8  1.80x faster     10.2       51
  cp3         76.17    68.44   153.3   72.7      baseline     16.9      424
  java        156.6    150.8   172.1    6.2  2.06x slower     73.4        1
  js          492.8    227.2   596.2   34.6  6.47x slower     86.2        -
  python      650.7    618.2  1364.9   38.0  8.54x slower     32.7        -
    +  output verified: 7/7 match across languages

gate: BIG WARN (fix this): graph-bfs: cp3 76 ms is 1.80x cpp (42 ms), tripwire 1.20x
gate: BIG WARN (fix this): graph-bfs: cp3 76 ms is 2.11x rust (36 ms), tripwire 1.20x
gate: BIG WARN (fix this): graph-bfs: cp3 76 ms is 2.70x go (28 ms), tripwire 1.00x
```
<!-- test:graph-bfs:end -->

<!-- test:strlist:start -->
### strlist
_Updated 2026-11-20T21:07:43 by `python benchmarks/runner/run_benchmark.py`._

```text
  * strlist  expected = 100000
92177148 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%  vs cp3  RSS MiB  bin KiB
  -------------------------------------------------------------------
  cpp         24.76    19.80   32.86  104.2       -      9.7       50
  rust        26.87    23.55   30.14  132.9       -      9.8      841
  go          28.52    26.06   34.57  186.4       -     15.9     1751
  java        127.0    103.1   137.7    8.5       -     53.9        1
  js          280.8    274.4   312.0    5.0       -     84.0        -
  python      805.8    777.5   827.7    2.0       -     18.9        -
  cp3             -        -       -      -       -        -        -
    ! cp3  not runnable yet: src/index.cp3:8:1: error: CP3411: type mismatch: native mode has no implicit numeric conversion from
           'usize' to 'number'
    +  output verified: 6/6 match oracle '100000\n92177148'
```
<!-- test:strlist:end -->

<!-- test:interp:start -->
### interp
_Updated 2026-11-20T21:07:51 by `python benchmarks/runner/run_benchmark.py`._

```text
  * interp  expected = 24
914237 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%  vs cp3  RSS MiB  bin KiB
  -------------------------------------------------------------------
  cpp         19.09    15.70   26.44  107.2       -      4.7       51
  python      51.52    50.13   59.54   18.2       -     11.1        -
  java        69.15    64.82   100.5   17.5       -     39.1        1
  js              -        -       -      -       -        -        -
  cp3             -        -       -      -       -        -        -
    x js  run failed: file:///C:/Users/Krishnesh/dev/cp3/benchmarks/cases/dsa-object/interp/js/main.mjs:3
    ! cp3  not runnable yet: src/index.cp3:8:1: error: CP3411: type mismatch: native mode has no implicit numeric conversion from
           'u64' to 'i64'
    +  output verified: 3/3 match oracle '24\n914237'
```
<!-- test:interp:end -->

<!-- test:blur:start -->
### blur
_Updated 2026-11-20T21:08:12 by `python benchmarks/runner/run_benchmark.py`._

```text
  * blur  expected = 256
7734030 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%         vs cp3  RSS MiB  bin KiB
  --------------------------------------------------------------------------
  cpp         14.01    10.21   20.71  133.5   1.51x faster      4.7       53
  go          14.11    10.49   15.85  247.8   1.50x faster      5.9     1750
  rust        17.02    14.08   18.42  182.6   1.24x faster      4.8      843
  cp3         21.11    19.80   163.0  163.7       baseline      6.5      421
  js          86.97    78.75   91.56    6.1   4.12x slower     40.8        -
  java        110.7    106.8   128.1    8.6   5.25x slower     39.1        1
  python      510.1    495.1   517.2    1.7  24.17x slower     12.2        -
    +  output verified: 7/7 match oracle '256\n7734030'

gate: BIG WARN (fix this): blur: cp3 21 ms is 1.51x cpp (14 ms), tripwire 1.20x
gate: BIG WARN (fix this): blur: cp3 21 ms is 1.24x rust (17 ms), tripwire 1.20x
gate: BIG WARN (fix this): blur: cp3 21 ms is 1.50x go (14 ms), tripwire 1.00x
```
<!-- test:blur:end -->

<!-- test:calc:start -->
### calc
_Updated 2026-11-20T21:08:25 by `python benchmarks/runner/run_benchmark.py`._

```text
  * calc  expected = 3750
1250
580458 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%  vs cp3  RSS MiB  bin KiB
  -------------------------------------------------------------------
  goose       14.85    12.85   23.24  130.3       -      4.3       61
  go          15.20    13.77   16.71  242.1       -      2.6     1754
  rust        20.54    20.20   22.13  159.6       -      4.8      843
  cpp         20.84    19.85   24.99   98.2       -      4.7       63
  python      81.83    79.30   85.20    8.2       -     11.4        -
  js          84.12    81.36   95.11    5.2       -     44.4        -
  java        93.58    91.57   96.47    3.7       -     41.9        2
  cp3             -        -       -      -       -        -        -
    ! cp3  not runnable yet: src/index.cp3:38:1: error: CP3411: type mismatch: native mode has no implicit numeric conversion from
           'usize' to 'number'
    +  output verified: 7/7 match oracle '3750\n1250\n580458'
```
<!-- test:calc:end -->

<!-- test:particles:start -->
### particles
_Updated 2026-11-20T21:08:42 by `python benchmarks/runner/run_benchmark.py`._

```text
  * particles  expected = 5000
28315536 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%  vs cp3  RSS MiB  bin KiB
  -------------------------------------------------------------------
  go          11.97     9.75   15.12  265.6       -      5.9     1751
  rust        13.01    10.27   14.68  208.6       -      5.2      840
  goose       14.84    13.67   18.72  123.4       -      4.4       61
  cpp         15.17    14.58   16.16  124.4       -      2.5       49
  js          82.52    74.76   86.64    5.2       -     40.9        -
  java        94.15    92.01   95.52    1.3       -     38.2        1
  python      464.9    437.0   486.0    5.7       -     12.0        -
  cp3             -        -       -      -       -        -        -
    ! cp3  not runnable yet: src/index.cp3:6:1: error: CP3401: type mismatch: cannot construct 'Float32Array' from 'usize'
           (expected a length, an array, a typed array or an ArrayBuffer)
    +  output verified: 7/7 match oracle '5000\n28315536'
```
<!-- test:particles:end -->

<!-- test:push:start -->
### push
_Updated 2026-11-20T21:09:10 by `python benchmarks/runner/run_benchmark.py`._

```text
  * push  expected = 1000000
15625
499758894813
750050 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%         vs cp3  RSS MiB  bin KiB
  --------------------------------------------------------------------------
  go          19.44    17.52   28.26  213.5   1.32x faster     22.8     1752
  cpp         21.40    18.43   24.59   91.7   1.20x faster     12.3       49
  rust        23.00    19.09   25.58  149.8   1.11x faster     21.3      840
  cp3         25.59    21.03   128.5  145.4       baseline     20.5      430
  java        108.1    105.2   111.2    3.0   4.23x slower     82.0        1
  js          392.2    360.7   401.5    4.5  15.33x slower    297.3        -
  python      718.4    705.3   732.4    1.4  28.08x slower    113.6        -
    +  output verified: 7/7 match oracle '1000000\n15625\n499758894813\n750050'

gate: WARN push: cp3 26 ms is 1.20x cpp (21 ms), watch 1.05x
gate: WARN push: cp3 26 ms is 1.11x rust (23 ms), watch 1.05x
gate: BIG WARN (fix this): push: cp3 26 ms is 1.32x go (19 ms), tripwire 1.00x
```
<!-- test:push:end -->

<!-- test:records:start -->
### records
_Updated 2026-11-20T21:09:24 by `python benchmarks/runner/run_benchmark.py`._

```text
  * records  expected = 100000
17463411840 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%  vs cp3  RSS MiB  bin KiB
  -------------------------------------------------------------------
  goose       15.80    14.47   21.01  121.2       -      7.4       61
  rust        15.83    14.80   20.89  178.6       -     11.8      841
  cpp         19.25    15.21   20.95  105.1       -      9.3       51
  go          21.75    19.60   23.70  207.7       -     11.5     1752
  java        90.10    82.50   95.80    5.1       -     45.4        2
  js          122.5    114.1   131.4    9.9       -     69.3        -
  python      231.3    220.6   246.6    5.1       -     26.9        -
  cp3             -        -       -      -       -        -        -
    ! cp3  not runnable yet: src/index.cp3:21:1: error: CP3411: type mismatch: cannot mix on 'u64' and 'usize': native mode has no
           implicit numeric conversions
    +  output verified: 7/7 match oracle '100000\n17463411840'
```
<!-- test:records:end -->

<!-- test:scene:start -->
### scene
_Updated 2026-11-20T21:09:33 by `python benchmarks/runner/run_benchmark.py`._

```text
  * scene  expected = 23
4747 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%  vs cp3  RSS MiB  bin KiB
  -------------------------------------------------------------------
  rust        13.05     9.90   14.41  207.2       -      4.8      842
  goose       13.64     8.25   14.14  103.8       -      3.1       60
  go          13.89     8.85   17.93  246.6       -      5.4     1752
  cpp         14.87    13.92   16.32  120.1       -      3.6       54
  python      35.55    32.55   39.76   17.9       -     11.2        -
  js          64.64    58.15   81.50   12.3       -     35.6        -
  java        72.92    64.95   78.33    5.4       -     39.1        2
  cp3             -        -       -      -       -        -        -
    ! cp3  not runnable yet: src/index.cp3:19:1: error: CP3411: type mismatch: cannot mix on 'u64' and 'usize': native mode has no
           implicit numeric conversions
    +  output verified: 7/7 match oracle '23\n4747'
```
<!-- test:scene:end -->

<!-- test:sexp:start -->
### sexp
_Updated 2026-11-20T21:09:43 by `python benchmarks/runner/run_benchmark.py`._

```text
  * sexp  cross-check only (no oracle yet) | sexp | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%  vs cp3  RSS MiB  bin KiB
  -------------------------------------------------------------------
  rust        13.70     9.53   14.59  204.7       -      4.7      841
  cpp         14.90    12.18   16.90  119.2       -      3.4       56
  go          14.93    12.40   18.69  242.2       -      5.7     1754
  js          79.45    74.24   83.44    6.5       -     44.1        -
  java        84.69    68.86   100.1   13.0       -     40.0        1
  python      97.01    94.18   100.6    5.0       -     11.8        -
  cp3             -        -       -      -       -        -        -
    ! cp3  not runnable yet: src/index.cp3:11:1: error: CP3411: type mismatch: native mode has no implicit numeric conversion from
           'u64' to 'number'
    x  rust output '122590\n6764934848165057546'; expected '56938\n13287444230854067034'
```
<!-- test:sexp:end -->

<!-- test:respond:start -->
### respond
_Updated 2026-11-20T21:10:20 by `python benchmarks/runner/run_benchmark.py`._

```text
  * respond  expected = 578079
3348416444655930007 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%  vs cp3  RSS MiB  bin KiB
  -------------------------------------------------------------------
  goose       15.18    11.12   27.34  123.9       -      4.7       60
  cpp         16.46    11.97   19.20  123.0       -      6.0       53
  rust        16.54    11.95   17.50  189.9       -      5.9      842
  go          17.15    13.43   21.77  255.4       -     10.3     1756
  java        109.8    86.65   123.0    9.8       -     44.1        2
  js          126.0    119.4   135.4    3.7       -     60.1        -
  python     2088.2    955.8  2273.2   33.6       -     13.5        -
  cp3             -        -       -      -       -        -        -
    ! cp3  not runnable yet: src/index.cp3:49:1: error: CP3411: type mismatch: native mode has no implicit numeric conversion from
           'number' to 'u8'
    +  output verified: 7/7 match oracle '578079\n3348416444655930007'
```
<!-- test:respond:end -->

<!-- test:sum-array:start -->
### sum-array
_Updated 2026-11-20T21:11:37 by `python benchmarks/runner/run_benchmark.py`._

```text
  * sum-array  expected = 4000000
15987891712 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%         vs cp3  RSS MiB  bin KiB
  --------------------------------------------------------------------------
  rust        29.92    27.51   42.91  132.0   2.15x faster     19.9      841
  cpp         33.15    27.62   40.69   55.7   1.94x faster     19.5       49
  go          39.84    33.76   55.51  156.1   1.62x faster     22.3     1750
  cp3         64.46    54.97   224.0   95.2       baseline     38.5      420
  java        112.7    106.0   124.1    6.0   1.75x slower     55.1        1
  js          655.8    624.3   661.9    2.1  10.17x slower     56.0        -
  python     3101.2   3003.3  4854.1   42.3  48.11x slower    159.4        -
    +  output verified: 7/7 match oracle '4000000\n15987891712'

gate: BIG WARN (fix this): sum-array: cp3 64 ms is 1.94x cpp (33 ms), tripwire 1.20x
gate: BIG WARN (fix this): sum-array: cp3 64 ms is 2.15x rust (30 ms), tripwire 1.20x
gate: BIG WARN (fix this): sum-array: cp3 64 ms is 1.62x go (40 ms), tripwire 1.00x
```
<!-- test:sum-array:end -->
<!-- latest-by-test:end -->

## Latest full run

<!-- latest-full-run:start -->
_Generated by `python benchmarks/runner/run_suite.py` on 2026-11-20T21:11:37._

```text
BENCHMARK SUITE  2026-11-20T19:14:25 | 15 runs/test
  machine  Intel64 Family 6 Model 154 Stepping 3, Genu.. | 20 logical CPUs
  os      Windows-11-10.0.26200-SP0 | Python 3.14.5
  +g++ g++ (MinGW-W64 x86_64-ucrt.. | +rustc rustc 1.95.0 (59807616e 20.. | +cargo cargo 1.95.0 (f2d3ce0bd 20..
  +go go version go1.26.4 window.. | +node v24.15.0 | +python Python 3.14.5
  +java openjdk version "21.0.11" .. | +javac javac 21.0.11 | +cmake cmake version 3.29.2
  +cp3c cp3c 0.2.6 | +dotnet 8.0.427 | +goose usage: goose <command> fil..
  method  median headline; best/p95/CV retained; HTTP uses keep-alive
  > health-server: cpp x1 ...
  > health-server: rust x1 ...
  > health-server: go x1 ...
  > health-server: js x1 ...
  > health-server: js-fastify x1 ...
  > health-server: python x1 ...
  > health-server: java x1 ...
  > health-server: dotnet x1 ...
  > health-server: cp3 x1 ...
  > health-server: goose x1 ...

  * health-server  median boot/req/s; pooled latency p50/p95; CV = run-to-run variation %
  lang        ok/run  boot ms  p50 ms  p95 ms   req/s  RPS CV%  errors  vs cp3  RSS MiB  bin KiB
  ----------------------------------------------------------------------------------------------
  rust           1/1    520.9    0.11    0.23  11,215        -       0       -      9.0     2154
  cpp            1/1     58.2    0.22    0.49   8,796        -       0       -      6.4       65
  dotnet         1/1    573.4    0.26    0.53   8,078        -       0       -    238.4        8
  go             1/1    529.7    0.15    0.48   7,437        -       0       -     70.4    15630
  python         1/1    517.7    0.21    0.41   6,713        -       0       -     23.8        -
  js-fastify     1/1   2081.6    0.17    0.28   6,243        -       0       -     68.1        -
  js             1/1   5202.1    0.34    0.94   4,009        -       0       -     63.6        -
  java           0/1        -       -       -  no run        -       0       -        -        -
  cp3            0/1        -       -       -  no run        -       0       -        -        -
  goose          0/1        -       -       -  no run        -       0       -        -        -
    ! cp3  not runnable yet: src/index.cp3:20:1: warning: CP3521: parseTo with a non-literal string argument outside a try block
           can throw SyntaxError/RangeError at runtime
  > health-server-multi: cpp x1 ...
  > health-server-multi: rust x1 ...
  > health-server-multi: go x1 ...
  > health-server-multi: js x1 ...
  > health-server-multi: js-fastify x1 ...
  > health-server-multi: python x1 ...
  > health-server-multi: java x1 ...
  > health-server-multi: dotnet x1 ...
  > health-server-multi: cp3 x1 ...
  > health-server-multi: goose x1 ...

  * health-server-multi  median boot/req/s; pooled latency p50/p95; CV = run-to-run variation %
  lang        ok/run  boot ms  p50 ms  p95 ms   req/s  RPS CV%  errors  vs cp3  RSS MiB  bin KiB
  ----------------------------------------------------------------------------------------------
  js-fastify     1/1   1553.3    0.16    0.35  67,244        -       0       -     54.6        -
  python         1/1    512.2    0.20    0.50  62,500        -       0       -     22.6        -
  cpp            1/1    508.3    0.09    0.45  56,242        -      12       -      6.5       66
  rust           1/1    521.9    0.13    0.50  56,134        -       0       -     10.4     2154
  go             1/1    542.8    0.35    0.52  50,821        -       0       -     74.1    15630
  dotnet         1/1    561.3    0.22    0.33  26,734        -       0       -    350.4        9
  js             1/1   1564.1    0.26    0.45  25,568        -       0       -     50.4        -
  java           0/1        -       -       -  no run        -       0       -        -        -
  cp3            0/1        -       -       -  no run        -       0       -        -        -
  goose          0/1        -       -       -  no run        -       0       -        -        -
    ! cp3  not runnable yet: src/index.cp3:21:1: warning: CP3521: parseTo with a non-literal string argument outside a try block
           can throw SyntaxError/RangeError at runtime
  > compute-single: cpp x15 ...
  > compute-single: rust x15 ...
  > compute-single: go x15 ...
  > compute-single: js x15 ...
  > compute-single: python x15 ...
  > compute-single: java x15 ...
  > compute-single: cp3 x15 ...
  - omit  compute-single: goose: goose entry not authored for this task yet

  * compute-single  expected = 131434424 (total Collatz steps for 1..1,000,000) | median/best/p95 ms; CV = variation %
  lang    median ms  best ms   p95 ms   CV%         vs cp3  RSS MiB  bin KiB
  --------------------------------------------------------------------------
  rust        189.9    187.3    200.0  30.5   2.40x faster      4.7      839
  cpp         267.3    260.7    273.6  10.4   1.71x faster      4.7       22
  go          284.2    280.5    290.0  33.2   1.61x faster      6.1     1750
  java        365.2    358.3    776.5  40.7   1.25x faster     39.3        1
  cp3         456.3    451.4    619.2  19.8       baseline      5.9      414
  js         1560.5   1544.9   1574.2   0.8   3.42x slower     38.5        -
  python    27613.2  26710.5  28193.0   6.1  60.52x slower     11.0        -
    +  output verified: 7/7 match oracle '131434424'
  > compute-single-int: cpp x15 ...
  > compute-single-int: rust x15 ...
  > compute-single-int: go x15 ...
  > compute-single-int: js x15 ...
  > compute-single-int: python x15 ...
  > compute-single-int: java x15 ...
  > compute-single-int: cp3 x15 ...
  - omit  compute-single-int: goose: goose entry not authored for this task yet

  * compute-single-int  expected = 131434424 (total Collatz steps for 1..1,000,000) | median/best/p95 ms; CV = variation %
  lang    median ms  best ms   p95 ms   CV%         vs cp3  RSS MiB  bin KiB
  --------------------------------------------------------------------------
  rust        186.9    184.6    191.8  31.5   2.44x faster      4.7      839
  cpp         263.5    257.6    266.3  10.2   1.73x faster      4.7       22
  go          280.6    276.8    296.9  33.2   1.62x faster      6.1     1750
  cp3         455.2    449.5    620.9  18.5       baseline      5.9      414
  java        763.9    371.0    779.5  34.2   1.68x slower     39.3        1
  js         1530.3   1518.9   1542.6   0.7   3.36x slower     38.6        -
  python    28044.9  27007.2  28486.5   2.4  61.61x slower     11.0        -
    +  output verified: 7/7 match oracle '131434424'
  > compute-multi: cpp x15 ...
  > compute-multi: rust x15 ...
  > compute-multi: go x15 ...
  > compute-multi: js x15 ...
  > compute-multi: python x15 ...
  > compute-multi: java x15 ...
  > compute-multi: cp3 x15 ...
  - omit  compute-multi: goose: goose entry not authored for this task yet

  * compute-multi  expected = 131434424 (same total split across all cores) | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%         vs cp3  RSS MiB  bin KiB
  --------------------------------------------------------------------------
  rust        34.81    29.79   43.93  115.7  18.88x faster      4.9      849
  go          47.92    40.58   61.63  124.0  13.71x faster      7.1     1759
  cpp         48.48    41.82   55.69   51.0  13.55x faster      5.0       24
  java        135.0    120.0   168.0   11.4   4.87x faster     41.8        1
  js          334.7    308.2   345.6    6.0   1.96x faster    286.1        -
  cp3         657.2    454.4   995.5   33.3       baseline      6.1      696
  python     1478.4   1427.9  1569.3    4.3   2.25x slower     19.9        -
    +  output verified: 7/7 match oracle '131434424'
  > hello-world: cpp x15 ...
  > hello-world: rust x15 ...
  > hello-world: go x15 ...
  > hello-world: js x15 ...
  > hello-world: python x15 ...
  > hello-world: java x15 ...
  > hello-world: cp3 x15 ...
  - omit  hello-world: goose: goose entry not authored for this task yet

  * hello-world  expected = Hello, world! | spawn -> exit wall time; 15 runs | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%        vs cp3  RSS MiB  bin KiB
  -------------------------------------------------------------------------
  rust        15.47    11.47   21.84  197.1  1.21x faster      4.7      839
  cp3         18.66    13.01   100.3  179.4      baseline      5.9      410
  cpp         19.36    10.74   22.47  107.8  1.04x slower      5.1       22
  go          19.73    11.45   22.46  227.0  1.06x slower      5.8     1750
  python      33.02    31.30   37.73   24.7  1.77x slower     11.0        -
  js          62.35    54.54   76.94   12.7  3.34x slower     35.4        -
  java        66.38    60.76   80.98    9.6  3.56x slower     39.0        0
    +  output verified: 7/7 match oracle 'Hello, world!'
  > dev-reload: cpp x15 ...
  > dev-reload: rust x15 ...
  > dev-reload: go x15 ...
  > dev-reload: js x15 ...
  > dev-reload: python x15 ...
  > dev-reload: java x15 ...
  > dev-reload: cp3 x15 ...
  - omit  dev-reload: goose: goose entry not authored for this task yet

  * dev-reload  expected = Hello, world! | one edit -> build -> rerun cycle; median/best/p95 across 15 alternating edits | medi..
  lang    median ms  best ms  p95 ms    CV%         vs cp3  RSS MiB  bin KiB
  --------------------------------------------------------------------------
  python      36.34    32.89   45.20   15.2  37.24x faster        -        -
  js          61.11    56.10   67.11   12.9  22.14x faster        -        -
  java        565.4    514.0   611.2    7.8   2.39x faster        -        -
  cpp         733.1    693.3   763.6    3.6   1.85x faster        -        -
  rust        928.2    700.3  1021.4   25.5   1.46x faster        -        -
  cp3        1353.0   1282.9  1452.9   38.7       baseline        -        -
  go         1867.6   1800.1  1986.6  215.7   1.38x slower        -        -
    +  output verified: 7/7 match oracle 'Hello, world!'
  > giant-repo-dev-reload: cpp x15 ...
  > giant-repo-dev-reload: rust x15 ...
  > giant-repo-dev-reload: go x15 ...
  > giant-repo-dev-reload: js x15 ...
  > giant-repo-dev-reload: python x15 ...
  > giant-repo-dev-reload: java x15 ...
  > giant-repo-dev-reload: cp3 x15 ...
  - omit  giant-repo-dev-reload: goose: goose entry not authored for this task yet

  * giant-repo-dev-reload  expected = Hello, world! | one edit -> build -> rerun cycle; median/best/p95 across 15 alternating e..
  lang    median ms  best ms  p95 ms    CV%        vs cp3  RSS MiB  bin KiB
  -------------------------------------------------------------------------
  python      260.8    229.7   337.0   16.4  8.39x faster        -        -
  js          344.0    328.7   368.0    4.6  6.36x faster        -        -
  cpp         792.4    759.0   818.3  119.0  2.76x faster        -        -
  rust        853.4    823.2   917.1  112.4  2.56x faster        -        -
  java       1675.5   1551.1  2725.9   29.4  1.31x faster        -        -
  go         1897.6   1785.2  2078.3   45.7  1.15x faster        -        -
  cp3        2186.9   1978.1  4384.4  176.6      baseline        -        -
    +  output verified: 7/7 match oracle 'Hello, world!'
  > string-churn: cpp x15 ...
  > string-churn: rust x15 ...
  > string-churn: go x15 ...
  > string-churn: js x15 ...
  > string-churn: python x15 ...
  > string-churn: java x15 ...
  > string-churn: cp3 x15 ...
  - omit  string-churn: goose: goose entry not authored for this task yet

  * string-churn  expected = 852167 | scale: default (50000 iterations) | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms   CV%  vs cp3  RSS MiB  bin KiB
  ------------------------------------------------------------------
  rust        371.0    366.5   380.4  16.1       -      5.0      842
  cpp        1684.3   1665.5  2393.9  44.1       -      5.1       26
  python     1859.3   1825.2  1895.1   1.4       -     11.2        -
  js         2583.3   2539.0  3065.9  55.9       -     46.6        -
  java       2731.1   2605.4  2796.4   2.3       -    553.2        2
  go         4581.5   3651.2  5148.5  12.6       -     80.7     1765
  cp3             -        -       -     -       -        -        -
    ! cp3  not runnable yet: src/index.cp3:39:1: error: CP3411: type mismatch: native mode has no implicit numeric conversion from
           'usize' to 'number'
    +  output verified: 6/6 match oracle '852167'
  - omit  sha256-churn: cpp: no SHA-256 in the C++ standard library; vendoring a hash implementation compares dependencies
  - omit  sha256-churn: rust: no SHA-256 in Rust std without a crate; adding sha2 compares dependencies
  > sha256-churn: go x15 ...
  > sha256-churn: js x15 ...
  > sha256-churn: python x15 ...
  > sha256-churn: java x15 ...
  > sha256-churn: cp3 x15 ...
  - omit  sha256-churn: goose: goose entry not authored for this task yet

  * sha256-churn  expected = 218229 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%  vs cp3  RSS MiB  bin KiB
  -------------------------------------------------------------------
  go          62.74    55.98   75.42  117.4       -      6.0     1922
  python      117.7    95.71   138.7   14.6       -     13.4        -
  js          130.4    111.4   146.3    9.1       -     42.1        -
  java        354.9    170.6   369.4   18.9       -     50.0        1
  cp3             -        -       -      -       -        -        -
    ! cp3  not runnable yet: src/index.cp3:29:1: error: CP3411: type mismatch: native mode has no implicit numeric conversion from
           'usize' to 'number'
    +  output verified: 4/4 match oracle '218229'
  > buffer-copy: cpp x15 ...
  > buffer-copy: rust x15 ...
  > buffer-copy: go x15 ...
  > buffer-copy: js x15 ...
  > buffer-copy: python x15 ...
  > buffer-copy: java x15 ...
  > buffer-copy: cp3 x15 ...
  - omit  buffer-copy: goose: goose entry not authored for this task yet

  * buffer-copy  expected = 688024 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%  vs cp3  RSS MiB  bin KiB
  -------------------------------------------------------------------
  cpp         21.36    14.94   123.2   86.8       -      4.8       24
  rust        24.08    22.24   35.04  143.8       -      4.8      841
  python      64.20    60.94   91.62   15.7       -     11.7        -
  go          73.19    58.13   80.44  125.0       -     54.7     1752
  java        156.3    117.1   171.4   14.9       -    264.6        1
  js          244.0    225.4   262.2    5.7       -    116.0        -
  cp3             -        -       -      -       -        -        -
    ! cp3  not runnable yet: src/index.cp3:33:1: error: CP3411: type mismatch: native mode has no implicit numeric conversion from
           'usize' to 'number'
    +  output verified: 6/6 match oracle '688024'
  > typed-array-sum: cpp x15 ...
  > typed-array-sum: rust x15 ...
  > typed-array-sum: go x15 ...
  > typed-array-sum: js x15 ...
  > typed-array-sum: python x15 ...
  > typed-array-sum: java x15 ...
  > typed-array-sum: cp3 x15 ...
  - omit  typed-array-sum: goose: goose entry not authored for this task yet

  * typed-array-sum  expected = 135618465 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%  vs cp3  RSS MiB  bin KiB
  -------------------------------------------------------------------
  cpp         29.62    25.50   35.14   75.7       -     13.3       24
  rust        37.16    33.33   49.94  102.2       -     13.3      843
  go          42.11    35.07   48.93  148.0       -     15.7     1750
  js          100.3    93.06   123.5   12.0       -     49.3        -
  java        114.1    104.7   132.3   13.5       -     48.6        1
  python     1473.9   1453.9  1495.8    1.1       -     20.2        -
  cp3             -        -       -      -       -        -        -
    ! cp3  not runnable yet: src/index.cp3:29:1: error: CP3401: type mismatch: cannot construct 'Float64Array' from 'usize'
           (expected a length, an array, a typed array or an ArrayBuffer)
    +  output verified: 6/6 match oracle '135618465'
  > math-kernel: cpp x15 ...
  > math-kernel: rust x15 ...
  > math-kernel: go x15 ...
  > math-kernel: js x15 ...
  > math-kernel: python x15 ...
  > math-kernel: java x15 ...
  > math-kernel: cp3 x15 ...
  - omit  math-kernel: goose: goose entry not authored for this task yet

  * math-kernel  expected = 177047762 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%         vs cp3  RSS MiB  bin KiB
  --------------------------------------------------------------------------
  cpp         39.81    36.69   46.01   62.6   1.26x faster      4.7       23
  rust        48.00    44.98   52.69   97.5   1.04x faster      4.7      840
  cp3         50.09    45.28   111.4  110.1       baseline      5.4      430
  go          119.6    109.9   125.8   75.0   2.39x slower      6.0     1762
  js          156.2    138.9   166.2    6.3   3.12x slower     40.2        -
  java        169.8    151.2   185.6    8.3   3.39x slower     39.3        1
  python     3259.2   3102.4  5300.0   46.3  65.07x slower     11.2        -
    +  output verified: 7/7 match oracle '177047762'
  > word-frequency: cpp x15 ...
  > word-frequency: rust x15 ...
  > word-frequency: go x15 ...
  > word-frequency: js x15 ...
  > word-frequency: python x15 ...
  > word-frequency: java x15 ...
  > word-frequency: cp3 x15 ...
  - omit  word-frequency: goose: goose entry not authored for this task yet

  * word-frequency  expected = 37425343 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%        vs cp3  RSS MiB  bin KiB
  -------------------------------------------------------------------------
  go          49.11    43.12   51.93  137.8  2.10x faster      6.1     1762
  cpp         67.04    65.65   71.63   38.9  1.54x faster      4.8       26
  rust        67.73    64.43   71.37   73.2  1.52x faster      4.8      847
  cp3         103.2    98.99   108.9   43.5      baseline      6.4      713
  java        144.1    141.7   149.5    2.7  1.40x slower     72.9        1
  js          233.8    223.1   244.0    3.2  2.26x slower     38.8        -
  python      661.8    649.6   682.3    1.6  6.41x slower     11.1        -
    +  output verified: 7/7 match oracle '37425343'
  > object-churn: cpp x15 ...
  > object-churn: rust x15 ...
  > object-churn: go x15 ...
  > object-churn: js x15 ...
  > object-churn: python x15 ...
  > object-churn: java x15 ...
  > object-churn: cp3 x15 ...
  - omit  object-churn: goose: goose entry not authored for this task yet

  * object-churn  expected = 90641269 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms   CV%         vs cp3  RSS MiB  bin KiB
  -------------------------------------------------------------------------
  go          69.20    65.47   79.35  98.7  13.40x faster     46.5     1751
  rust        150.8    146.7   158.0  13.9   6.15x faster     62.5      841
  java        193.1    166.4   252.6  18.2   4.80x faster    126.6        1
  cpp         357.4    351.6   375.7   8.4   2.59x faster     62.5       23
  js          424.9    404.5   447.9   3.1   2.18x faster    303.9        -
  cp3         927.3    898.4  1247.5  27.9       baseline    196.9      422
  python     1800.5   1737.8  1866.4   2.8   1.94x slower    233.9        -
    +  output verified: 7/7 match oracle '90641269'
  > array-growth: cpp x15 ...
  > array-growth: rust x15 ...
  > array-growth: go x15 ...
  > array-growth: js x15 ...
  > array-growth: python x15 ...
  > array-growth: java x15 ...
  > array-growth: cp3 x15 ...
  - omit  array-growth: goose: goose entry not authored for this task yet

  * array-growth  expected = 200000010000000 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms   CV%         vs cp3  RSS MiB  bin KiB
  -------------------------------------------------------------------------
  cp3         81.51    76.30   224.9  71.0       baseline    158.1      416
  cpp         130.8    122.3   153.0  22.6   1.60x slower    261.2       23
  rust        149.3    142.3   173.7  39.6   1.83x slower    261.7      840
  go          231.1    205.0   280.1  34.4   2.84x slower    654.3     1750
  java        242.7    232.6   261.0   4.3   2.98x slower    554.9        1
  js          346.4    341.2   352.2   1.2   4.25x slower    363.6        -
  python     1797.8   1766.3  1841.6   1.1  22.05x slower    831.7        -
    +  output verified: 7/7 match oracle '200000010000000'
  > closure-capture: cpp x15 ...
  > closure-capture: rust x15 ...
  > closure-capture: go x15 ...
  > closure-capture: js x15 ...
  > closure-capture: python x15 ...
  > closure-capture: java x15 ...
  > closure-capture: cp3 x15 ...
  - omit  closure-capture: goose: goose entry not authored for this task yet

  * closure-capture  expected = 16666688333331 998521500000 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%  vs cp3  RSS MiB  bin KiB
  -------------------------------------------------------------------
  rust        20.86    18.66   25.82  162.5       -      4.8      840
  go          25.16    20.50   30.00  200.1       -      6.2     1752
  cpp         85.65    82.23   91.50   21.2       -    182.9       24
  java        142.5    139.9   156.6    4.9       -     78.7        2
  js          798.3    781.8   814.2    1.9       -    293.3        -
  python     1463.2   1453.4  1539.3    3.4       -     11.5        -
  cp3             -        -       -      -       -        -        -
    ! cp3  not runnable yet: src/index.cp3:47:1: error: CP3411: type mismatch: native mode has no implicit numeric conversion from
           'usize' to 'i64'
    +  output verified: 6/6 match oracle '16666688333331 998521500000'
  > interface-dispatch: cpp x15 ...
  > interface-dispatch: rust x15 ...
  > interface-dispatch: go x15 ...
  > interface-dispatch: js x15 ...
  > interface-dispatch: python x15 ...
  > interface-dispatch: java x15 ...
  > interface-dispatch: cp3 x15 ...
  - omit  interface-dispatch: goose: goose entry not authored for this task yet

  * interface-dispatch  expected = 37999986 66000000 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%         vs cp3  RSS MiB  bin KiB
  --------------------------------------------------------------------------
  go          57.57    51.56   62.52  120.5  12.58x faster     63.8     1754
  rust        133.8    126.8   153.1   38.9   5.41x faster     91.2      841
  cpp         155.2    149.8   162.1   18.2   4.67x faster    111.6       25
  java        190.3    179.7   208.3    5.4   3.80x faster    154.6        2
  js          555.2    524.7   575.3    3.0   1.30x faster    388.8        -
  cp3         724.1    718.6   858.4    9.4       baseline    327.4      428
  python     1555.5   1528.4  1609.0    1.7   2.15x slower    236.8        -
    +  output verified: 7/7 match oracle '37999986 66000000'
  > generics-mono: cpp x15 ...
  > generics-mono: rust x15 ...
  > generics-mono: go x15 ...
  > generics-mono: js x15 ...
  > generics-mono: python x15 ...
  > generics-mono: java x15 ...
  > generics-mono: cp3 x15 ...
  - omit  generics-mono: goose: goose entry not authored for this task yet

  * generics-mono  expected = 998986007 998986007 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%         vs cp3  RSS MiB  bin KiB
  --------------------------------------------------------------------------
  rust        28.42    27.06   36.36  129.7  13.07x faster      4.7      839
  cpp         28.76    26.49   31.90   65.9  12.91x faster      4.7       22
  go          32.42    26.11   38.51  181.0  11.45x faster      6.1     1750
  js          90.48    82.50   115.4   11.7   4.10x faster     40.5        -
  java        110.6    101.9   132.9   10.5   3.36x faster     54.0        2
  cp3         371.3    366.0   520.2   22.7       baseline      5.6      424
  python      624.8    620.0   632.2    1.1   1.68x slower     11.2        -
    +  output verified: 7/7 match oracle '998986007 998986007'
  - omit  json-roundtrip: cpp: no JSON in the C++ standard library; a dependency-free file would vendor a parser
  - omit  json-roundtrip: rust: no JSON in Rust std without a crate; adding serde_json compares dependencies
  > json-roundtrip: go x15 ...
  > json-roundtrip: js x15 ...
  > json-roundtrip: python x15 ...
  > json-roundtrip: java x15 ...
  > json-roundtrip: cp3 x15 ...
  - omit  json-roundtrip: goose: goose entry not authored for this task yet

  * json-roundtrip  expected = 664346 | 20,000 parse+stringify round trips of one 310-byte record | median/best/p95 ms; CV = va..
  lang    median ms  best ms  p95 ms   CV%        vs cp3  RSS MiB  bin KiB
  ------------------------------------------------------------------------
  js          111.7    105.1   119.1   4.2  1.02x faster     40.8        -
  cp3         113.9    111.5   324.7  52.9      baseline      5.6      792
  go          150.3    146.5   162.1  65.2  1.32x slower     14.3     2154
  java        220.8    217.2   237.2   3.7  1.94x slower    153.5        4
  python      277.2    270.5   282.5   2.7  2.43x slower     12.6        -
    +  output verified: 5/5 match oracle '664346'
  - omit  async-fanout: cpp: no timers or event loop in the C++ standard library; a file would hand-roll both
  - omit  async-fanout: rust: no timers or executor in Rust std; adding tokio/async-std compares dependencies
  > async-fanout: go x15 ...
  > async-fanout: js x15 ...
  > async-fanout: python x15 ...
  > async-fanout: java x15 ...
  > async-fanout: cp3 x15 ...
  - omit  async-fanout: goose: goose entry not authored for this task yet

  * async-fanout  expected = 99898 | 10,000-timer fan-out joined at once, then 10,000 chained awaits | median/best/p95 ms; CV =..
  lang    median ms  best ms  p95 ms    CV%         vs cp3  RSS MiB  bin KiB
  --------------------------------------------------------------------------
  go          18.41    15.48   25.53  228.1   1.09x faster     10.8     1760
  cp3         20.09    17.50   176.6  175.3       baseline      9.7      814
  js          79.45    75.22   86.77    5.5   3.96x slower     51.3        -
  java        204.4    187.8   217.9    5.0  10.17x slower     99.6        3
  python      249.9    245.6   258.0   51.0  12.44x slower     35.5        -
    +  output verified: 5/5 match oracle '99898'
  > env-injection: cpp x15 ...
  > env-injection: rust x15 ...
  > env-injection: go x15 ...
  > env-injection: js x15 ...
  > env-injection: python x15 ...
  > env-injection: java x15 ...
  > env-injection: cp3 x15 ...
  - omit  env-injection: goose: goose entry not authored for this task yet

  * env-injection  expected = 133644 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%        vs cp3  RSS MiB  bin KiB
  -------------------------------------------------------------------------
  cp3         93.87    87.76  1210.9  172.1      baseline      7.3      718
  java        123.0    116.1   138.3    5.6  1.31x slower     61.9        1
  rust        138.8    132.4   140.9   35.1  1.48x slower      4.8      840
  cpp         155.3    151.3   164.0   15.7  1.65x slower      4.7       23
  go          165.7    161.5   171.5   47.1  1.77x slower     12.5     1755
  js          333.1    326.0   339.3    1.3  3.55x slower     40.5        -
  python      375.3    370.7   381.7    2.3  4.00x slower     11.1        -
    +  output verified: 7/7 match oracle '133644'
  > file-roundtrip: cpp x15 ...
  > file-roundtrip: rust x15 ...
  > file-roundtrip: go x15 ...
  > file-roundtrip: js x15 ...
  > file-roundtrip: python x15 ...
  > file-roundtrip: java x15 ...
  > file-roundtrip: cp3 x15 ...
  - omit  file-roundtrip: goose: goose entry not authored for this task yet

  * file-roundtrip  expected = 698140 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms   CV%  vs cp3  RSS MiB  bin KiB
  ------------------------------------------------------------------
  java        211.4    201.3   223.9   3.3       -     43.7        2
  rust        326.6    206.9   551.2  61.4       -      5.1      842
  js          359.2    331.5   386.2   5.3       -     40.9        -
  python      425.0    380.8   469.4   7.7       -     13.9        -
  go          529.8    318.7  1269.4  55.1       -     10.5     1900
  cpp        1276.8   1162.4  1406.7   9.5       -      5.8       35
  cp3             -        -       -     -       -        -        -
    x cpp  run failed: [runner] command timed out after 900s and was killed
    ! cp3  not runnable yet: src/index.cp3:35:1: error: CP3414: the type 'number' is not available in native mode; use 'f64'
    +  output verified: 6/6 match oracle '698140'
  > path-join: cpp x15 ...
  > path-join: rust x15 ...
  > path-join: go x15 ...
  > path-join: js x15 ...
  > path-join: python x15 ...
  > path-join: java x15 ...
  > path-join: cp3 x15 ...
  - omit  path-join: goose: goose entry not authored for this task yet

  * path-join  expected = 425577 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms   CV%        vs cp3  RSS MiB  bin KiB
  ------------------------------------------------------------------------
  go          77.22    69.19   87.21  81.4  3.53x faster     11.9     1768
  rust        216.2    203.0   297.8  26.0  1.26x faster      4.7      841
  cp3         272.9    264.7   418.6  29.9      baseline      5.5      436
  java        327.4    317.7   337.7   2.1  1.20x slower    152.1        1
  js          409.0    403.2   429.8   2.4  1.50x slower     42.1        -
  cpp         554.7    543.7   563.5   5.6  2.03x slower      5.0       33
  python      776.1    770.0   803.9   1.9  2.84x slower     11.0        -
    +  output verified: 7/7 match oracle '425577'
  > date-format: cpp x15 ...
  - omit  date-format: rust: no timezone-aware date formatting in Rust std without a crate; adding chrono compares dependencies
  > date-format: go x15 ...
  > date-format: js x15 ...
  > date-format: python x15 ...
  > date-format: java x15 ...
  > date-format: cp3 x15 ...
  - omit  date-format: goose: goose entry not authored for this task yet

  * date-format  expected = 796897 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%  vs cp3  RSS MiB  bin KiB
  -------------------------------------------------------------------
  cpp         28.95    24.15   39.77   76.5       -      4.8       51
  go          32.10    30.36   38.99  174.4       -      7.7     1815
  js          94.95    88.52   110.6   10.2       -     40.8        -
  java        121.9    98.74   134.4    9.2       -     54.5        2
  python      201.8    197.0   212.3    7.2       -     11.2        -
  cp3             -        -       -      -       -        -        -
    ! cp3  not runnable yet: src/index.cp3:62:1: error: CP3411: type mismatch: native mode has no implicit numeric conversion from
           'i64' to 'i32'
    +  output verified: 5/5 match oracle '796897'
  > os-probe: cpp x15 ...
  - omit  os-probe: rust: no hostname/platform probe in Rust std without libc or a crate; hand-rolling it compares bindings
  > os-probe: go x15 ...
  > os-probe: js x15 ...
  > os-probe: python x15 ...
  > os-probe: java x15 ...
  > os-probe: cp3 x15 ...
  - omit  os-probe: goose: goose entry not authored for this task yet

  * os-probe  expected = 208981 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms   CV%  vs cp3  RSS MiB  bin KiB
  ------------------------------------------------------------------
  java        203.2    199.5   215.9   3.0       -     43.4        2
  cpp         240.9    235.9   246.1  11.9       -      4.8       24
  go          502.1    496.1   512.1  20.0       -     12.1     1758
  python      664.2    644.0   674.7   2.6       -     14.2        -
  js         2077.8   1989.1  2302.4   5.6       -     42.2        -
  cp3             -        -       -     -       -        -        -
    ! cp3  not runnable yet: src/index.cp3:34:1: error: CP3411: type mismatch: native mode has no implicit numeric conversion from
           'number' to 'i64'
    +  output verified: 5/5 match oracle '208981'
  > binary-trees: cpp x15 ...
  > binary-trees: rust x15 ...
  > binary-trees: go x15 ...
  > binary-trees: js x15 ...
  > binary-trees: python x15 ...
  > binary-trees: java x15 ...
  > binary-trees: cp3 x15 ...
  - omit  binary-trees: goose: goose entry not authored for this task yet

  * binary-trees  expected = 1348958 | full binary trees to depth 13, recursive build and check | median/best/p95 ms; CV = vari..
  lang    median ms  best ms  p95 ms   CV%        vs cp3  RSS MiB  bin KiB
  ------------------------------------------------------------------------
  rust        49.06    43.66   56.50  91.1  9.41x faster      5.2      841
  cpp         72.41    69.40   75.85  29.2  6.38x faster      5.8       36
  go          80.39    74.66   91.60  91.4  5.74x faster     12.2     1751
  java        90.56    85.88   105.3   7.5  5.10x faster     60.4        1
  js          166.6    155.4   172.8   5.8  2.77x faster     44.9        -
  python      289.7    283.1   603.5  33.3  1.59x faster     12.7        -
  cp3         461.7    345.4   857.3  42.0      baseline      9.6      429
    +  output verified: 7/7 match oracle '1348958'
  > map-churn: cpp x15 ...
  > map-churn: rust x15 ...
  > map-churn: go x15 ...
  > map-churn: js x15 ...
  > map-churn: python x15 ...
  > map-churn: java x15 ...
  > map-churn: cp3 x15 ...
  - omit  map-churn: goose: goose entry not authored for this task yet

  * map-churn  expected = 942471769 | 100,000-key hash map, delete/reinsert/update churn | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%        vs cp3  RSS MiB  bin KiB
  -------------------------------------------------------------------------
  rust        17.42    14.26   30.86  169.9  1.50x faster      6.8      847
  go          21.96    18.86   25.37  207.1  1.19x faster      8.2     1756
  cpp         24.22    20.63   32.57   98.8  1.08x faster      9.5       24
  cp3         26.16    19.28   154.7  164.1      baseline     11.5      700
  python      71.24    66.97   74.73    7.9  2.72x slower     24.0        -
  js          80.89    75.04   92.22    8.3  3.09x slower     47.2        -
  java        109.4    99.81   125.6    7.6  4.18x slower     71.2        1
    +  output verified: 7/7 match oracle '942471769'
  > utf8-text: cpp x15 ...
  > utf8-text: rust x15 ...
  > utf8-text: go x15 ...
  > utf8-text: js x15 ...
  > utf8-text: python x15 ...
  > utf8-text: java x15 ...
  > utf8-text: cp3 x15 ...
  - omit  utf8-text: goose: goose entry not authored for this task yet

  * utf8-text  expected = 78156718 | 417,792-byte UTF-8 text, 32 manual decode rounds | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%  vs cp3  RSS MiB  bin KiB
  -------------------------------------------------------------------
  rust        51.84    47.97   57.01   85.8       -      5.1      841
  go          53.77    49.75   74.42  126.1       -      6.6     1756
  cpp         57.96    53.25   63.26   44.3       -      5.1       24
  java        125.0    114.7   131.0    5.2       -     42.4        2
  js          199.6    190.7   215.6    4.6       -     41.0        -
  python     2196.9   2176.4  3380.6   41.1       -     12.7        -
  cp3             -        -       -      -       -        -        -
    ! cp3  not runnable yet: src/index.cp3:25:1: error: CP3411: type mismatch: native mode has no implicit numeric conversion from
           'usize' to 'number'
    +  output verified: 6/6 match oracle '78156718'
  > regex-scan: cpp x15 ...
  - omit  regex-scan: rust: no regex engine in Rust std; adding the regex crate compares dependencies
  > regex-scan: go x15 ...
  > regex-scan: js x15 ...
  > regex-scan: python x15 ...
  > regex-scan: java x15 ...
  > regex-scan: cp3 x15 ...
  - omit  regex-scan: goose: goose entry not authored for this task yet

  * regex-scan  expected = 735703090 | 240,000-byte text, global [0-9]+ scan, 8 rounds | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms   CV%  vs cp3  RSS MiB  bin KiB
  ------------------------------------------------------------------
  cpp         60.47    57.72   65.98  43.2       -      5.3      124
  js          77.81    72.27   84.65   9.8       -     42.5        -
  python      95.77    91.44   105.7   7.5       -     15.3        -
  go          99.89    93.42   116.6  74.0       -     12.3     2074
  java        126.4    103.8   139.4   8.6       -     55.1        1
  cp3             -        -       -     -       -        -        -
    ! cp3  not runnable yet: src/index.cp3:24:1: error: CP3411: type mismatch: native mode has no implicit numeric conversion from
           'usize' to 'number'
    +  output verified: 5/5 match oracle '735703090'
  - omit  json-parse-large: cpp: no JSON in the C++ standard library; a dependency-free file would vendor a parser
  - omit  json-parse-large: rust: no JSON in Rust std without a crate; adding serde_json compares dependencies
  > json-parse-large: go x15 ...
  > json-parse-large: js x15 ...
  > json-parse-large: python x15 ...
  > json-parse-large: java x15 ...
  > json-parse-large: cp3 x15 ...
  - omit  json-parse-large: goose: goose entry not authored for this task yet

  * json-parse-large  expected = 613781 | 204,472-byte JSON record, 20 parse rounds | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms   CV%        vs cp3  RSS MiB  bin KiB
  ------------------------------------------------------------------------
  cp3         52.96    50.17   280.3  98.7      baseline     10.5      770
  js          87.76    82.49   92.61   5.5  1.66x slower     52.1        -
  python      127.8    123.5   137.0   6.4  2.41x slower     16.6        -
  go          127.9    119.4   149.2  55.6  2.41x slower     14.9     2154
  java        186.2    173.4   201.5   5.2  3.52x slower    132.3        3
    +  output verified: 5/5 match oracle '613781'
  > deep-recursion: cpp x15 ...
  > deep-recursion: rust x15 ...
  > deep-recursion: go x15 ...
  > deep-recursion: js x15 ...
  > deep-recursion: python x15 ...
  > deep-recursion: java x15 ...
  > deep-recursion: cp3 x15 ...
  - omit  deep-recursion: goose: goose entry not authored for this task yet

  * deep-recursion  expected = 292249866 | 5,000-deep recursion, 200 rounds | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%        vs cp3  RSS MiB  bin KiB
  -------------------------------------------------------------------------
  rust        13.51    12.83   16.60  192.6  1.30x faster      4.3      839
  go          14.51    12.43   18.94  250.0  1.21x faster      4.1     1750
  cp3         17.54    11.71   129.7  165.7      baseline      6.2      414
  cpp         18.01    13.59   24.38  111.3  1.03x slower      4.3       22
  js          67.39    61.12   70.22    4.5  3.84x slower     38.5        -
  java        70.29    64.48   81.06    7.7  4.01x slower     38.9        1
  python      156.5    152.4   161.5    6.4  8.92x slower     11.7        -
    +  output verified: 7/7 match oracle '292249866'
  > exception-cost: cpp x15 ...
  - omit  exception-cost: rust: no exceptions in Rust; Result is the returned-value path, not throw/catch
  - omit  exception-cost: go: no exceptions in Go; error values are the returned-value path, not throw/catch
  > exception-cost: js x15 ...
  > exception-cost: python x15 ...
  > exception-cost: java x15 ...
  > exception-cost: cp3 x15 ...
  - omit  exception-cost: goose: goose entry not authored for this task yet

  * exception-cost  expected = 446742259 446742259 | 1,000,000 throw/catch vs sentinel-return iterations | median/best/p95 ms; ..
  lang    median ms  best ms  p95 ms   CV%        vs cp3  RSS MiB  bin KiB
  ------------------------------------------------------------------------
  java        301.6    256.8   471.2  25.4  3.84x faster    191.6        1
  python      402.1    391.5   420.0   2.5  2.88x faster     11.1        -
  cpp         607.0    601.2   615.1   4.2  1.91x faster      4.9       23
  cp3        1157.7   1151.2  1322.6   8.0      baseline      5.9      426
  js         1693.5   1505.5  2430.2  46.2  1.46x slower     40.5        -
    +  output verified: 5/5 match oracle '446742259 446742259'
  > file-big: cpp x15 ...
  > file-big: rust x15 ...
  > file-big: go x15 ...
  > file-big: js x15 ...
  > file-big: python x15 ...
  > file-big: java x15 ...
  > file-big: cp3 x15 ...
  - omit  file-big: goose: goose entry not authored for this task yet

  * file-big  expected = 779913 | 8 MiB file, 8 write/read rounds | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms   CV%  vs cp3  RSS MiB  bin KiB
  ------------------------------------------------------------------
  js          196.9    191.1   209.8   3.5       -    111.3        -
  java        260.5    238.2   294.3   7.3       -    137.1        2
  cpp         309.6    258.6   377.4  12.3       -     21.2       33
  go          320.8    271.9   354.5  36.3       -     47.4     1891
  rust        336.2    261.2   417.3  20.1       -     20.8      842
  python      586.8    516.9   654.6   7.1       -     37.7        -
  cp3             -        -       -     -       -        -        -
    ! cp3  not runnable yet: src/index.cp3:27:1: error: CP3411: type mismatch: native mode has no implicit numeric conversion from
           'usize' to 'number'
    +  output verified: 6/6 match oracle '779913'
  > tree-walk: cpp x15 ...
  > tree-walk: rust x15 ...
  > tree-walk: go x15 ...
  > tree-walk: js x15 ...
  > tree-walk: python x15 ...
  > tree-walk: java x15 ...
  > tree-walk: cp3 x15 ...
  - omit  tree-walk: goose: goose entry not authored for this task yet

  * tree-walk  expected = 16383
66134180 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%        vs cp3  RSS MiB  bin KiB
  -------------------------------------------------------------------------
  cpp         12.98    10.49   18.85  145.9  1.97x faster      4.7       71
  go          13.29     9.82   16.70  260.2  1.93x faster      6.2     1752
  rust        16.84     9.14   25.52  185.5  1.52x faster      4.9      841
  cp3         25.59    20.36   159.6  155.8      baseline      7.3      419
  python      66.05    62.71   71.35   12.0  2.58x slower     12.6        -
  js          72.56    67.97   82.33    7.3  2.84x slower     43.8        -
  java        88.37    75.28   98.61    9.7  3.45x slower     38.8        1
    +  output verified: 7/7 match oracle '16383\n66134180'
  > graph-bfs: cpp x15 ...
  > graph-bfs: rust x15 ...
  > graph-bfs: go x15 ...
  > graph-bfs: js x15 ...
  > graph-bfs: python x15 ...
  > graph-bfs: java x15 ...
  > graph-bfs: cp3 x15 ...
  - omit  graph-bfs: goose: goose entry not authored for this task yet

  * graph-bfs  cross-check only (no oracle yet) | graph-bfs | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%        vs cp3  RSS MiB  bin KiB
  -------------------------------------------------------------------------
  go          28.26    25.20   37.75  185.4  2.70x faster     12.9     1751
  rust        36.09    32.05   39.02  118.3  2.11x faster     11.0      841
  cpp         42.27    38.74   51.65   54.8  1.80x faster     10.2       51
  cp3         76.17    68.44   153.3   72.7      baseline     16.9      424
  java        156.6    150.8   172.1    6.2  2.06x slower     73.4        1
  js          492.8    227.2   596.2   34.6  6.47x slower     86.2        -
  python      650.7    618.2  1364.9   38.0  8.54x slower     32.7        -
    +  output verified: 7/7 match across languages
  > strlist: cpp x15 ...
  > strlist: rust x15 ...
  > strlist: go x15 ...
  > strlist: js x15 ...
  > strlist: python x15 ...
  > strlist: java x15 ...
  > strlist: cp3 x15 ...
  - omit  strlist: goose: goose entry not authored for this task yet

  * strlist  expected = 100000
92177148 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%  vs cp3  RSS MiB  bin KiB
  -------------------------------------------------------------------
  cpp         24.76    19.80   32.86  104.2       -      9.7       50
  rust        26.87    23.55   30.14  132.9       -      9.8      841
  go          28.52    26.06   34.57  186.4       -     15.9     1751
  java        127.0    103.1   137.7    8.5       -     53.9        1
  js          280.8    274.4   312.0    5.0       -     84.0        -
  python      805.8    777.5   827.7    2.0       -     18.9        -
  cp3             -        -       -      -       -        -        -
    ! cp3  not runnable yet: src/index.cp3:8:1: error: CP3411: type mismatch: native mode has no implicit numeric conversion from
           'usize' to 'number'
    +  output verified: 6/6 match oracle '100000\n92177148'
  - lru: pending (no cases folder yet) -- skipped
  > interp: cpp x15 ...
  - omit  interp: rust: no virtual dispatch in Rust; enum + match is the idiomatic analogue (kept for cross-language comparison
          but listed here to match exception-cost)
  - omit  interp: go: no inheritance in Go; interface + type-switch is the idiomatic analogue
  > interp: js x15 ...
  > interp: python x15 ...
  > interp: java x15 ...
  > interp: cp3 x15 ...
  - omit  interp: goose: goose entry not authored for this task yet

  * interp  expected = 24
914237 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%  vs cp3  RSS MiB  bin KiB
  -------------------------------------------------------------------
  cpp         19.09    15.70   26.44  107.2       -      4.7       51
  python      51.52    50.13   59.54   18.2       -     11.1        -
  java        69.15    64.82   100.5   17.5       -     39.1        1
  js              -        -       -      -       -        -        -
  cp3             -        -       -      -       -        -        -
    x js  run failed: file:///C:/Users/Krishnesh/dev/cp3/benchmarks/cases/dsa-object/interp/js/main.mjs:3
    ! cp3  not runnable yet: src/index.cp3:8:1: error: CP3411: type mismatch: native mode has no implicit numeric conversion from
           'u64' to 'i64'
    +  output verified: 3/3 match oracle '24\n914237'
  > blur: cpp x15 ...
  > blur: rust x15 ...
  > blur: go x15 ...
  > blur: js x15 ...
  > blur: python x15 ...
  > blur: java x15 ...
  > blur: cp3 x15 ...
  - omit  blur: goose: goose entry not authored for this task yet

  * blur  expected = 256
7734030 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%         vs cp3  RSS MiB  bin KiB
  --------------------------------------------------------------------------
  cpp         14.01    10.21   20.71  133.5   1.51x faster      4.7       53
  go          14.11    10.49   15.85  247.8   1.50x faster      5.9     1750
  rust        17.02    14.08   18.42  182.6   1.24x faster      4.8      843
  cp3         21.11    19.80   163.0  163.7       baseline      6.5      421
  js          86.97    78.75   91.56    6.1   4.12x slower     40.8        -
  java        110.7    106.8   128.1    8.6   5.25x slower     39.1        1
  python      510.1    495.1   517.2    1.7  24.17x slower     12.2        -
    +  output verified: 7/7 match oracle '256\n7734030'
  > calc: cpp x15 ...
  > calc: rust x15 ...
  > calc: go x15 ...
  > calc: js x15 ...
  > calc: python x15 ...
  > calc: java x15 ...
  > calc: cp3 x15 ...
  > calc: goose x15 ...

  * calc  expected = 3750
1250
580458 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%  vs cp3  RSS MiB  bin KiB
  -------------------------------------------------------------------
  goose       14.85    12.85   23.24  130.3       -      4.3       61
  go          15.20    13.77   16.71  242.1       -      2.6     1754
  rust        20.54    20.20   22.13  159.6       -      4.8      843
  cpp         20.84    19.85   24.99   98.2       -      4.7       63
  python      81.83    79.30   85.20    8.2       -     11.4        -
  js          84.12    81.36   95.11    5.2       -     44.4        -
  java        93.58    91.57   96.47    3.7       -     41.9        2
  cp3             -        -       -      -       -        -        -
    ! cp3  not runnable yet: src/index.cp3:38:1: error: CP3411: type mismatch: native mode has no implicit numeric conversion from
           'usize' to 'number'
    +  output verified: 7/7 match oracle '3750\n1250\n580458'
  > particles: cpp x15 ...
  > particles: rust x15 ...
  > particles: go x15 ...
  > particles: js x15 ...
  > particles: python x15 ...
  > particles: java x15 ...
  > particles: cp3 x15 ...
  > particles: goose x15 ...

  * particles  expected = 5000
28315536 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%  vs cp3  RSS MiB  bin KiB
  -------------------------------------------------------------------
  go          11.97     9.75   15.12  265.6       -      5.9     1751
  rust        13.01    10.27   14.68  208.6       -      5.2      840
  goose       14.84    13.67   18.72  123.4       -      4.4       61
  cpp         15.17    14.58   16.16  124.4       -      2.5       49
  js          82.52    74.76   86.64    5.2       -     40.9        -
  java        94.15    92.01   95.52    1.3       -     38.2        1
  python      464.9    437.0   486.0    5.7       -     12.0        -
  cp3             -        -       -      -       -        -        -
    ! cp3  not runnable yet: src/index.cp3:6:1: error: CP3401: type mismatch: cannot construct 'Float32Array' from 'usize'
           (expected a length, an array, a typed array or an ArrayBuffer)
    +  output verified: 7/7 match oracle '5000\n28315536'
  > push: cpp x15 ...
  > push: rust x15 ...
  > push: go x15 ...
  > push: js x15 ...
  > push: python x15 ...
  > push: java x15 ...
  > push: cp3 x15 ...
  - omit  push: goose: goose entry not authored for this task yet

  * push  expected = 1000000
15625
499758894813
750050 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%         vs cp3  RSS MiB  bin KiB
  --------------------------------------------------------------------------
  go          19.44    17.52   28.26  213.5   1.32x faster     22.8     1752
  cpp         21.40    18.43   24.59   91.7   1.20x faster     12.3       49
  rust        23.00    19.09   25.58  149.8   1.11x faster     21.3      840
  cp3         25.59    21.03   128.5  145.4       baseline     20.5      430
  java        108.1    105.2   111.2    3.0   4.23x slower     82.0        1
  js          392.2    360.7   401.5    4.5  15.33x slower    297.3        -
  python      718.4    705.3   732.4    1.4  28.08x slower    113.6        -
    +  output verified: 7/7 match oracle '1000000\n15625\n499758894813\n750050'
  > records: cpp x15 ...
  > records: rust x15 ...
  > records: go x15 ...
  > records: js x15 ...
  > records: python x15 ...
  > records: java x15 ...
  > records: cp3 x15 ...
  > records: goose x15 ...

  * records  expected = 100000
17463411840 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%  vs cp3  RSS MiB  bin KiB
  -------------------------------------------------------------------
  goose       15.80    14.47   21.01  121.2       -      7.4       61
  rust        15.83    14.80   20.89  178.6       -     11.8      841
  cpp         19.25    15.21   20.95  105.1       -      9.3       51
  go          21.75    19.60   23.70  207.7       -     11.5     1752
  java        90.10    82.50   95.80    5.1       -     45.4        2
  js          122.5    114.1   131.4    9.9       -     69.3        -
  python      231.3    220.6   246.6    5.1       -     26.9        -
  cp3             -        -       -      -       -        -        -
    ! cp3  not runnable yet: src/index.cp3:21:1: error: CP3411: type mismatch: cannot mix on 'u64' and 'usize': native mode has no
           implicit numeric conversions
    +  output verified: 7/7 match oracle '100000\n17463411840'
  > scene: cpp x15 ...
  > scene: rust x15 ...
  > scene: go x15 ...
  > scene: js x15 ...
  > scene: python x15 ...
  > scene: java x15 ...
  > scene: cp3 x15 ...
  > scene: goose x15 ...

  * scene  expected = 23
4747 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%  vs cp3  RSS MiB  bin KiB
  -------------------------------------------------------------------
  rust        13.05     9.90   14.41  207.2       -      4.8      842
  goose       13.64     8.25   14.14  103.8       -      3.1       60
  go          13.89     8.85   17.93  246.6       -      5.4     1752
  cpp         14.87    13.92   16.32  120.1       -      3.6       54
  python      35.55    32.55   39.76   17.9       -     11.2        -
  js          64.64    58.15   81.50   12.3       -     35.6        -
  java        72.92    64.95   78.33    5.4       -     39.1        2
  cp3             -        -       -      -       -        -        -
    ! cp3  not runnable yet: src/index.cp3:19:1: error: CP3411: type mismatch: cannot mix on 'u64' and 'usize': native mode has no
           implicit numeric conversions
    +  output verified: 7/7 match oracle '23\n4747'
  > sexp: cpp x15 ...
  > sexp: rust x15 ...
  > sexp: go x15 ...
  > sexp: js x15 ...
  > sexp: python x15 ...
  > sexp: java x15 ...
  > sexp: cp3 x15 ...
  - omit  sexp: goose: goose entry not authored for this task yet

  * sexp  cross-check only (no oracle yet) | sexp | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%  vs cp3  RSS MiB  bin KiB
  -------------------------------------------------------------------
  rust        13.70     9.53   14.59  204.7       -      4.7      841
  cpp         14.90    12.18   16.90  119.2       -      3.4       56
  go          14.93    12.40   18.69  242.2       -      5.7     1754
  js          79.45    74.24   83.44    6.5       -     44.1        -
  java        84.69    68.86   100.1   13.0       -     40.0        1
  python      97.01    94.18   100.6    5.0       -     11.8        -
  cp3             -        -       -      -       -        -        -
    ! cp3  not runnable yet: src/index.cp3:11:1: error: CP3411: type mismatch: native mode has no implicit numeric conversion from
           'u64' to 'number'
    x  rust output '122590\n6764934848165057546'; expected '56938\n13287444230854067034'
  > respond: cpp x15 ...
  > respond: rust x15 ...
  > respond: go x15 ...
  > respond: js x15 ...
  > respond: python x15 ...
  > respond: java x15 ...
  > respond: cp3 x15 ...
  > respond: goose x15 ...

  * respond  expected = 578079
3348416444655930007 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%  vs cp3  RSS MiB  bin KiB
  -------------------------------------------------------------------
  goose       15.18    11.12   27.34  123.9       -      4.7       60
  cpp         16.46    11.97   19.20  123.0       -      6.0       53
  rust        16.54    11.95   17.50  189.9       -      5.9      842
  go          17.15    13.43   21.77  255.4       -     10.3     1756
  java        109.8    86.65   123.0    9.8       -     44.1        2
  js          126.0    119.4   135.4    3.7       -     60.1        -
  python     2088.2    955.8  2273.2   33.6       -     13.5        -
  cp3             -        -       -      -       -        -        -
    ! cp3  not runnable yet: src/index.cp3:49:1: error: CP3411: type mismatch: native mode has no implicit numeric conversion from
           'number' to 'u8'
    +  output verified: 7/7 match oracle '578079\n3348416444655930007'
  > sum-array: cpp x15 ...
  > sum-array: rust x15 ...
  > sum-array: go x15 ...
  > sum-array: js x15 ...
  > sum-array: python x15 ...
  > sum-array: java x15 ...
  > sum-array: cp3 x15 ...
  - omit  sum-array: goose: goose entry not authored for this task yet

  * sum-array  expected = 4000000
15987891712 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%         vs cp3  RSS MiB  bin KiB
  --------------------------------------------------------------------------
  rust        29.92    27.51   42.91  132.0   2.15x faster     19.9      841
  cpp         33.15    27.62   40.69   55.7   1.94x faster     19.5       49
  go          39.84    33.76   55.51  156.1   1.62x faster     22.3     1750
  cp3         64.46    54.97   224.0   95.2       baseline     38.5      420
  java        112.7    106.0   124.1    6.0   1.75x slower     55.1        1
  js          655.8    624.3   661.9    2.1  10.17x slower     56.0        -
  python     3101.2   3003.3  4854.1   42.3  48.11x slower    159.4        -
    +  output verified: 7/7 match oracle '4000000\n15987891712'

  * performance gate  D64 target: cp3 within about 5% of cpp/rust (WARN over 1.05x); BIG WARN over 1.20x cpp/rust or slower tha..
  ------------------------------------------------------------------------------------------------------------
  ! BIG WARN  compute-single: cp3 456 ms is 1.71x cpp (267 ms), tripwire 1.20x
  ! BIG WARN  compute-single: cp3 456 ms is 2.40x rust (190 ms), tripwire 1.20x
  ! BIG WARN  compute-single: cp3 456 ms is 1.61x go (284 ms), tripwire 1.00x
  ! BIG WARN  compute-single: cp3 456 ms is 1.25x java (365 ms), tripwire 1.00x
  ! BIG WARN  compute-single-int: cp3 455 ms is 1.73x cpp (263 ms), tripwire 1.20x
  ! BIG WARN  compute-single-int: cp3 455 ms is 2.44x rust (187 ms), tripwire 1.20x
  ! BIG WARN  compute-single-int: cp3 455 ms is 1.62x go (281 ms), tripwire 1.00x
  ! BIG WARN  multi-core compute-multi: cp3 657 ms is 13.55x cpp (48 ms); multi-core rows must be faster than cpp (target < 1.00x)
  ! BIG WARN  compute-multi: cp3 657 ms is 18.88x rust (35 ms), tripwire 1.20x
  ! BIG WARN  compute-multi: cp3 657 ms is 13.71x go (48 ms), tripwire 1.00x
  ! BIG WARN  compute-multi: cp3 657 ms is 1.96x js (335 ms), tripwire 1.00x
  ! BIG WARN  compute-multi: cp3 657 ms is 4.87x java (135 ms), tripwire 1.00x
  ! BIG WARN  hello-world: cp3 19 ms is 1.21x rust (15 ms), tripwire 1.20x
  ! BIG WARN  dev-reload: cp3 1353 ms is 1.85x cpp (733 ms), tripwire 1.20x
  ! BIG WARN  dev-reload: cp3 1353 ms is 1.46x rust (928 ms), tripwire 1.20x
  ! BIG WARN  dev-reload: cp3 1353 ms is 22.14x js (61 ms), tripwire 1.00x
  ! BIG WARN  dev-reload: cp3 1353 ms is 37.24x python (36 ms), tripwire 1.00x
  ! BIG WARN  dev-reload: cp3 1353 ms is 2.39x java (565 ms), tripwire 1.00x
  ! BIG WARN  giant-repo-dev-reload: cp3 2187 ms is 2.76x cpp (792 ms), tripwire 1.20x
  ! BIG WARN  giant-repo-dev-reload: cp3 2187 ms is 2.56x rust (853 ms), tripwire 1.20x
  ! BIG WARN  giant-repo-dev-reload: cp3 2187 ms is 1.15x go (1898 ms), tripwire 1.00x
  ! BIG WARN  giant-repo-dev-reload: cp3 2187 ms is 6.36x js (344 ms), tripwire 1.00x
  ! BIG WARN  giant-repo-dev-reload: cp3 2187 ms is 8.39x python (261 ms), tripwire 1.00x
  ! BIG WARN  giant-repo-dev-reload: cp3 2187 ms is 1.31x java (1676 ms), tripwire 1.00x
  ! BIG WARN  math-kernel: cp3 50 ms is 1.26x cpp (40 ms), tripwire 1.20x
  ! BIG WARN  word-frequency: cp3 103 ms is 1.54x cpp (67 ms), tripwire 1.20x
  ! BIG WARN  word-frequency: cp3 103 ms is 1.52x rust (68 ms), tripwire 1.20x
  ! BIG WARN  word-frequency: cp3 103 ms is 2.10x go (49 ms), tripwire 1.00x
  ! BIG WARN  object-churn: cp3 927 ms is 2.59x cpp (357 ms), tripwire 1.20x
  ! BIG WARN  object-churn: cp3 927 ms is 6.15x rust (151 ms), tripwire 1.20x
  ! BIG WARN  object-churn: cp3 927 ms is 13.40x go (69 ms), tripwire 1.00x
  ! BIG WARN  object-churn: cp3 927 ms is 2.18x js (425 ms), tripwire 1.00x
  ! BIG WARN  object-churn: cp3 927 ms is 4.80x java (193 ms), tripwire 1.00x
  ! BIG WARN  interface-dispatch: cp3 724 ms is 4.67x cpp (155 ms), tripwire 1.20x
  ! BIG WARN  interface-dispatch: cp3 724 ms is 5.41x rust (134 ms), tripwire 1.20x
  ! BIG WARN  interface-dispatch: cp3 724 ms is 12.58x go (58 ms), tripwire 1.00x
  ! BIG WARN  interface-dispatch: cp3 724 ms is 1.30x js (555 ms), tripwire 1.00x
  ! BIG WARN  interface-dispatch: cp3 724 ms is 3.80x java (190 ms), tripwire 1.00x
  ! BIG WARN  generics-mono: cp3 371 ms is 12.91x cpp (29 ms), tripwire 1.20x
  ! BIG WARN  generics-mono: cp3 371 ms is 13.07x rust (28 ms), tripwire 1.20x
  ! BIG WARN  generics-mono: cp3 371 ms is 11.45x go (32 ms), tripwire 1.00x
  ! BIG WARN  generics-mono: cp3 371 ms is 4.10x js (90 ms), tripwire 1.00x
  ! BIG WARN  generics-mono: cp3 371 ms is 3.36x java (111 ms), tripwire 1.00x
  ! BIG WARN  json-roundtrip: cp3 114 ms is 1.02x js (112 ms), tripwire 1.00x
  ! BIG WARN  async-fanout: cp3 20 ms is 1.09x go (18 ms), tripwire 1.00x
  ! BIG WARN  path-join: cp3 273 ms is 1.26x rust (216 ms), tripwire 1.20x
  ! BIG WARN  path-join: cp3 273 ms is 3.53x go (77 ms), tripwire 1.00x
  ! BIG WARN  binary-trees: cp3 462 ms is 6.38x cpp (72 ms), tripwire 1.20x
  ! BIG WARN  binary-trees: cp3 462 ms is 9.41x rust (49 ms), tripwire 1.20x
  ! BIG WARN  binary-trees: cp3 462 ms is 5.74x go (80 ms), tripwire 1.00x
  ! BIG WARN  binary-trees: cp3 462 ms is 2.77x js (167 ms), tripwire 1.00x
  ! BIG WARN  binary-trees: cp3 462 ms is 1.59x python (290 ms), tripwire 1.00x
  ! BIG WARN  binary-trees: cp3 462 ms is 5.10x java (91 ms), tripwire 1.00x
  ! WARN      map-churn: cp3 26 ms is 1.08x cpp (24 ms), watch 1.05x
  ! BIG WARN  map-churn: cp3 26 ms is 1.50x rust (17 ms), tripwire 1.20x
  ! BIG WARN  map-churn: cp3 26 ms is 1.19x go (22 ms), tripwire 1.00x
  ! BIG WARN  deep-recursion: cp3 18 ms is 1.30x rust (14 ms), tripwire 1.20x
  ! BIG WARN  deep-recursion: cp3 18 ms is 1.21x go (15 ms), tripwire 1.00x
  ! BIG WARN  exception-cost: cp3 1158 ms is 1.91x cpp (607 ms), tripwire 1.20x
  ! BIG WARN  exception-cost: cp3 1158 ms is 2.88x python (402 ms), tripwire 1.00x
  ! BIG WARN  exception-cost: cp3 1158 ms is 3.84x java (302 ms), tripwire 1.00x
  ! BIG WARN  tree-walk: cp3 26 ms is 1.97x cpp (13 ms), tripwire 1.20x
  ! BIG WARN  tree-walk: cp3 26 ms is 1.52x rust (17 ms), tripwire 1.20x
  ! BIG WARN  tree-walk: cp3 26 ms is 1.93x go (13 ms), tripwire 1.00x
  ! BIG WARN  graph-bfs: cp3 76 ms is 1.80x cpp (42 ms), tripwire 1.20x
  ! BIG WARN  graph-bfs: cp3 76 ms is 2.11x rust (36 ms), tripwire 1.20x
  ! BIG WARN  graph-bfs: cp3 76 ms is 2.70x go (28 ms), tripwire 1.00x
  ! BIG WARN  blur: cp3 21 ms is 1.51x cpp (14 ms), tripwire 1.20x
  ! BIG WARN  blur: cp3 21 ms is 1.24x rust (17 ms), tripwire 1.20x
  ! BIG WARN  blur: cp3 21 ms is 1.50x go (14 ms), tripwire 1.00x
  ! WARN      push: cp3 26 ms is 1.20x cpp (21 ms), watch 1.05x
  ! WARN      push: cp3 26 ms is 1.11x rust (23 ms), watch 1.05x
  ! BIG WARN  push: cp3 26 ms is 1.32x go (19 ms), tripwire 1.00x
  ! BIG WARN  sum-array: cp3 64 ms is 1.94x cpp (33 ms), tripwire 1.20x
  ! BIG WARN  sum-array: cp3 64 ms is 2.15x rust (30 ms), tripwire 1.20x
  ! BIG WARN  sum-array: cp3 64 ms is 1.62x go (40 ms), tripwire 1.00x
  ------------------------------------------------------------------------------------------------------------
  ! gate: 73 BIG WARN(s), 3 WARN(s); rerun with --strict to fail on warnings; 26 row(s) did not run
```
<!-- latest-full-run:end -->
