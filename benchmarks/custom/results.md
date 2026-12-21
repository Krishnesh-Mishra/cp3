

## Latest results by test

<!-- latest-by-test:start -->
<!-- test:health-server:start -->
### health-server
_Updated 2026-12-19T23:16:25 by `python benchmarks/custom/runner/run_benchmark.py --only health-server --reps 1 --cp3c build/windows-release/bin/cp3c.exe`._

```text
  ◆ health-server  median boot/req/s; pooled latency p50/p95; CV = run-to-run variation %
  lang        ok/run  boot ms  p50 ms  p95 ms   req/s  RPS CV%  errors        vs cp3  RSS MiB  bin KiB
  ────────────────────────────────────────────────────────────────────────────────────────────────────
  cpp            1/1    102.7    0.05    0.07  26,255        -       0  1.06x faster      6.3       60
  rust           1/1    245.3    0.07    0.11  24,937        -       0  1.00x faster      8.8     2194
  cp3            1/1   1131.5    0.07    0.07  24,886        -       0      baseline     11.3     8066
  js-fastify     1/1    270.2    0.10    0.19  24,066        -       0  1.03x slower     69.4        -
  js             1/1    108.7    0.09    0.20  23,150        -       0  1.08x slower     58.7        -
  go             1/1    163.3    0.08    0.11  21,979        -       0  1.13x slower     70.3    15630
  dotnet         1/1    291.8    0.16    0.20  19,816        -       0  1.26x slower    340.5        8
  java           1/1   2113.0    0.53    0.80  18,447        -       0  1.35x slower    296.4    19584
  python         1/1    143.6    0.10    0.12  14,998        -       0  1.66x slower     24.1        -

gate: WARN health-server: cp3 24886 req/s is 1.06x slower than cpp (26255 req/s), watch 1.05x
```
<!-- test:health-server:end -->

<!-- test:health-server-multi:start -->
### health-server-multi
_Updated 2026-12-12T16:47:24 by `python benchmarks/runner/run_benchmark.py --only health-server-multi --reps 1 --seconds 3 --latency 20 --warmup 10`._

```text
  * health-server-multi  median boot/req/s; pooled latency p50/p95; CV = run-to-run variation %
  lang        ok/run  boot ms  p50 ms  p95 ms   req/s  RPS CV%  errors        vs cp3  RSS MiB  bin KiB
  ----------------------------------------------------------------------------------------------------
  cp3            1/1    894.4    0.20    0.27  97,068        -       0      baseline     32.3     8080
  dotnet         1/1    296.5    0.32    0.40  73,844        -       0  1.31x slower    336.9        9
  cpp            1/1    170.1    0.27    0.36  73,602        -       0  1.32x slower      6.4       61
  python         1/1    466.7    0.48    0.78  65,682        -       0  1.48x slower     22.7        -
  go             1/1    299.0    0.42    0.61  63,044        -       0  1.54x slower     73.8    15630
  js             1/1    334.2    0.43    0.64  55,609        -       0  1.75x slower     60.6        -
  java           1/1   3194.6    1.02    1.52  50,037        -       0  1.94x slower    399.0    19584
  rust           0/0        -       -       -  no run        -       0             -        -        -
  js-fastify     0/0        -       -       -  no run        -       0             -        -        -
    x rust  build failed: error: linker `link.exe` not found
```
<!-- test:health-server-multi:end -->

<!-- test:http-client-concurrent:start -->
### http-client-concurrent
_Updated 2026-12-12T21:01:21 by `python benchmarks/runner/run_benchmark.py --only http-client-concurrent --reps 1`._

```text
  * http-client-concurrent  expected = 2500
fold=96853750 | outbound concurrent HTTP client: 2500 GET /item requests in waves o..
  lang    median ms  best ms  p95 ms  CV%        vs cp3  RSS MiB  bin KiB
  -----------------------------------------------------------------------
  go          517.5    517.5   517.5    -  3.24x faster     20.0     6290
  js          936.6    936.6   936.6    -  1.79x faster    124.7        -
  cpp        1530.0   1530.0  1530.0    -  1.10x faster      6.7       57
  cp3        1676.8   1676.8  1676.8    -      baseline     13.0     8154
  rust       1809.7   1809.7  1809.7    -  1.08x slower      6.3      858
  java       1845.5   1845.5  1845.5    -  1.10x slower    183.7        5
  python     2166.6   2166.6  2166.6    -  1.29x slower     24.8        -
    +  output verified: 7/7 match oracle '2500\nfold=96853750'

gate: WARN http-client-concurrent: cp3 1677 ms is 1.10x cpp (1530 ms), watch 1.05x
gate: BIG WARN (fix this): http-client-concurrent: cp3 1677 ms is 3.24x go (517 ms), tripwire 1.00x
gate: BIG WARN (fix this): http-client-concurrent: cp3 1677 ms is 1.79x js (937 ms), tripwire 1.00x
```
<!-- test:http-client-concurrent:end -->

<!-- test:json-post-route:start -->
### json-post-route
_Updated 2026-12-12T21:33:50 by `python benchmarks/runner/run_benchmark.py --only health-server,json-post-route --reps 1`._

```text
  * json-post-route  median boot/req/s; pooled latency p50/p95; CV = run-to-run variation %
  lang    ok/run  boot ms  p50 ms  p95 ms   req/s  RPS CV%  errors        vs cp3  RSS MiB  bin KiB
  ------------------------------------------------------------------------------------------------
  rust       1/1    200.8    0.13    0.34   8,975        -       0  1.03x faster      7.3      859
  cpp        1/1    146.1    0.24    0.38   8,762        -       0  1.01x faster      6.4       74
  cp3        1/1    840.9    0.23    0.36   8,715        -       0      baseline     18.7     8113
  go         1/1    776.2    0.24    0.46   8,431        -       0  1.03x slower     58.1     6212
  java       1/1    247.0    0.44    0.72   7,693        -       0  1.13x slower    394.7        6
  js         1/1    168.7    0.42    0.65   6,333        -       0  1.38x slower     72.4        -
  python     1/1    221.7    0.45    0.59   4,902        -       0  1.78x slower     24.7        -
  goose      0/0        -       -       -  no run        -       0             -        -        -
    x goose  build failed: C:\Users\Krishnesh\dev\cp3\benchmarks\runner\.cache\20261212T212855-5b1ee2\cases\network\json-post-rout
             e\goose\main.goose:23: error: cannot find the module net, looked for
```
<!-- test:json-post-route:end -->

<!-- test:keepalive-connections:start -->
### keepalive-connections
_Updated 2026-12-12T13:57:12 by `python benchmarks/runner/run_benchmark.py --only keepalive-connections --reps 5 --seconds 3 --latency 20 --warmup 10`._

```text
  * keepalive-connections  median boot/req/s; pooled latency p50/p95; CV = run-to-run variation %
  lang    ok/run  boot ms  p50 ms  p95 ms   req/s  RPS CV%  errors        vs cp3  RSS MiB  bin KiB
  ------------------------------------------------------------------------------------------------
  cp3        1/1   1538.6    0.42    0.51     453        -       0      baseline     35.6     7629
  js         0/1    112.2    0.15    0.26     377        -    2001  1.20x slower    172.9        -
  java       0/1    157.2       -     nan     372        -    2246  1.22x slower    653.8        6
  rust       1/1    207.7    0.16    0.38     296        -       0  1.53x slower    207.1      861
  cpp        1/1    142.7    0.48    0.62     294        -       0  1.54x slower    225.5       67
  python     0/1    207.2    0.29    0.48     210        -    7008  2.16x slower    514.1        -
  go         1/1    960.8    0.53    0.69      94        -       0  4.82x slower    270.1     6161
  goose      0/0        -       -       -  no run        -       0             -        -        -
    x goose  build failed: C:\Users\Krishnesh\dev\cp3\benchmarks\runner\.cache\20261212T134900-07fa2b\cases\network\keepalive-conn
             ections\goose\main.goose:27: error: cannot find the module net, looked for
```
<!-- test:keepalive-connections:end -->

<!-- test:large-response:start -->
### large-response
_Updated 2026-12-13T11:32:56 by `python benchmarks/runner/run_benchmark.py --only large-response --reps 3`._

```text
  * large-response  median boot/req/s; pooled latency p50/p95; CV = run-to-run variation %
  lang    ok/run  boot ms  p50 ms  p95 ms   req/s  RPS CV%  errors        vs cp3  RSS MiB  bin KiB
  ------------------------------------------------------------------------------------------------
  rust       1/1    136.6    0.88    1.18   3,382        -       0  2.31x faster      6.7      854
  cpp        1/1     84.0    0.78    0.84   3,243        -       0  2.21x faster      7.2       55
  go         1/1    842.8    1.26    1.82   3,206        -       0  2.19x faster     58.8     6162
  python     1/1    262.4    1.01    1.36   3,117        -       0  2.13x faster     25.1        -
  java       1/1    321.5    2.07   11.69   2,289        -       0  1.56x faster    346.8        4
  js         1/1    147.1    1.56    1.82   1,852        -       0  1.26x faster     60.6        -
  cp3        1/1   1361.1    1.00   12.00   1,466        -       0      baseline     12.4     8082
  goose      0/0        -       -       -  no run        -       0             -        -        -
    x goose  build failed: collect2.exe: error: ld returned 1 exit status

gate: BIG WARN (fix this): large-response: cp3 1466 req/s is 2.21x slower than cpp (3243 req/s), tripwire 1.20x
gate: BIG WARN (fix this): large-response: cp3 1466 req/s is 2.31x slower than rust (3382 req/s), tripwire 1.20x
gate: BIG WARN (fix this): large-response: cp3 1466 req/s is 2.19x slower than go (3206 req/s), tripwire 1.00x
gate: BIG WARN (fix this): large-response: cp3 1466 req/s is 1.26x slower than js (1852 req/s), tripwire 1.00x
gate: BIG WARN (fix this): large-response: cp3 1466 req/s is 2.13x slower than python (3117 req/s), tripwire 1.00x
gate: BIG WARN (fix this): large-response: cp3 1466 req/s is 1.56x slower than java (2289 req/s), tripwire 1.00x
```
<!-- test:large-response:end -->

<!-- test:static-files:start -->
### static-files
_Updated 2026-12-09T16:04:13 by `python benchmarks/runner/run_benchmark.py --only json-post-route,keepalive-connections,large-response,static-files,websocket-echo,latency-rss --reps 3`._

```text
  * static-files  median boot/req/s; pooled latency p50/p95; CV = run-to-run variation %
  lang    ok/run  boot ms  p50 ms  p95 ms   req/s  RPS CV%  errors        vs cp3  RSS MiB  bin KiB
  ------------------------------------------------------------------------------------------------
  cp3        3/3    724.8    0.11    0.22  20,019      1.0       3      baseline     10.9     8086
  js         3/3    120.8    0.21    0.37  17,872      2.1       0  1.12x slower     59.3        -
  java       3/3    296.0    0.59    1.23  15,496     36.6       0  1.29x slower    358.1        4
  rust       3/3     61.0    0.16    0.28  13,128     15.9       0  1.52x slower      5.3      860
  python     3/3    168.5    0.18    0.56  11,450     33.9       0  1.75x slower     24.3        -
  cpp        3/3     55.1    0.15    0.38  10,912      0.4       0  1.83x slower      5.8       64
  go         3/3     43.8    0.25    0.49  10,770     16.3       0  1.86x slower     20.8     6162
  goose      0/0        -       -       -  no run        -       0             -        -        -
    x goose  build failed: C:\Users\Krishnesh\dev\cp3\benchmarks\cases\network\static-files\goose\main.goose:24: error: cannot
             find the module net, looked for
```
<!-- test:static-files:end -->

<!-- test:actor-broadcast:start -->
### actor-broadcast
_Updated 2026-12-12T21:41:36 by `python benchmarks/runner/run_benchmark.py --only actor-broadcast --reps 5`._

```text
  * actor-broadcast  expected = 30000
540893951 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms   CV%         vs cp3  RSS MiB  bin KiB
  -------------------------------------------------------------------------
  cp3         136.4    132.6   444.2  60.9       baseline      6.9      573
  go          213.3    206.6   499.3  47.4   1.56x slower      7.7     1754
  goose       389.8    305.8   431.6  12.4   2.86x slower      4.5       58
  java        520.1    514.9   526.1   0.9   3.81x slower     64.7        3
  js          521.3    513.6   538.4   2.0   3.82x slower     54.8        -
  python     2828.4   2800.4  2945.6   2.1  20.74x slower     23.2        -
    +  output verified: 6/6 match oracle '30000\n540893951'
```
<!-- test:actor-broadcast:end -->

<!-- test:actor-mailbox:start -->
### actor-mailbox
_Updated 2026-12-12T22:16:47 by `python benchmarks/runner/run_benchmark.py --only actor-mailbox --reps 5`._

```text
  * actor-mailbox  expected = 256000
1280214994
2744000 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%         vs cp3  RSS MiB  bin KiB
  --------------------------------------------------------------------------
  go          22.71    22.26   40.83   32.1   1.36x faster      7.9     1755
  rust        24.76    22.14   88.33   79.1   1.25x faster      8.0      840
  goose       28.31    23.44   41.85   24.6   1.09x faster      6.4       57
  cp3         30.98    28.41   354.5  114.0       baseline     10.0      578
  cpp         32.46    28.63   41.55   17.7   1.05x slower      7.5       21
  java        125.6    122.8   130.9    2.4   4.05x slower     48.9        1
  js          169.0    155.9   171.3    4.5   5.45x slower     72.0        -
  python     1630.6   1609.3  1634.3    0.7  52.63x slower     34.0        -
    +  output verified: 8/8 match oracle '256000\n1280214994\n2744000'

gate: BIG WARN (fix this): actor-mailbox: cp3 31 ms is 1.25x rust (25 ms), tripwire 1.20x
gate: BIG WARN (fix this): actor-mailbox: cp3 31 ms is 1.36x go (23 ms), tripwire 1.00x
```
<!-- test:actor-mailbox:end -->

<!-- test:actor-ping-pong:start -->
### actor-ping-pong
_Updated 2026-12-13T11:09:06 by `python benchmarks/runner/run_benchmark.py --only actor-ping-pong --reps 5`._

```text
  * actor-ping-pong  expected = 250373033
750000 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms   CV%         vs cp3  RSS MiB  bin KiB
  -------------------------------------------------------------------------
  js          220.4    208.7   245.1   6.5   1.53x faster     42.5        -
  cp3         338.2    334.0   556.9  25.5       baseline      6.8      572
  rust        494.0    422.7   668.1  18.8   1.46x slower      4.8      849
  go          497.0    480.1   817.0  26.0   1.47x slower      6.1     1751
  goose       509.9    497.8   598.9   7.8   1.51x slower      4.8       57
  java        755.4    724.7   795.2   3.7   2.23x slower    107.0        2
  python     6750.0   6692.8  6858.0   1.1  19.96x slower     22.6        -
  cpp        7450.0   6979.6  7518.7   3.2  22.03x slower      5.1       22
    +  output verified: 8/8 match oracle '250373033\n750000'

gate: BIG WARN (fix this): actor-ping-pong: cp3 338 ms is 1.53x js (220 ms), tripwire 1.00x
```
<!-- test:actor-ping-pong:end -->

<!-- test:async-cancellation:start -->
### async-cancellation
_Updated 2026-12-12T19:58:19 by `python benchmarks/runner/run_benchmark.py --only async-cancellation --reps 5`._

```text
  * async-cancellation  expected = fired_sum=625000000
cancelled=25000
finally=50000 | cross-language checksum | median/best/p9..
  lang    median ms  best ms  p95 ms   CV%        vs cp3  RSS MiB  bin KiB
  ------------------------------------------------------------------------
  cp3         643.6    622.2  1306.8  38.8      baseline    103.2     7552
  js          801.9    763.9   906.5   6.7  1.25x slower    307.4        -
  go          821.4    818.1  1128.1  15.5  1.28x slower    467.3     1900
  python     1032.0   1014.6  1147.3   5.2  1.60x slower    113.7        -
  java       1637.7   1596.1  1754.4   4.2  2.54x slower    245.5        3
    +  output verified: 5/5 match oracle 'fired_sum=625000000\ncancelled=25000\nfinally=50000'
```
<!-- test:async-cancellation:end -->

<!-- test:async-fanout:start -->
### async-fanout
_Updated 2026-12-12T23:08:32 by `python benchmarks/runner/run_benchmark.py --only async-fanout --reps 5`._

```text
  * async-fanout  expected = 99898 | 10,000-timer fan-out joined at once, then 10,000 chained awaits | median/best/p95 ms; CV =..
  lang    median ms  best ms   p95 ms    CV%         vs cp3  RSS MiB  bin KiB
  ---------------------------------------------------------------------------
  cp3         29.79    18.45    350.9  121.1       baseline     10.7      930
  go          43.23    37.03    270.7  116.9   1.45x slower     12.5     1760
  js          109.3    89.31    156.7   25.6   3.67x slower     65.2        -
  java        238.1    212.7    535.9   44.1   7.99x slower     92.3        3
  python      298.8    230.6  33008.5  213.2  10.03x slower     35.1        -
    +  output verified: 5/5 match oracle '99898'
```
<!-- test:async-fanout:end -->

<!-- test:async-task-churn:start -->
### async-task-churn
_Updated 2026-12-10T09:31:15 by `python benchmarks/runner/run_benchmark.py --only sse-stream-parser,json-stream-incremental,http-client-concurrent,prompt-context-builder,tokenizer-bpe,json-schema-validation,tool-dispatch,context-deduplication,embedding-cosine-search,binary-serialization,async-task-density,async-task-churn,state-hibernate-resume,actor-mailbox,actor-ping-pong,actor-broadcast,recursive-task-spawn,dag-scheduler,worker-transfer,durable-checkpoint,subprocess-streaming,runtime-soak,promise-chain,async-frame-capture,refcount-churn,cyclic-object-graph,zero-copy-buffer-slice,bounded-async-queue,async-cancellation,timer-density --reps 1`._

```text
  * async-task-churn  expected = 242898696 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms   best ms    p95 ms  CV%          vs cp3  RSS MiB  bin KiB
  ----------------------------------------------------------------------------
  cp3         575.7     575.7     575.7    -        baseline    167.3      573
  js          914.6     914.6     914.6    -    1.59x slower     47.9        -
  go         1348.0    1348.0    1348.0    -    2.34x slower     14.5     1752
  java      34717.3   34717.3   34717.3    -   60.30x slower    272.6        2
  python   270465.6  270465.6  270465.6    -  469.79x slower     22.3        -
    +  output verified: 5/5 match oracle '242898696'
```
<!-- test:async-task-churn:end -->

<!-- test:backtracking:start -->
### backtracking
_Updated 2026-12-12T23:09:02 by `python benchmarks/runner/run_benchmark.py --only backtracking --reps 5`._

```text
  * backtracking  expected = 14200
27860 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%        vs cp3  RSS MiB  bin KiB
  -------------------------------------------------------------------------
  go          60.70    58.99   431.0  121.1  1.40x faster      6.1     1754
  rust        61.86    61.17   230.0   79.0  1.37x faster      4.7      841
  goose       71.30    68.06   171.2   49.0  1.19x faster      4.8       59
  cpp         76.12    61.65   106.4   23.6  1.12x faster      4.7       21
  cp3         85.04    81.06   433.0   84.2      baseline      6.7      539
  js          132.4    127.7   155.1    8.2  1.56x slower     52.8        -
  java        135.2    126.9   164.8   10.9  1.59x slower     37.8        2
  python      636.1    623.9   653.6    2.1  7.48x slower     11.3        -
    +  output verified: 8/8 match oracle '14200\n27860'

gate: WARN backtracking: cp3 85 ms is 1.12x cpp (76 ms), watch 1.05x
gate: BIG WARN (fix this): backtracking: cp3 85 ms is 1.37x rust (62 ms), tripwire 1.20x
gate: BIG WARN (fix this): backtracking: cp3 85 ms is 1.40x go (61 ms), tripwire 1.00x
```
<!-- test:backtracking:end -->

<!-- test:binary-search-heap:start -->
### binary-search-heap
_Updated 2026-12-13T16:27:02 by `python benchmarks/runner/run_benchmark.py --only sort-comparator,dp-algorithms,fannkuch-redux,avl-tree,bst-ops,parent-tree,binary-search-heap,tree-walk,records,spectral-norm,embedding-cosine-search,particles,nbody,sum-array,typed-array-sum,binary-serialization,json-parse-large,json-roundtrip,json-stream-incremental,json-schema-validation,regex-redux,regex-scan,fasta,tokenizer-bpe,base64-hex,string-builder,os-probe,path-join,buffer-copy,prompt-context-builder,subprocess-streaming,state-hibernate-resume,map-churn,small-map-churn,set-growth,ordered-map-churn,zero-copy-buffer-slice,hello-world,tool-dispatch,sieve,string-churn,array-sort,array-parallel-sort --reps 5 --hello-reps 15 --cp3c build/windows-release/bin/cp3c.exe --results C:\Users\KRISHN~1\AppData\Local\Temp\cp3-bench-all`._

```text
  ◆ binary-search-heap  expected = 20000
28904 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms    p95 ms    CV%         vs cp3  RSS MiB  bin KiB
  ────────────────────────────────────────────────────────────────────────────
  goose       52.21    50.87     79.25   21.4   1.72x faster     11.5       61
  cpp         70.03    69.22     126.0   30.8   1.29x faster     13.5       25
  rust        72.17    72.03     199.9   58.4   1.25x faster     13.3      845
  go          78.35    76.51     263.6   72.5   1.15x faster     16.3     1756
  cp3         90.02    86.85  223130.4  223.1       baseline     17.9      527
  js          224.2    223.0     230.5    1.5   2.49x slower     68.0        -
  java        296.8    295.7     300.4    0.7   3.30x slower    118.0        5
  python     1544.4   1521.5    1565.6    1.1  17.16x slower     40.9        -
    ✓  output verified: 8/8 match oracle '20000\n28904'

gate: BIG WARN (fix this): binary-search-heap: cp3 90 ms is 1.29x cpp (70 ms), tripwire 1.20x
gate: BIG WARN (fix this): binary-search-heap: cp3 90 ms is 1.25x rust (72 ms), tripwire 1.20x
gate: BIG WARN (fix this): binary-search-heap: cp3 90 ms is 1.15x go (78 ms), tripwire 1.00x
```
<!-- test:binary-search-heap:end -->

<!-- test:bounded-async-queue:start -->
### bounded-async-queue
_Updated 2026-12-13T11:07:25 by `python benchmarks/runner/run_benchmark.py --only bounded-async-queue --reps 5`._

```text
  * bounded-async-queue  expected = 1000000
499999500000 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms   CV%        vs cp3  RSS MiB  bin KiB
  ------------------------------------------------------------------------
  go          178.3    169.9   391.1  44.1  2.14x faster      6.4     1774
  js          295.3    278.9   320.6   5.6  1.29x faster     45.4        -
  cp3         382.3    374.4   675.0  28.9      baseline      6.8      596
  goose       469.6    438.9   552.1   8.8  1.23x slower      4.5       58
  java        531.3    497.6   583.7   6.4  1.39x slower     40.4        3
  rust        678.0    614.0   830.0  11.5  1.77x slower      6.5      860
  cpp         704.5    691.2   812.5   6.7  1.84x slower      5.2       25
  python      843.4    841.4  1034.2   9.7  2.21x slower     22.7        -
    +  output verified: 8/8 match oracle '1000000\n499999500000'

gate: BIG WARN (fix this): bounded-async-queue: cp3 382 ms is 2.14x go (178 ms), tripwire 1.00x
gate: BIG WARN (fix this): bounded-async-queue: cp3 382 ms is 1.29x js (295 ms), tripwire 1.00x
```
<!-- test:bounded-async-queue:end -->

<!-- test:callback-emitter:start -->
### callback-emitter
_Updated 2026-12-12T23:13:32 by `python benchmarks/runner/run_benchmark.py --only callback-emitter --reps 5`._

```text
  * callback-emitter  expected = 20000
30895 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms   CV%        vs cp3  RSS MiB  bin KiB
  ------------------------------------------------------------------------
  goose       118.9    114.8   227.0  34.6  2.74x faster      4.9       57
  cpp         123.6    115.2   172.7  17.9  2.64x faster      5.9       21
  rust        158.4    146.0   267.2  28.0  2.06x faster      5.9      841
  go          176.0    147.2   382.0  45.3  1.85x faster      7.2     1752
  java        232.5    220.1   240.2   3.8  1.40x faster     40.4        2
  cp3         325.9    308.3   591.8  30.5      baseline      9.0      530
  js          364.5    352.6   389.1   4.2  1.12x slower     61.7        -
  python     2769.2   2482.4  3481.3  13.9  8.50x slower     17.4        -
    +  output verified: 8/8 match oracle '20000\n30895'

gate: BIG WARN (fix this): callback-emitter: cp3 326 ms is 2.64x cpp (124 ms), tripwire 1.20x
gate: BIG WARN (fix this): callback-emitter: cp3 326 ms is 2.06x rust (158 ms), tripwire 1.20x
gate: BIG WARN (fix this): callback-emitter: cp3 326 ms is 1.85x go (176 ms), tripwire 1.00x
gate: BIG WARN (fix this): callback-emitter: cp3 326 ms is 1.40x java (232 ms), tripwire 1.00x
```
<!-- test:callback-emitter:end -->

<!-- test:closure-capture:start -->
### closure-capture
_Updated 2026-12-12T23:15:35 by `python benchmarks/runner/run_benchmark.py --only closure-capture --reps 5`._

```text
  * closure-capture  expected = 16666688333331 998521500000 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%         vs cp3  RSS MiB  bin KiB
  --------------------------------------------------------------------------
  rust        29.55    25.56   126.7   92.9   1.07x faster      4.8      840
  cp3         31.53    27.19   269.5  108.8       baseline      6.7      528
  go          56.07    36.66   271.4  104.5   1.78x slower      6.2     1752
  cpp         92.91    88.83   142.5   21.3   2.95x slower    182.8       21
  java        156.4    152.3   170.0    4.3   4.96x slower     78.7        2
  js          846.0    830.7   928.4    5.1  26.83x slower    310.1        -
  python     1539.1   1515.9  1587.9    1.9  48.81x slower     11.3        -
    +  output verified: 7/7 match oracle '16666688333331 998521500000'

gate: WARN closure-capture: cp3 32 ms is 1.07x rust (30 ms), watch 1.05x
```
<!-- test:closure-capture:end -->

<!-- test:compute-multi:start -->
### compute-multi
_Updated 2026-12-12T23:16:11 by `python benchmarks/runner/run_benchmark.py --only compute-multi --reps 5`._

```text
  * compute-multi  expected = 131434424 (same total split across all cores) | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%         vs cp3  RSS MiB  bin KiB
  --------------------------------------------------------------------------
  rust        33.13    29.29   172.0   99.0   1.22x faster      5.1      848
  cpp         39.47    37.74   87.23   43.6   1.03x faster      5.5       21
  cp3         40.52    38.40   391.5  109.5       baseline      8.3      819
  go          44.75    42.66   309.5  121.5   1.10x slower      7.0     1760
  java        132.9    124.2   164.4   11.6   3.28x slower     41.2        1
  js          341.3    327.5   359.6    3.4   8.42x slower    296.4        -
  python     1498.7   1436.9  1786.3    9.2  36.99x slower     19.8        -
    +  output verified: 7/7 match oracle '131434424'

gate: WARN multi-core compute-multi: cp3 41 ms is 1.03x cpp (39 ms); multi-core rows must be faster than cpp (target < 1.00x)
gate: BIG WARN (fix this): compute-multi: cp3 41 ms is 1.22x rust (33 ms), tripwire 1.20x
```
<!-- test:compute-multi:end -->

<!-- test:compute-single:start -->
### compute-single
_Updated 2026-12-09T17:03:32 by `python benchmarks/runner/run_benchmark.py --only compute-single,hello-world,string-churn,dev-reload,array-parallel-sort,health-server,json-post-route --reps 1 --hello-reps 2 --seconds 2 --latency 20 --warmup 10`._

```text
  * compute-single  expected = 131434424 (total Collatz steps for 1..1,000,000) | median/best/p95 ms; CV = variation %
  lang    median ms  best ms   p95 ms  CV%         vs cp3  RSS MiB  bin KiB
  -------------------------------------------------------------------------
  cp3        1577.5   1577.5   1577.5    -       baseline      6.9      520
  js         1914.9   1914.9   1914.9    -   1.21x slower     37.1        -
  cpp        2130.7   2130.7   2130.7    -   1.35x slower      4.7       19
  java       2233.8   2233.8   2233.8    -   1.42x slower     38.7        1
  rust       2674.1   2674.1   2674.1    -   1.70x slower      6.4      838
  go        15109.9  15109.9  15109.9    -   9.58x slower      8.0     1754
  python    28098.4  28098.4  28098.4    -  17.81x slower     10.9        -
    +  output verified: 7/7 match oracle '131434424'
```
<!-- test:compute-single:end -->

<!-- test:compute-single-int:start -->
### compute-single-int
_Updated 2026-12-12T23:18:09 by `python benchmarks/runner/run_benchmark.py --only compute-single-int --reps 5`._

```text
  * compute-single-int  expected = 131434424 (total Collatz steps for 1..1,000,000) | median/best/p95 ms; CV = variation %
  lang    median ms  best ms   p95 ms   CV%         vs cp3  RSS MiB  bin KiB
  --------------------------------------------------------------------------
  rust        203.2    199.5    285.7  16.9   1.49x faster      4.7      838
  cpp         207.4    205.4    272.5  13.1   1.46x faster      4.7       19
  go          274.8    272.6    471.8  27.8   1.10x faster      6.1     1750
  cp3         303.1    285.9    571.3  33.2       baseline      6.6      517
  java        380.6    376.1    432.4   5.9   1.26x slower     38.8        1
  js         1541.1   1537.9   1546.2   0.2   5.09x slower     54.1        -
  python     9346.0   9299.8  17256.3  30.2  30.84x slower     11.0        -
    +  output verified: 7/7 match oracle '131434424'

gate: BIG WARN (fix this): compute-single-int: cp3 303 ms is 1.46x cpp (207 ms), tripwire 1.20x
gate: BIG WARN (fix this): compute-single-int: cp3 303 ms is 1.49x rust (203 ms), tripwire 1.20x
gate: BIG WARN (fix this): compute-single-int: cp3 303 ms is 1.10x go (275 ms), tripwire 1.00x
```
<!-- test:compute-single-int:end -->

<!-- test:dag-scheduler:start -->
### dag-scheduler
_Updated 2026-12-12T23:19:43 by `python benchmarks/runner/run_benchmark.py --only dag-scheduler --reps 5`._

```text
  * dag-scheduler  expected = 884640088
276470458 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms   CV%         vs cp3  RSS MiB  bin KiB
  -------------------------------------------------------------------------
  cp3         216.9    212.1   412.1  33.8       baseline     69.1      612
  go          277.8    274.6   577.6  39.7   1.28x slower     59.5     1761
  js          341.8    299.1   350.0   7.4   1.58x slower    291.2        -
  java       1138.7   1033.6  1508.2  18.0   5.25x slower    244.7        3
  python     4511.8   4231.5  4908.4   5.7  20.80x slower    110.0        -
    +  output verified: 5/5 match oracle '884640088\n276470458'
```
<!-- test:dag-scheduler:end -->

<!-- test:deep-recursion:start -->
### deep-recursion
_Updated 2026-12-12T23:20:07 by `python benchmarks/runner/run_benchmark.py --only deep-recursion --reps 5`._

```text
  * deep-recursion  expected = 292249866 | 5,000-deep recursion, 200 rounds | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%        vs cp3  RSS MiB  bin KiB
  -------------------------------------------------------------------------
  cpp         13.00    11.19   49.73   72.6  3.16x faster      3.3       19
  go          18.27    15.95   326.9  173.0  2.25x faster      6.0     1750
  rust        24.03     7.86   89.85  101.8  1.71x faster      3.8      838
  cp3         41.10    18.93   302.0  112.7      baseline      6.2      517
  js          65.79    61.94   79.95   11.8  1.60x slower     55.3        -
  java        78.90    72.86   93.73   10.2  1.92x slower     39.0        1
  python      153.0    148.0   173.0    6.7  3.72x slower     11.8        -
    +  output verified: 7/7 match oracle '292249866'

gate: BIG WARN (fix this): deep-recursion: cp3 41 ms is 3.16x cpp (13 ms), tripwire 1.20x
gate: BIG WARN (fix this): deep-recursion: cp3 41 ms is 1.71x rust (24 ms), tripwire 1.20x
gate: BIG WARN (fix this): deep-recursion: cp3 41 ms is 2.25x go (18 ms), tripwire 1.00x
```
<!-- test:deep-recursion:end -->

<!-- test:dev-reload:start -->
### dev-reload
_Updated 2026-12-09T17:06:13 by `python benchmarks/runner/run_benchmark.py --only compute-single,hello-world,string-churn,dev-reload,array-parallel-sort,health-server,json-post-route --reps 1 --hello-reps 2 --seconds 2 --latency 20 --warmup 10`._

```text
  * dev-reload  expected = Hello, world! | one edit -> build -> rerun cycle; median/best/p95 across 2 alternating edits | media..
  lang    median ms  best ms  p95 ms   CV%         vs cp3  RSS MiB  bin KiB
  -------------------------------------------------------------------------
  python      77.87    59.61   96.12  33.2  46.12x faster        -        -
  js          79.75    75.76   83.73   7.1  45.03x faster        -        -
  java        716.1    667.1   765.1   9.7   5.02x faster        -        -
  rust        965.0    734.1  1195.9  33.8   3.72x faster        -        -
  cpp        1288.0   1214.1  1361.9   8.1   2.79x faster        -        -
  go         2829.3   2191.0  3467.6  31.9   1.27x faster        -        -
  cp3        3591.2   2057.2  5125.2  60.4       baseline        -        -
    +  output verified: 7/7 match oracle 'Hello, world!'

gate: BIG WARN (fix this): dev-reload: cp3 3591 ms is 2.79x cpp (1288 ms), tripwire 1.20x
gate: BIG WARN (fix this): dev-reload: cp3 3591 ms is 3.72x rust (965 ms), tripwire 1.20x
gate: BIG WARN (fix this): dev-reload: cp3 3591 ms is 1.27x go (2829 ms), tripwire 1.00x
gate: BIG WARN (fix this): dev-reload: cp3 3591 ms is 45.03x js (80 ms), tripwire 1.00x
gate: BIG WARN (fix this): dev-reload: cp3 3591 ms is 46.12x python (78 ms), tripwire 1.00x
gate: BIG WARN (fix this): dev-reload: cp3 3591 ms is 5.02x java (716 ms), tripwire 1.00x
```
<!-- test:dev-reload:end -->

<!-- test:dp-algorithms:start -->
### dp-algorithms
_Updated 2026-12-13T16:10:58 by `python benchmarks/runner/run_benchmark.py --only sort-comparator,dp-algorithms,fannkuch-redux,avl-tree,bst-ops,parent-tree,binary-search-heap,tree-walk,records,spectral-norm,embedding-cosine-search,particles,nbody,sum-array,typed-array-sum,binary-serialization,json-parse-large,json-roundtrip,json-stream-incremental,json-schema-validation,regex-redux,regex-scan,fasta,tokenizer-bpe,base64-hex,string-builder,os-probe,path-join,buffer-copy,prompt-context-builder,subprocess-streaming,state-hibernate-resume,map-churn,small-map-churn,set-growth,ordered-map-churn,zero-copy-buffer-slice,hello-world,tool-dispatch,sieve,string-churn,array-sort,array-parallel-sort --reps 5 --hello-reps 15 --cp3c build/windows-release/bin/cp3c.exe --results C:\Users\KRISHN~1\AppData\Local\Temp\cp3-bench-all`._

```text
  ◆ dp-algorithms  expected = 4
22759 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%         vs cp3  RSS MiB  bin KiB
  ──────────────────────────────────────────────────────────────────────────
  rust        13.28    12.07   117.9  139.0   1.67x faster      8.0      843
  goose       14.24    13.82   69.65   98.4   1.56x faster      3.1       59
  go          16.86    15.88   263.7  167.3   1.32x faster     19.3     1752
  cpp         18.28    18.00   75.65   83.8   1.22x faster     11.1       22
  cp3         22.21    17.89   247.8  113.4       baseline     10.3      530
  js          92.42    90.87   96.51    2.7   4.16x slower     53.6        -
  java        94.47    92.91   112.3    8.2   4.25x slower     51.2        3
  python      498.5    492.4   635.8   11.8  22.44x slower     41.3        -
    ✓  output verified: 8/8 match oracle '4\n22759'

gate: BIG WARN (fix this): dp-algorithms: cp3 22 ms is 1.22x cpp (18 ms), tripwire 1.20x
gate: BIG WARN (fix this): dp-algorithms: cp3 22 ms is 1.67x rust (13 ms), tripwire 1.20x
gate: BIG WARN (fix this): dp-algorithms: cp3 22 ms is 1.32x go (17 ms), tripwire 1.00x
```
<!-- test:dp-algorithms:end -->

<!-- test:embedding-cosine-search:start -->
### embedding-cosine-search
_Updated 2026-12-13T16:31:54 by `python benchmarks/runner/run_benchmark.py --only sort-comparator,dp-algorithms,fannkuch-redux,avl-tree,bst-ops,parent-tree,binary-search-heap,tree-walk,records,spectral-norm,embedding-cosine-search,particles,nbody,sum-array,typed-array-sum,binary-serialization,json-parse-large,json-roundtrip,json-stream-incremental,json-schema-validation,regex-redux,regex-scan,fasta,tokenizer-bpe,base64-hex,string-builder,os-probe,path-join,buffer-copy,prompt-context-builder,subprocess-streaming,state-hibernate-resume,map-churn,small-map-churn,set-growth,ordered-map-churn,zero-copy-buffer-slice,hello-world,tool-dispatch,sieve,string-churn,array-sort,array-parallel-sort --reps 5 --hello-reps 15 --cp3c build/windows-release/bin/cp3c.exe --results C:\Users\KRISHN~1\AppData\Local\Temp\cp3-bench-all`._

```text
  ◆ embedding-cosine-search  expected = 479892159 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%         vs cp3  RSS MiB  bin KiB
  ──────────────────────────────────────────────────────────────────────────
  rust        20.02    15.75   116.7  104.2   1.73x faster     12.6      841
  goose       22.92    18.65   64.26   64.0   1.51x faster     11.8       58
  cpp         27.05    21.31   83.70   70.9   1.28x faster     12.6       21
  go          28.10    24.50   239.2  136.1   1.24x faster     15.0     1751
  cp3         34.72    31.61   219.0   94.4       baseline     22.7      526
  js          92.07    90.59   116.2   12.1   2.65x slower     50.8        -
  java        122.8    105.6   183.6   24.0   3.54x slower     47.4        2
  python     1062.3   1047.8  1067.4    0.8  30.60x slower     50.8        -
    ✓  output verified: 8/8 match oracle '479892159'

gate: BIG WARN (fix this): embedding-cosine-search: cp3 35 ms is 1.28x cpp (27 ms), tripwire 1.20x
gate: BIG WARN (fix this): embedding-cosine-search: cp3 35 ms is 1.73x rust (20 ms), tripwire 1.20x
gate: BIG WARN (fix this): embedding-cosine-search: cp3 35 ms is 1.24x go (28 ms), tripwire 1.00x
```
<!-- test:embedding-cosine-search:end -->

<!-- test:exception-cost:start -->
### exception-cost
_Updated 2026-12-12T13:58:36 by `python benchmarks/runner/run_benchmark.py --only exception-cost --reps 5`._

```text
  * exception-cost  expected = 446742259 446742259 | 1,000,000 throw/catch vs sentinel-return iterations | median/best/p95 ms; ..
  lang    median ms  best ms  p95 ms   CV%        vs cp3  RSS MiB  bin KiB
  ------------------------------------------------------------------------
  java        260.9    258.9   285.7   4.9  2.28x faster    185.7        1
  python      382.8    380.4   416.3   3.9  1.55x faster     11.0        -
  cpp         588.4    581.3   670.0   6.3  1.01x faster      4.9       21
  cp3         593.9    582.7   909.4  21.1      baseline      6.9      524
  js         1936.7   1532.1  2009.5  10.4  3.26x slower     54.1        -
    +  output verified: 5/5 match oracle '446742259 446742259'

gate: BIG WARN (fix this): exception-cost: cp3 594 ms is 1.55x python (383 ms), tripwire 1.00x
gate: BIG WARN (fix this): exception-cost: cp3 594 ms is 2.28x java (261 ms), tripwire 1.00x
```
<!-- test:exception-cost:end -->

<!-- test:fannkuch-redux:start -->
### fannkuch-redux
_Updated 2026-12-13T16:21:43 by `python benchmarks/runner/run_benchmark.py --only sort-comparator,dp-algorithms,fannkuch-redux,avl-tree,bst-ops,parent-tree,binary-search-heap,tree-walk,records,spectral-norm,embedding-cosine-search,particles,nbody,sum-array,typed-array-sum,binary-serialization,json-parse-large,json-roundtrip,json-stream-incremental,json-schema-validation,regex-redux,regex-scan,fasta,tokenizer-bpe,base64-hex,string-builder,os-probe,path-join,buffer-copy,prompt-context-builder,subprocess-streaming,state-hibernate-resume,map-churn,small-map-churn,set-growth,ordered-map-churn,zero-copy-buffer-slice,hello-world,tool-dispatch,sieve,string-churn,array-sort,array-parallel-sort --reps 5 --hello-reps 15 --cp3c build/windows-release/bin/cp3c.exe --results C:\Users\KRISHN~1\AppData\Local\Temp\cp3-bench-all`._

```text
  ◆ fannkuch-redux  expected = 51
1648 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms   best ms    p95 ms  CV%         vs cp3  RSS MiB  bin KiB
  ───────────────────────────────────────────────────────────────────────────
  goose      2283.3    2276.4    2346.8  1.3   1.08x faster      4.4       58
  cpp        2324.7    2319.9    2391.6  1.3   1.06x faster      4.7       21
  cp3        2456.2    2452.6    2661.2  3.6       baseline      6.9      530
  rust       2497.8    2494.0    2640.1  2.5   1.02x slower      6.4      840
  go         2591.5    2578.6    2785.9  3.3   1.06x slower      7.9     1751
  java       2854.8    2593.3    2874.3  5.4   1.16x slower     40.3        1
  js         3820.9    3804.2    3830.5  0.3   1.56x slower     40.1        -
  python   106453.5  106356.7  110503.2  1.7  43.34x slower     11.1        -
    ✓  output verified: 8/8 match oracle '51\n1648'

gate: WARN fannkuch-redux: cp3 2456 ms is 1.06x cpp (2325 ms), watch 1.05x
```
<!-- test:fannkuch-redux:end -->

<!-- test:fasta:start -->
### fasta
_Updated 2026-12-13T16:36:02 by `python benchmarks/runner/run_benchmark.py --only sort-comparator,dp-algorithms,fannkuch-redux,avl-tree,bst-ops,parent-tree,binary-search-heap,tree-walk,records,spectral-norm,embedding-cosine-search,particles,nbody,sum-array,typed-array-sum,binary-serialization,json-parse-large,json-roundtrip,json-stream-incremental,json-schema-validation,regex-redux,regex-scan,fasta,tokenizer-bpe,base64-hex,string-builder,os-probe,path-join,buffer-copy,prompt-context-builder,subprocess-streaming,state-hibernate-resume,map-churn,small-map-churn,set-growth,ordered-map-churn,zero-copy-buffer-slice,hello-world,tool-dispatch,sieve,string-churn,array-sort,array-parallel-sort --reps 5 --hello-reps 15 --cp3c build/windows-release/bin/cp3c.exe --results C:\Users\KRISHN~1\AppData\Local\Temp\cp3-bench-all`._

```text
  ◆ fasta  expected = 750000
1919 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%         vs cp3  RSS MiB  bin KiB
  ──────────────────────────────────────────────────────────────────────────
  rust        17.82    16.84   167.6  141.5   1.58x faster      7.2      840
  cpp         20.14    19.64   92.08   92.1   1.39x faster      6.1       21
  goose       20.32    18.79   100.2  100.4   1.38x faster     10.6       57
  go          21.05    18.77   329.6  168.4   1.33x faster      9.0     1752
  cp3         28.07    22.06   263.5  109.5       baseline     12.2      516
  java        100.3    89.98   131.4   17.4   3.57x slower     41.0        1
  js          169.4    160.8   185.1    5.4   6.04x slower     63.3        -
  python      329.9    323.6   360.8    4.4  11.75x slower     20.0        -
    ✓  output verified: 8/8 match oracle '750000\n1919'

gate: BIG WARN (fix this): fasta: cp3 28 ms is 1.39x cpp (20 ms), tripwire 1.20x
gate: BIG WARN (fix this): fasta: cp3 28 ms is 1.58x rust (18 ms), tripwire 1.20x
gate: BIG WARN (fix this): fasta: cp3 28 ms is 1.33x go (21 ms), tripwire 1.00x
```
<!-- test:fasta:end -->

<!-- test:generics-mono:start -->
### generics-mono
_Updated 2026-12-03T23:43:24 by `python benchmarks/runner/run_benchmark.py --reps 10 --seconds 10`._

```text
  ◆ generics-mono  expected = 998986007 998986007 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%         vs cp3  RSS MiB  bin KiB
  ──────────────────────────────────────────────────────────────────────────
  go          24.45    23.94   262.6  156.3   1.25x faster      5.8     1750
  rust        26.57    26.10   249.6  143.2   1.15x faster      4.2      839
  cpp         26.74    24.93   98.85   63.6   1.14x faster      4.6       22
  cp3         30.49    27.35   212.0  113.2       baseline      6.3      512
  js          84.91    81.54   88.75    3.0   2.78x slower     40.6        -
  java        113.1    101.0   128.2    8.1   3.71x slower     52.1        2
  python      624.5    618.4   669.1    3.0  20.48x slower     11.2        -
    ✓  output verified: 7/7 match oracle '998986007 998986007'

gate: WARN generics-mono: cp3 30 ms is 1.14x cpp (27 ms), watch 1.05x
gate: WARN generics-mono: cp3 30 ms is 1.15x rust (27 ms), watch 1.05x
gate: BIG WARN (fix this): generics-mono: cp3 30 ms is 1.25x go (24 ms), tripwire 1.00x
```
<!-- test:generics-mono:end -->

<!-- test:giant-repo-dev-reload:start -->
### giant-repo-dev-reload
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
<!-- test:giant-repo-dev-reload:end -->

<!-- test:hello-world:start -->
### hello-world
_Updated 2026-12-13T16:43:04 by `python benchmarks/runner/run_benchmark.py --only sort-comparator,dp-algorithms,fannkuch-redux,avl-tree,bst-ops,parent-tree,binary-search-heap,tree-walk,records,spectral-norm,embedding-cosine-search,particles,nbody,sum-array,typed-array-sum,binary-serialization,json-parse-large,json-roundtrip,json-stream-incremental,json-schema-validation,regex-redux,regex-scan,fasta,tokenizer-bpe,base64-hex,string-builder,os-probe,path-join,buffer-copy,prompt-context-builder,subprocess-streaming,state-hibernate-resume,map-churn,small-map-churn,set-growth,ordered-map-churn,zero-copy-buffer-slice,hello-world,tool-dispatch,sieve,string-churn,array-sort,array-parallel-sort --reps 5 --hello-reps 15 --cp3c build/windows-release/bin/cp3c.exe --results C:\Users\KRISHN~1\AppData\Local\Temp\cp3-bench-all`._

```text
  ◆ hello-world  expected = Hello, world! | spawn -> exit wall time; 15 runs | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%        vs cp3  RSS MiB  bin KiB
  ─────────────────────────────────────────────────────────────────────────
  rust        10.54     8.20   13.54  199.8  1.40x faster      4.7      838
  cpp         12.56    10.53   15.52  103.9  1.18x faster      4.7       19
  cp3         14.79    12.14   170.3  178.5      baseline      6.2      498
  go          19.86    12.30   30.05  216.2  1.34x slower      6.0     1750
  python      49.86    34.73   63.69   24.4  3.37x slower     11.0        -
  java        83.52    68.47   100.5   13.9  5.65x slower     39.1        0
  js          86.49    60.16   101.8   19.7  5.85x slower     40.7        -
    ✓  output verified: 7/7 match oracle 'Hello, world!'

gate: WARN hello-world: cp3 15 ms is 1.18x cpp (13 ms), watch 1.05x
gate: BIG WARN (fix this): hello-world: cp3 15 ms is 1.40x rust (11 ms), tripwire 1.20x
```
<!-- test:hello-world:end -->

<!-- test:interface-dispatch:start -->
### interface-dispatch
_Updated 2026-12-13T10:28:25 by `python benchmarks/runner/run_benchmark.py --only interface-dispatch --reps 5`._

```text
  * interface-dispatch  expected = 37999986 66000000 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%         vs cp3  RSS MiB  bin KiB
  --------------------------------------------------------------------------
  go          53.92    50.57   313.8  110.7   1.95x faster     63.8     1754
  cp3         105.1    94.37   394.0   70.0       baseline    159.4      524
  rust        137.3    132.9   236.5   27.8   1.31x slower     91.3      840
  cpp         154.1    149.2   210.7   15.6   1.47x slower    111.6       22
  java        205.2    198.0   230.0    5.8   1.95x slower    154.6        2
  js          608.1    573.9   666.7    6.6   5.78x slower    391.0        -
  python     1677.4   1667.2  1754.8    2.1  15.96x slower    237.1        -
    +  output verified: 7/7 match oracle '37999986 66000000'

gate: BIG WARN (fix this): interface-dispatch: cp3 105 ms is 1.95x go (54 ms), tripwire 1.00x
```
<!-- test:interface-dispatch:end -->

<!-- test:iterators-generators:start -->
### iterators-generators
_Updated 2026-12-12T23:49:12 by `python benchmarks/runner/run_benchmark.py --only iterators-generators --reps 5`._

```text
  * iterators-generators  expected = 742858
28501 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%         vs cp3  RSS MiB  bin KiB
  --------------------------------------------------------------------------
  rust        13.39    13.25   165.0  155.4   1.42x faster      8.6      839
  goose       16.97    15.38   68.87   83.4   1.12x faster      8.0       57
  cpp         18.50    16.59   59.63   68.9   1.03x faster      8.0       20
  cp3         19.00    18.20   266.0  117.8       baseline     10.2      530
  go          25.34    20.92   351.2  161.6   1.33x slower     10.7     1752
  java        84.55    79.71   104.3   11.3   4.45x slower     43.2        1
  js          149.3    138.4   183.1   11.9   7.86x slower     65.6        -
  python      373.2    364.9   402.2    3.8  19.65x slower     34.9        -
    +  output verified: 8/8 match oracle '742858\n28501'

gate: BIG WARN (fix this): iterators-generators: cp3 19 ms is 1.42x rust (13 ms), tripwire 1.20x
```
<!-- test:iterators-generators:end -->

<!-- test:k-nucleotide:start -->
### k-nucleotide
_Updated 2026-12-13T11:06:19 by `python benchmarks/runner/run_benchmark.py --only k-nucleotide --reps 5`._

```text
  * k-nucleotide  expected = 200000
32755 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%         vs cp3  RSS MiB  bin KiB
  --------------------------------------------------------------------------
  rust        10.47    10.02   150.2  162.8   1.41x faster      2.1      840
  go          12.59    12.09   307.7  183.9   1.18x faster      7.7     1751
  cp3         14.80    13.24   287.6  128.3       baseline      6.6      529
  goose       18.74    13.80   96.19  106.3   1.27x slower      5.8       57
  cpp         21.68    17.59   77.89   82.9   1.46x slower      5.8       20
  java        94.42    93.62   106.2    5.6   6.38x slower     40.0        1
  js          99.30    95.20   108.0    4.9   6.71x slower     46.3        -
  python      283.3    256.3   321.1    9.8  19.14x slower     12.6        -
    +  output verified: 8/8 match oracle '200000\n32755'

gate: BIG WARN (fix this): k-nucleotide: cp3 15 ms is 1.41x rust (10 ms), tripwire 1.20x
gate: BIG WARN (fix this): k-nucleotide: cp3 15 ms is 1.18x go (13 ms), tripwire 1.00x
```
<!-- test:k-nucleotide:end -->

<!-- test:mandelbrot:start -->
### mandelbrot
_Updated 2026-12-12T23:50:22 by `python benchmarks/runner/run_benchmark.py --only mandelbrot --reps 5`._

```text
  * mandelbrot  expected = 600
3284 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%         vs cp3  RSS MiB  bin KiB
  --------------------------------------------------------------------------
  go          33.22    32.18   394.9  153.8   1.02x faster      6.0     1750
  cp3         33.91    31.95   271.8  101.3       baseline      6.6      518
  rust        34.66    31.05   195.3  110.7   1.02x slower      4.7      838
  goose       35.18    32.38   114.1   69.3   1.04x slower      4.3       57
  cpp         35.99    34.37   106.7   63.9   1.06x slower      4.7       19
  js          87.82    86.34   89.05    1.2   2.59x slower     43.0        -
  java        115.1    100.6   148.7   15.1   3.39x slower     38.9        1
  python     1157.2   1123.9  1160.4    1.3  34.13x slower     11.0        -
    +  output verified: 8/8 match oracle '600\n3284'

gate: BIG WARN (fix this): mandelbrot: cp3 34 ms is 1.02x go (33 ms), tripwire 1.00x
```
<!-- test:mandelbrot:end -->

<!-- test:map-filter-reduce:start -->
### map-filter-reduce
_Updated 2026-12-13T09:18:04 by `python benchmarks/runner/run_benchmark.py --only map-filter-reduce --reps 5`._

```text
  * map-filter-reduce  expected = 1000000
39277 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%         vs cp3  RSS MiB  bin KiB
  --------------------------------------------------------------------------
  goose       55.12    54.00   136.4   51.5   1.37x faster     23.1       57
  cpp         65.57    64.86   151.3   46.5   1.15x faster     25.0       21
  rust        66.44    66.23   218.8   70.4   1.13x faster     24.5      839
  go          74.82    70.50   415.5  104.9   1.01x faster     59.3     1751
  cp3         75.33    73.72   361.5   80.8       baseline     25.4      531
  java        161.4    160.2   168.6    2.2   2.14x slower    122.5        2
  js          317.1    313.8   389.5    9.6   4.21x slower    155.7        -
  python     1242.2   1219.3  1249.7    0.9  16.49x slower    123.3        -
    +  output verified: 8/8 match oracle '1000000\n39277'

gate: WARN map-filter-reduce: cp3 75 ms is 1.15x cpp (66 ms), watch 1.05x
gate: WARN map-filter-reduce: cp3 75 ms is 1.13x rust (66 ms), watch 1.05x
gate: BIG WARN (fix this): map-filter-reduce: cp3 75 ms is 1.01x go (75 ms), tripwire 1.00x
```
<!-- test:map-filter-reduce:end -->

<!-- test:matrix:start -->
### matrix
_Updated 2026-12-12T23:50:57 by `python benchmarks/runner/run_benchmark.py --only matrix --reps 5`._

```text
  * matrix  expected = 128
12922 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%         vs cp3  RSS MiB  bin KiB
  --------------------------------------------------------------------------
  rust        12.55    10.52   200.6  169.3   1.29x faster      4.8      839
  goose       13.27    12.69   95.37  123.0   1.22x faster      5.1       58
  cp3         16.15    15.53   307.7  124.3       baseline      5.8      540
  go          16.18    15.24   378.6  182.2   1.00x slower      6.6     1750
  cpp         17.23    14.71   97.35  110.4   1.07x slower      4.9       21
  js          83.58    70.81   107.8   17.2   5.18x slower     43.3        -
  java        107.8    93.57   124.8   12.6   6.68x slower     39.5        1
  python      501.5    493.4   551.1    4.5  31.05x slower     12.1        -
    +  output verified: 8/8 match oracle '128\n12922'

gate: BIG WARN (fix this): matrix: cp3 16 ms is 1.29x rust (13 ms), tripwire 1.20x
```
<!-- test:matrix:end -->

<!-- test:megamorphic-calls:start -->
### megamorphic-calls
_Updated 2026-12-12T23:51:17 by `python benchmarks/runner/run_benchmark.py --only megamorphic-calls --reps 5`._

```text
  * megamorphic-calls  expected = 200000
6693 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%        vs cp3  RSS MiB  bin KiB
  -------------------------------------------------------------------------
  goose       15.26    14.52   89.20  109.9  5.34x faster      2.6       58
  rust        32.68    31.41   182.3  107.1  2.49x faster     18.2      841
  go          35.45    27.41   399.2  153.1  2.30x faster     14.0     1756
  cpp         37.67    36.57   127.5   70.0  2.16x faster     20.1       23
  cp3         81.47    78.26   368.6   77.2      baseline     36.3      533
  java        96.74    89.82   99.02    4.4  1.19x slower     51.3        1
  js          114.6    100.3   124.2    9.6  1.41x slower     71.6        -
  python      199.8    191.8   234.2    8.0  2.45x slower     48.9        -
    +  output verified: 8/8 match oracle '200000\n6693'

gate: BIG WARN (fix this): megamorphic-calls: cp3 81 ms is 2.16x cpp (38 ms), tripwire 1.20x
gate: BIG WARN (fix this): megamorphic-calls: cp3 81 ms is 2.49x rust (33 ms), tripwire 1.20x
gate: BIG WARN (fix this): megamorphic-calls: cp3 81 ms is 2.30x go (35 ms), tripwire 1.00x
```
<!-- test:megamorphic-calls:end -->

<!-- test:nbody:start -->
### nbody
_Updated 2026-12-13T16:32:26 by `python benchmarks/runner/run_benchmark.py --only sort-comparator,dp-algorithms,fannkuch-redux,avl-tree,bst-ops,parent-tree,binary-search-heap,tree-walk,records,spectral-norm,embedding-cosine-search,particles,nbody,sum-array,typed-array-sum,binary-serialization,json-parse-large,json-roundtrip,json-stream-incremental,json-schema-validation,regex-redux,regex-scan,fasta,tokenizer-bpe,base64-hex,string-builder,os-probe,path-join,buffer-copy,prompt-context-builder,subprocess-streaming,state-hibernate-resume,map-churn,small-map-churn,set-growth,ordered-map-churn,zero-copy-buffer-slice,hello-world,tool-dispatch,sieve,string-churn,array-sort,array-parallel-sort --reps 5 --hello-reps 15 --cp3c build/windows-release/bin/cp3c.exe --results C:\Users\KRISHN~1\AppData\Local\Temp\cp3-bench-all`._

```text
  ◆ nbody  expected = 5
56247 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%         vs cp3  RSS MiB  bin KiB
  ──────────────────────────────────────────────────────────────────────────
  rust        17.93    17.27   126.7  123.5   1.73x faster      4.8      843
  cpp         24.08    22.11   65.52   57.9   1.29x faster      4.7       23
  goose       25.73    22.58   75.57   65.0   1.21x faster      4.4       59
  go          28.45    27.01   259.9  138.1   1.09x faster      6.3     1756
  cp3         31.10    28.45   192.8   93.4       baseline      6.7      540
  java        107.0    96.85   126.2   11.1   3.44x slower     39.4        3
  js          107.6    89.36   116.0   10.7   3.46x slower     42.9        -
  python     1100.3   1094.9  1160.5    2.5  35.38x slower     11.4        -
    ✓  output verified: 8/8 match oracle '5\n56247'

gate: BIG WARN (fix this): nbody: cp3 31 ms is 1.29x cpp (24 ms), tripwire 1.20x
gate: BIG WARN (fix this): nbody: cp3 31 ms is 1.73x rust (18 ms), tripwire 1.20x
gate: BIG WARN (fix this): nbody: cp3 31 ms is 1.09x go (28 ms), tripwire 1.00x
```
<!-- test:nbody:end -->

<!-- test:promise-chain:start -->
### promise-chain
_Updated 2026-12-12T19:57:24 by `python benchmarks/runner/run_benchmark.py --only promise-chain --reps 5`._

```text
  * promise-chain  expected = final=2000000
side=2000000 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms   CV%        vs cp3  RSS MiB  bin KiB
  ------------------------------------------------------------------------
  java        137.7    132.0   146.4   4.6  5.13x faster     98.7        2
  go          432.3    386.0   443.3   6.2  1.63x faster    220.7     1762
  rust        441.2    425.5   455.3   2.4  1.60x faster    372.3      844
  js          555.3    537.0   584.9   3.2  1.27x faster    449.3        -
  cpp         683.8    677.9   716.9   2.2  1.03x faster    254.5       47
  cp3         706.2    671.1   999.6  17.9      baseline    407.8      566
  python     2417.4   2342.7  2489.0   2.4  3.42x slower    501.8        -
    +  output verified: 7/7 match oracle 'final=2000000\nside=2000000'

gate: BIG WARN (fix this): promise-chain: cp3 706 ms is 1.60x rust (441 ms), tripwire 1.20x
gate: BIG WARN (fix this): promise-chain: cp3 706 ms is 1.63x go (432 ms), tripwire 1.00x
gate: BIG WARN (fix this): promise-chain: cp3 706 ms is 1.27x js (555 ms), tripwire 1.00x
gate: BIG WARN (fix this): promise-chain: cp3 706 ms is 5.13x java (138 ms), tripwire 1.00x
```
<!-- test:promise-chain:end -->

<!-- test:recursive-task-spawn:start -->
### recursive-task-spawn
_Updated 2026-12-10T09:34:01 by `python benchmarks/runner/run_benchmark.py --only sse-stream-parser,json-stream-incremental,http-client-concurrent,prompt-context-builder,tokenizer-bpe,json-schema-validation,tool-dispatch,context-deduplication,embedding-cosine-search,binary-serialization,async-task-density,async-task-churn,state-hibernate-resume,actor-mailbox,actor-ping-pong,actor-broadcast,recursive-task-spawn,dag-scheduler,worker-transfer,durable-checkpoint,subprocess-streaming,runtime-soak,promise-chain,async-frame-capture,refcount-churn,cyclic-object-graph,zero-copy-buffer-slice,bounded-async-queue,async-cancellation,timer-density --reps 1`._

```text
  * recursive-task-spawn  expected = phaseA=599700820
phaseB=0 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms  CV%        vs cp3  RSS MiB  bin KiB
  -----------------------------------------------------------------------
  cp3         289.3    289.3   289.3    -      baseline     62.4      574
  js          388.7    388.7   388.7    -  1.34x slower    167.3        -
  go          400.1    400.1   400.1    -  1.38x slower    254.5     1769
  java        458.5    458.5   458.5    -  1.58x slower    297.5        3
  python     1190.7   1190.7  1190.7    -  4.12x slower    150.6        -
    +  output verified: 5/5 match oracle 'phaseA=599700820\nphaseB=0'
```
<!-- test:recursive-task-spawn:end -->

<!-- test:regex-redux:start -->
### regex-redux
_Updated 2026-12-13T16:35:31 by `python benchmarks/runner/run_benchmark.py --only sort-comparator,dp-algorithms,fannkuch-redux,avl-tree,bst-ops,parent-tree,binary-search-heap,tree-walk,records,spectral-norm,embedding-cosine-search,particles,nbody,sum-array,typed-array-sum,binary-serialization,json-parse-large,json-roundtrip,json-stream-incremental,json-schema-validation,regex-redux,regex-scan,fasta,tokenizer-bpe,base64-hex,string-builder,os-probe,path-join,buffer-copy,prompt-context-builder,subprocess-streaming,state-hibernate-resume,map-churn,small-map-churn,set-growth,ordered-map-churn,zero-copy-buffer-slice,hello-world,tool-dispatch,sieve,string-churn,array-sort,array-parallel-sort --reps 5 --hello-reps 15 --cp3c build/windows-release/bin/cp3c.exe --results C:\Users\KRISHN~1\AppData\Local\Temp\cp3-bench-all`._

```text
  ◆ regex-redux  expected = 200000
12364 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%        vs cp3  RSS MiB  bin KiB
  ─────────────────────────────────────────────────────────────────────────
  goose       11.85    11.30   87.19  107.2  1.34x faster      7.1       57
  rust        13.25    12.29   200.2  165.3  1.19x faster      6.4      840
  go          14.38    13.75   335.2  183.1  1.10x faster      3.1     1752
  cpp         14.54    13.84   83.04  107.8  1.09x faster      2.1       22
  cp3         15.83    14.50   232.7  118.2      baseline      5.7      514
  java        81.54    77.46   93.87    9.5  5.15x slower     42.7        1
  js          97.58    94.34   101.3    2.6  6.17x slower     49.1        -
  python      152.4    150.1   181.4    8.4  9.63x slower     17.0        -
    ✓  output verified: 8/8 match oracle '200000\n12364'

gate: WARN regex-redux: cp3 16 ms is 1.09x cpp (15 ms), watch 1.05x
gate: WARN regex-redux: cp3 16 ms is 1.19x rust (13 ms), watch 1.05x
gate: BIG WARN (fix this): regex-redux: cp3 16 ms is 1.10x go (14 ms), tripwire 1.00x
```
<!-- test:regex-redux:end -->

<!-- test:reverse-complement:start -->
### reverse-complement
_Updated 2026-12-12T23:52:25 by `python benchmarks/runner/run_benchmark.py --only reverse-complement --reps 5`._

```text
  * reverse-complement  expected = 200000
41347 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%        vs cp3  RSS MiB  bin KiB
  -------------------------------------------------------------------------
  rust        10.29     9.70   120.4  153.3  1.86x faster      5.8      839
  cpp         12.91    12.25   88.14  120.1  1.48x faster      6.3       21
  goose       13.76    12.20   85.70  107.5  1.39x faster      5.4       57
  go          16.17    13.85   306.0  176.5  1.18x faster      5.2     1751
  cp3         19.13    13.76   354.1  129.8      baseline      5.9      528
  js          94.59    90.88   114.5   10.9  4.94x slower     43.5        -
  java        106.1    92.43   123.3   11.5  5.54x slower     39.8        1
  python      126.6    123.6   164.3   13.0  6.62x slower     15.4        -
    +  output verified: 8/8 match oracle '200000\n41347'

gate: BIG WARN (fix this): reverse-complement: cp3 19 ms is 1.48x cpp (13 ms), tripwire 1.20x
gate: BIG WARN (fix this): reverse-complement: cp3 19 ms is 1.86x rust (10 ms), tripwire 1.20x
gate: BIG WARN (fix this): reverse-complement: cp3 19 ms is 1.18x go (16 ms), tripwire 1.00x
```
<!-- test:reverse-complement:end -->

<!-- test:sieve:start -->
### sieve
_Updated 2026-12-13T16:43:47 by `python benchmarks/runner/run_benchmark.py --only sort-comparator,dp-algorithms,fannkuch-redux,avl-tree,bst-ops,parent-tree,binary-search-heap,tree-walk,records,spectral-norm,embedding-cosine-search,particles,nbody,sum-array,typed-array-sum,binary-serialization,json-parse-large,json-roundtrip,json-stream-incremental,json-schema-validation,regex-redux,regex-scan,fasta,tokenizer-bpe,base64-hex,string-builder,os-probe,path-join,buffer-copy,prompt-context-builder,subprocess-streaming,state-hibernate-resume,map-churn,small-map-churn,set-growth,ordered-map-churn,zero-copy-buffer-slice,hello-world,tool-dispatch,sieve,string-churn,array-sort,array-parallel-sort --reps 5 --hello-reps 15 --cp3c build/windows-release/bin/cp3c.exe --results C:\Users\KRISHN~1\AppData\Local\Temp\cp3-bench-all`._

```text
  ◆ sieve  expected = 348513
58728 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%         vs cp3  RSS MiB  bin KiB
  ──────────────────────────────────────────────────────────────────────────
  cp3         49.64    43.90   387.9  103.1       baseline     11.5      526
  rust        58.32    51.59   243.1   89.7   1.18x slower     42.8      839
  cpp         59.82    58.11   132.2   43.7   1.21x slower     42.8       20
  go          71.18    56.40   406.5  112.2   1.43x slower     45.4     1750
  goose       71.27    68.34   166.0   47.3   1.44x slower     42.5       57
  js          134.1    120.2   144.0    6.6   2.70x slower     60.2        -
  java        139.5    125.4   145.5    5.8   2.81x slower     77.7        1
  python      529.3    521.7   592.1    5.7  10.66x slower     49.2        -
    ✓  output verified: 8/8 match oracle '348513\n58728'
```
<!-- test:sieve:end -->

<!-- test:sort-comparator:start -->
### sort-comparator
_Updated 2026-12-13T16:10:44 by `python benchmarks/runner/run_benchmark.py --only sort-comparator,dp-algorithms,fannkuch-redux,avl-tree,bst-ops,parent-tree,binary-search-heap,tree-walk,records,spectral-norm,embedding-cosine-search,particles,nbody,sum-array,typed-array-sum,binary-serialization,json-parse-large,json-roundtrip,json-stream-incremental,json-schema-validation,regex-redux,regex-scan,fasta,tokenizer-bpe,base64-hex,string-builder,os-probe,path-join,buffer-copy,prompt-context-builder,subprocess-streaming,state-hibernate-resume,map-churn,small-map-churn,set-growth,ordered-map-churn,zero-copy-buffer-slice,hello-world,tool-dispatch,sieve,string-churn,array-sort,array-parallel-sort --reps 5 --hello-reps 15 --cp3c build/windows-release/bin/cp3c.exe --results C:\Users\KRISHN~1\AppData\Local\Temp\cp3-bench-all`._

```text
  ◆ sort-comparator  expected = 200000
54705 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms   CV%         vs cp3  RSS MiB  bin KiB
  ─────────────────────────────────────────────────────────────────────────
  rust        54.09    51.78   155.8  62.0   2.36x faster      6.2      841
  goose       57.48    56.44   106.6  31.0   2.22x faster      6.0       58
  cpp         60.50    53.14   151.8  55.4   2.11x faster      6.2       23
  go          70.48    68.32   304.0  89.7   1.81x faster      9.0     1752
  cp3         127.5    124.8   312.1  45.6       baseline      8.6      520
  java        190.1    188.3   203.6   3.3   1.49x slower     46.7        2
  js          203.4    201.3   209.5   1.6   1.60x slower     45.4        -
  python     1453.8   1396.4  1463.1   2.3  11.41x slower     26.5        -
    ✓  output verified: 8/8 match oracle '200000\n54705'

gate: BIG WARN (fix this): sort-comparator: cp3 127 ms is 2.11x cpp (60 ms), tripwire 1.20x
gate: BIG WARN (fix this): sort-comparator: cp3 127 ms is 2.36x rust (54 ms), tripwire 1.20x
gate: BIG WARN (fix this): sort-comparator: cp3 127 ms is 1.81x go (70 ms), tripwire 1.00x
```
<!-- test:sort-comparator:end -->

<!-- test:spectral-norm:start -->
### spectral-norm
_Updated 2026-12-13T16:31:35 by `python benchmarks/runner/run_benchmark.py --only sort-comparator,dp-algorithms,fannkuch-redux,avl-tree,bst-ops,parent-tree,binary-search-heap,tree-walk,records,spectral-norm,embedding-cosine-search,particles,nbody,sum-array,typed-array-sum,binary-serialization,json-parse-large,json-roundtrip,json-stream-incremental,json-schema-validation,regex-redux,regex-scan,fasta,tokenizer-bpe,base64-hex,string-builder,os-probe,path-join,buffer-copy,prompt-context-builder,subprocess-streaming,state-hibernate-resume,map-churn,small-map-churn,set-growth,ordered-map-churn,zero-copy-buffer-slice,hello-world,tool-dispatch,sieve,string-churn,array-sort,array-parallel-sort --reps 5 --hello-reps 15 --cp3c build/windows-release/bin/cp3c.exe --results C:\Users\KRISHN~1\AppData\Local\Temp\cp3-bench-all`._

```text
  ◆ spectral-norm  expected = 400
31062 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%         vs cp3  RSS MiB  bin KiB
  ──────────────────────────────────────────────────────────────────────────
  go          17.32    14.98   357.0  180.1   1.11x faster      6.2     1751
  rust        18.26    15.25   131.5  126.1   1.05x faster      4.8      839
  cp3         19.21    17.40   231.5  120.2       baseline      7.0      541
  goose       19.82    16.80   69.29   79.9   1.03x slower      4.4       58
  cpp         27.72    23.79   73.17   57.9   1.44x slower      4.7       20
  js          77.60    75.90   88.98    6.9   4.04x slower     42.9        -
  java        125.0    120.2   126.7    2.2   6.51x slower     39.2        1
  python      639.5    623.9   645.3    1.5  33.30x slower     11.8        -
    ✓  output verified: 8/8 match oracle '400\n31062'

gate: WARN spectral-norm: cp3 19 ms is 1.05x rust (18 ms), watch 1.05x
gate: BIG WARN (fix this): spectral-norm: cp3 19 ms is 1.11x go (17 ms), tripwire 1.00x
```
<!-- test:spectral-norm:end -->

<!-- test:timer-density:start -->
### timer-density
_Updated 2026-12-13T11:09:37 by `python benchmarks/runner/run_benchmark.py --only timer-density --reps 5`._

```text
  * timer-density  expected = fired=133333 sum=13333266667 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms   CV%        vs cp3  RSS MiB  bin KiB
  ------------------------------------------------------------------------
  go          575.7    567.2   846.8  19.2  1.01x faster     59.0     1770
  cp3         579.3    569.1   879.1  21.1      baseline     28.3      570
  js          642.4    633.2   672.5   2.6  1.11x slower     99.9        -
  java        701.2    680.3   706.9   1.5  1.21x slower     91.6        3
  python     1074.8   1041.2  1171.0   4.8  1.86x slower     80.2        -
    +  output verified: 5/5 match oracle 'fired=133333 sum=13333266667'

gate: BIG WARN (fix this): timer-density: cp3 579 ms is 1.01x go (576 ms), tripwire 1.00x
```
<!-- test:timer-density:end -->

<!-- test:tool-dispatch:start -->
### tool-dispatch
_Updated 2026-12-13T16:43:31 by `python benchmarks/runner/run_benchmark.py --only sort-comparator,dp-algorithms,fannkuch-redux,avl-tree,bst-ops,parent-tree,binary-search-heap,tree-walk,records,spectral-norm,embedding-cosine-search,particles,nbody,sum-array,typed-array-sum,binary-serialization,json-parse-large,json-roundtrip,json-stream-incremental,json-schema-validation,regex-redux,regex-scan,fasta,tokenizer-bpe,base64-hex,string-builder,os-probe,path-join,buffer-copy,prompt-context-builder,subprocess-streaming,state-hibernate-resume,map-churn,small-map-churn,set-growth,ordered-map-churn,zero-copy-buffer-slice,hello-world,tool-dispatch,sieve,string-churn,array-sort,array-parallel-sort --reps 5 --hello-reps 15 --cp3c build/windows-release/bin/cp3c.exe --results C:\Users\KRISHN~1\AppData\Local\Temp\cp3-bench-all`._

```text
  ◆ tool-dispatch  expected = 569382
30618
891420 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms   CV%         vs cp3  RSS MiB  bin KiB
  ─────────────────────────────────────────────────────────────────────────
  goose       85.73    82.44   130.2  21.6   1.39x faster      3.9       58
  cp3         119.5    116.2   458.1  69.6       baseline      7.0      788
  go          154.4    144.4   507.1  71.7   1.29x slower     11.1     1754
  cpp         163.5    159.1   209.4  12.4   1.37x slower      4.7       30
  rust        239.3    199.0   387.1  31.1   2.00x slower      4.4      847
  java        251.0    240.9   254.8   2.1   2.10x slower     85.9        3
  js          380.0    363.1   384.5   2.2   3.18x slower     60.0        -
  python     1863.5   1836.9  1910.3   1.5  15.60x slower     11.4        -
    ✓  output verified: 8/8 match oracle '569382\n30618\n891420'
```
<!-- test:tool-dispatch:end -->

<!-- test:worker-transfer:start -->
### worker-transfer
_Updated 2026-12-12T15:14:47 by `python benchmarks/runner/run_benchmark.py --only worker-transfer --reps 5`._

```text
  * worker-transfer  expected = 3200
117037 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms   CV%        vs cp3  RSS MiB  bin KiB
  ------------------------------------------------------------------------
  cpp         242.8    236.4   330.8  15.4         1.00x      5.4       34
  cp3         242.9    235.3   592.8  45.5      baseline      8.5      628
  rust        259.0    240.7   412.5  24.6  1.07x slower      5.1      891
  go          314.8    294.9   665.7  42.0  1.30x slower     16.9     1766
  java        516.2    477.9   523.0   3.6  2.13x slower    182.8        3
  goose       658.5    585.5   757.0   9.4  2.71x slower     15.2       61
  python     1196.8   1182.0  1260.1   2.5  4.93x slower     20.7        -
  js         1382.7   1328.1  1413.3   2.6  5.69x slower    168.6        -
    +  output verified: 8/8 match oracle '3200\n117037'
```
<!-- test:worker-transfer:end -->

<!-- test:array-growth:start -->
### array-growth
_Updated 2026-12-03T23:41:43 by `python benchmarks/runner/run_benchmark.py --reps 10 --seconds 10`._

```text
  ◆ array-growth  expected = 200000010000000 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms   CV%         vs cp3  RSS MiB  bin KiB
  ─────────────────────────────────────────────────────────────────────────
  cp3         80.95    77.34   314.4  75.0       baseline    158.7      513
  cpp         123.6    118.4   199.1  18.7   1.53x slower    261.3       23
  rust        143.0    137.2   351.0  40.4   1.77x slower    261.2      840
  go          216.9    197.2   626.4  49.7   2.68x slower    625.2     1750
  java        222.6    215.1   247.7   4.1   2.75x slower    554.8        1
  js          338.9    330.7   358.9   2.9   4.19x slower    363.4        -
  python     1735.5   1728.8  1829.0   1.7  21.44x slower    830.7        -
    ✓  output verified: 7/7 match oracle '200000010000000'
```
<!-- test:array-growth:end -->

<!-- test:array-parallel-sort:start -->
### array-parallel-sort
_Updated 2026-12-13T16:45:42 by `python benchmarks/runner/run_benchmark.py --only sort-comparator,dp-algorithms,fannkuch-redux,avl-tree,bst-ops,parent-tree,binary-search-heap,tree-walk,records,spectral-norm,embedding-cosine-search,particles,nbody,sum-array,typed-array-sum,binary-serialization,json-parse-large,json-roundtrip,json-stream-incremental,json-schema-validation,regex-redux,regex-scan,fasta,tokenizer-bpe,base64-hex,string-builder,os-probe,path-join,buffer-copy,prompt-context-builder,subprocess-streaming,state-hibernate-resume,map-churn,small-map-churn,set-growth,ordered-map-churn,zero-copy-buffer-slice,hello-world,tool-dispatch,sieve,string-churn,array-sort,array-parallel-sort --reps 5 --hello-reps 15 --cp3c build/windows-release/bin/cp3c.exe --results C:\Users\KRISHN~1\AppData\Local\Temp\cp3-bench-all`._

```text
  ◆ array-parallel-sort  expected = 240000
25016 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%         vs cp3  RSS MiB  bin KiB
  ──────────────────────────────────────────────────────────────────────────
  rust        16.69    15.05   19.23    9.1   1.23x faster      7.8      860
  cp3         20.58    18.08   211.3  148.6       baseline     10.1      899
  cpp         20.79    17.20   22.17   10.2   1.01x slower      6.5       44
  goose       22.08    19.15   28.30   17.5   1.07x slower      8.7       62
  go          26.51    24.31   33.90   13.7   1.29x slower     10.8     1784
  js          149.7    134.5   162.0    6.7   7.28x slower     62.6        -
  java        171.6    155.8   172.8    4.3   8.34x slower     51.4        2
  python      438.2    411.0   449.5    3.7  21.29x slower     28.6        -
    ✓  output verified: 8/8 match oracle '240000\n25016'

gate: BIG WARN (fix this): array-parallel-sort: cp3 21 ms is 1.23x rust (17 ms), tripwire 1.20x
```
<!-- test:array-parallel-sort:end -->

<!-- test:array-sort:start -->
### array-sort
_Updated 2026-12-13T16:45:22 by `python benchmarks/runner/run_benchmark.py --only sort-comparator,dp-algorithms,fannkuch-redux,avl-tree,bst-ops,parent-tree,binary-search-heap,tree-walk,records,spectral-norm,embedding-cosine-search,particles,nbody,sum-array,typed-array-sum,binary-serialization,json-parse-large,json-roundtrip,json-stream-incremental,json-schema-validation,regex-redux,regex-scan,fasta,tokenizer-bpe,base64-hex,string-builder,os-probe,path-join,buffer-copy,prompt-context-builder,subprocess-streaming,state-hibernate-resume,map-churn,small-map-churn,set-growth,ordered-map-churn,zero-copy-buffer-slice,hello-world,tool-dispatch,sieve,string-churn,array-sort,array-parallel-sort --reps 5 --hello-reps 15 --cp3c build/windows-release/bin/cp3c.exe --results C:\Users\KRISHN~1\AppData\Local\Temp\cp3-bench-all`._

```text
  ◆ array-sort  expected = 240000
25016 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms   CV%        vs cp3  RSS MiB  bin KiB
  ────────────────────────────────────────────────────────────────────────
  cpp         19.64    18.43   20.45   4.4  1.17x faster      6.2       44
  rust        20.79    16.20   24.41  14.3  1.11x faster      7.8      861
  goose       22.05    20.81   23.46   5.2  1.04x faster      6.6       62
  cp3         22.97    19.00   108.0  95.2      baseline      9.9      582
  go          36.35    24.54   46.72  22.3  1.58x slower      9.6     1784
  js          99.05    79.36   122.9  15.9  4.31x slower     47.4        -
  java        142.6    134.7   154.6   5.0  6.20x slower     48.8        3
  python      188.2    182.9   231.5  10.1  8.19x slower     23.2        -
    ✓  output verified: 8/8 match oracle '240000\n25016'

gate: WARN array-sort: cp3 23 ms is 1.17x cpp (20 ms), watch 1.05x
gate: WARN array-sort: cp3 23 ms is 1.11x rust (21 ms), watch 1.05x
```
<!-- test:array-sort:end -->

<!-- test:blur:start -->
### blur
_Updated 2026-12-13T10:29:43 by `python benchmarks/runner/run_benchmark.py --only blur --reps 5`._

```text
  * blur  expected = 256
7734030 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%         vs cp3  RSS MiB  bin KiB
  --------------------------------------------------------------------------
  rust        10.32     9.19   183.9  158.5   1.60x faster      3.8      842
  cpp         12.81    12.20   89.21  106.6   1.29x faster      4.7       49
  go          15.45    14.55   297.8  176.4   1.07x faster      5.5     1750
  cp3         16.51    14.22   126.9  102.0       baseline      9.3      527
  js          84.16    83.33   87.54    2.0   5.10x slower     42.9        -
  java        156.0    132.7   192.6   14.0   9.45x slower     39.1        1
  python      514.9    513.6   540.8    2.2  31.18x slower     12.1        -
    +  output verified: 7/7 match oracle '256\n7734030'

gate: BIG WARN (fix this): blur: cp3 17 ms is 1.29x cpp (13 ms), tripwire 1.20x
gate: BIG WARN (fix this): blur: cp3 17 ms is 1.60x rust (10 ms), tripwire 1.20x
gate: BIG WARN (fix this): blur: cp3 17 ms is 1.07x go (15 ms), tripwire 1.00x
```
<!-- test:blur:end -->

<!-- test:buffer-copy:start -->
### buffer-copy
_Updated 2026-12-13T16:38:10 by `python benchmarks/runner/run_benchmark.py --only sort-comparator,dp-algorithms,fannkuch-redux,avl-tree,bst-ops,parent-tree,binary-search-heap,tree-walk,records,spectral-norm,embedding-cosine-search,particles,nbody,sum-array,typed-array-sum,binary-serialization,json-parse-large,json-roundtrip,json-stream-incremental,json-schema-validation,regex-redux,regex-scan,fasta,tokenizer-bpe,base64-hex,string-builder,os-probe,path-join,buffer-copy,prompt-context-builder,subprocess-streaming,state-hibernate-resume,map-churn,small-map-churn,set-growth,ordered-map-churn,zero-copy-buffer-slice,hello-world,tool-dispatch,sieve,string-churn,array-sort,array-parallel-sort --reps 5 --hello-reps 15 --cp3c build/windows-release/bin/cp3c.exe --results C:\Users\KRISHN~1\AppData\Local\Temp\cp3-bench-all`._

```text
  ◆ buffer-copy  expected = 688024 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%         vs cp3  RSS MiB  bin KiB
  ──────────────────────────────────────────────────────────────────────────
  rust        17.11    16.87   168.9  141.8   1.37x faster      4.8      839
  cpp         21.50    19.64   183.0  105.0   1.09x faster      4.8       21
  cp3         23.47    21.87   229.8  107.6       baseline      6.9      568
  python      76.15    74.03   98.45   14.9   3.25x slower     11.8        -
  go          103.0    81.20   442.7   88.9   4.39x slower     65.2     1753
  java        171.5    169.6   180.8    2.7   7.31x slower    264.1        1
  js          307.1    275.3   328.9    8.2  13.09x slower    112.6        -
    ✓  output verified: 7/7 match oracle '688024'

gate: WARN buffer-copy: cp3 23 ms is 1.09x cpp (21 ms), watch 1.05x
gate: BIG WARN (fix this): buffer-copy: cp3 23 ms is 1.37x rust (17 ms), tripwire 1.20x
```
<!-- test:buffer-copy:end -->

<!-- test:buffer-move:start -->
### buffer-move
_Updated 2026-12-19T11:43:09 by `python benchmarks/custom/runner/run_benchmark.py --only buffer-move,shipping-quotes --reps 7 --cp3c build/windows-041-final/bin/cp3c.exe --results build/benchmarks-patch-verification-clean`._

```text
  * buffer-move  expected = 257668282
383339895 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms   CV%        vs cp3  RSS MiB  bin KiB
  ------------------------------------------------------------------------
  go          41.32    39.64   220.6  87.1  2.20x faster     15.2     1751
  rust        61.43    30.05   148.1  54.5  1.48x faster     12.8      861
  cpp         84.17    60.49   121.2  24.8  1.08x faster     12.8       25
  cp3         90.82    55.77   251.4  62.6      baseline     13.6      508
  goose       94.85    84.08   166.4  31.6  1.04x slower     12.4       58
  java        138.3    110.3   159.3  13.4  1.52x slower     47.0        1
  js          158.8    81.49   183.0  28.4  1.75x slower     47.1        -
  python      638.0    540.8   794.6  13.8  7.03x slower     19.2        -
    +  output verified: 8/8 match oracle '257668282\n383339895'

gate: WARN buffer-move: cp3 91 ms is 1.08x cpp (84 ms), watch 1.05x
gate: BIG WARN (fix this): buffer-move: cp3 91 ms is 1.48x rust (61 ms), tripwire 1.20x
gate: BIG WARN (fix this): buffer-move: cp3 91 ms is 2.20x go (41 ms), tripwire 1.00x
```
<!-- test:buffer-move:end -->

<!-- test:file-big:start -->
### file-big
_Updated 2026-12-13T09:14:49 by `python benchmarks/runner/run_benchmark.py --only file-big --reps 5`._

```text
  * file-big  expected = 779913 | 8 MiB file, 8 write/read rounds | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms   CV%        vs cp3  RSS MiB  bin KiB
  ------------------------------------------------------------------------
  go          154.4    151.8   291.7  34.0  1.13x faster     47.7     1891
  js          154.5    147.7   161.2   3.2  1.13x faster    113.8        -
  rust        157.5    145.8   214.1  16.5  1.11x faster     20.8      841
  cpp         163.1    152.2   203.4  11.6  1.07x faster     21.1       31
  cp3         175.0    163.9   338.5  33.8      baseline     33.8     1362
  java        218.8    200.2   227.7   4.8  1.25x slower    133.0        2
  python      330.0    324.4   342.5   2.6  1.89x slower     37.7        -
    +  output verified: 7/7 match oracle '779913'

gate: WARN file-big: cp3 175 ms is 1.07x cpp (163 ms), watch 1.05x
gate: WARN file-big: cp3 175 ms is 1.11x rust (157 ms), watch 1.05x
gate: BIG WARN (fix this): file-big: cp3 175 ms is 1.13x go (154 ms), tripwire 1.00x
gate: BIG WARN (fix this): file-big: cp3 175 ms is 1.13x js (154 ms), tripwire 1.00x
```
<!-- test:file-big:end -->

<!-- test:rolling-rank-window:start -->
### rolling-rank-window
_Updated 2026-12-19T16:46:24 by `python benchmarks/custom/runner/run_benchmark.py --only dsa-array/rolling-rank-window --reps 5 --cp3c C:\Users\Krishnesh\dev\cp3\build\windows-release\bin\cp3c.exe --results build/scratch/desktop-patch-rolling-quiet-1219`._

```text
  * rolling-rank-window  expected = 473258
-248792 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%         vs cp3  RSS MiB  bin KiB
  --------------------------------------------------------------------------
  cp3         28.16    27.15   252.7  108.7       baseline      5.5      511
  rust        41.07    38.70   418.9  145.5   1.46x slower      4.9      860
  go          43.95    39.90   463.6  148.3   1.56x slower      6.2     1760
  cpp         141.6    99.54   229.8   36.5   5.03x slower      3.9       21
  java        339.7    323.8   372.1    5.3  12.06x slower     38.3        1
  python      774.1    481.7   887.7   21.3  27.49x slower     11.5        -
  js         1672.7   1637.1  1958.5    7.6  59.41x slower     38.4        -
    +  output verified: 7/7 match oracle '473258\n-248792'
```
<!-- test:rolling-rank-window:end -->

<!-- test:small-array-churn:start -->
### small-array-churn
_Updated 2026-12-13T10:31:56 by `python benchmarks/runner/run_benchmark.py --only small-array-churn --reps 5`._

```text
  * small-array-churn  expected = 13500004500000 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%         vs cp3  RSS MiB  bin KiB
  --------------------------------------------------------------------------
  rust        11.73    10.54   156.6  142.7   2.41x faster      4.7      838
  goose       12.02     9.73   51.94   83.6   2.36x faster      2.2       56
  go          12.19    11.37   250.8  178.8   2.32x faster      5.8     1750
  cp3         28.31    25.90   224.0  100.4       baseline      6.7      518
  js          70.31    66.28   73.57    4.0   2.48x slower     43.1        -
  java        72.72    68.96   74.73    3.0   2.57x slower     46.0        1
  cpp         125.0    119.1   168.7   15.1   4.42x slower      4.7       20
  python      473.4    458.2   491.5    3.0  16.72x slower     11.0        -
    +  output verified: 8/8 match oracle '13500004500000'

gate: BIG WARN (fix this): small-array-churn: cp3 28 ms is 2.41x rust (12 ms), tripwire 1.20x
gate: BIG WARN (fix this): small-array-churn: cp3 28 ms is 2.32x go (12 ms), tripwire 1.00x
```
<!-- test:small-array-churn:end -->

<!-- test:sort-big:start -->
### sort-big
_Updated 2026-12-13T16:07:25 by `python benchmarks/runner/run_benchmark.py --only sort-big --reps 5 --cp3c build/windows-release/bin/cp3c.exe`._

```text
  ◆ sort-big  expected = 1000000
22110 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms   CV%         vs cp3  RSS MiB  bin KiB
  ─────────────────────────────────────────────────────────────────────────
  goose       184.4    177.3   219.5   8.9   1.36x faster     22.2       60
  go          231.8    209.7   485.5  41.3   1.08x faster     19.9     1754
  cp3         250.1    237.3   417.9  27.9       baseline     36.5      546
  cpp         250.8    183.1   311.2  20.3   1.00x slower     24.6       26
  rust        359.6    337.7   450.6  12.5   1.44x slower     20.0      846
  java        410.7    389.8   435.8   5.1   1.64x slower     74.4        3
  js          739.1    695.7   784.9   4.7   2.96x slower     78.5        -
  python     9652.7   9161.6  9980.9   3.7  38.60x slower    109.8        -
    ✓  output verified: 8/8 match oracle '1000000\n22110'

gate: BIG WARN (fix this): sort-big: cp3 250 ms is 1.08x go (232 ms), tripwire 1.00x
```
<!-- test:sort-big:end -->

<!-- test:sum-array:start -->
### sum-array
_Updated 2026-12-13T16:32:54 by `python benchmarks/runner/run_benchmark.py --only sort-comparator,dp-algorithms,fannkuch-redux,avl-tree,bst-ops,parent-tree,binary-search-heap,tree-walk,records,spectral-norm,embedding-cosine-search,particles,nbody,sum-array,typed-array-sum,binary-serialization,json-parse-large,json-roundtrip,json-stream-incremental,json-schema-validation,regex-redux,regex-scan,fasta,tokenizer-bpe,base64-hex,string-builder,os-probe,path-join,buffer-copy,prompt-context-builder,subprocess-streaming,state-hibernate-resume,map-churn,small-map-churn,set-growth,ordered-map-churn,zero-copy-buffer-slice,hello-world,tool-dispatch,sieve,string-churn,array-sort,array-parallel-sort --reps 5 --hello-reps 15 --cp3c build/windows-release/bin/cp3c.exe --results C:\Users\KRISHN~1\AppData\Local\Temp\cp3-bench-all`._

```text
  ◆ sum-array  expected = 4000000
15987891712 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms   CV%         vs cp3  RSS MiB  bin KiB
  ─────────────────────────────────────────────────────────────────────────
  rust        31.71    28.92   120.0  82.3   2.05x faster     20.0      840
  go          44.41    35.27   223.0  88.5   1.47x faster     22.2     1750
  cpp         54.32    30.25   116.1  51.7   1.20x faster     20.0       45
  cp3         65.12    39.42   261.9  87.5       baseline     21.9      504
  java        115.3    111.0   116.7   2.0   1.77x slower     53.6        1
  js          638.7    595.6   668.7   4.5   9.81x slower     58.2        -
  python     2978.4   2969.2  3025.8   0.8  45.74x slower    157.9        -
    ✓  output verified: 7/7 match oracle '4000000\n15987891712'

gate: WARN sum-array: cp3 65 ms is 1.20x cpp (54 ms), watch 1.05x
gate: BIG WARN (fix this): sum-array: cp3 65 ms is 2.05x rust (32 ms), tripwire 1.20x
gate: BIG WARN (fix this): sum-array: cp3 65 ms is 1.47x go (44 ms), tripwire 1.00x
```
<!-- test:sum-array:end -->

<!-- test:typed-array-sum:start -->
### typed-array-sum
_Updated 2026-12-13T16:33:13 by `python benchmarks/runner/run_benchmark.py --only sort-comparator,dp-algorithms,fannkuch-redux,avl-tree,bst-ops,parent-tree,binary-search-heap,tree-walk,records,spectral-norm,embedding-cosine-search,particles,nbody,sum-array,typed-array-sum,binary-serialization,json-parse-large,json-roundtrip,json-stream-incremental,json-schema-validation,regex-redux,regex-scan,fasta,tokenizer-bpe,base64-hex,string-builder,os-probe,path-join,buffer-copy,prompt-context-builder,subprocess-streaming,state-hibernate-resume,map-churn,small-map-churn,set-growth,ordered-map-churn,zero-copy-buffer-slice,hello-world,tool-dispatch,sieve,string-churn,array-sort,array-parallel-sort --reps 5 --hello-reps 15 --cp3c build/windows-release/bin/cp3c.exe --results C:\Users\KRISHN~1\AppData\Local\Temp\cp3-bench-all`._

```text
  ◆ typed-array-sum  expected = 135618465 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms   CV%         vs cp3  RSS MiB  bin KiB
  ─────────────────────────────────────────────────────────────────────────
  cpp         29.38    27.92   100.2  68.4   2.17x faster     13.3       22
  rust        35.17    33.94   154.9  91.4   1.81x faster     13.4      842
  go          55.21    38.10   227.3  89.4   1.15x faster     15.9     1750
  cp3         63.72    41.72   294.6  91.4       baseline     15.4      548
  js          108.3    97.37   117.9   7.3   1.70x slower     51.5        -
  java        110.8    105.8   180.7  25.7   1.74x slower     47.8        1
  python     1459.0   1448.0  1481.5   1.0  22.90x slower     20.2        -
    ✓  output verified: 7/7 match oracle '135618465'

gate: BIG WARN (fix this): typed-array-sum: cp3 64 ms is 2.17x cpp (29 ms), tripwire 1.20x
gate: BIG WARN (fix this): typed-array-sum: cp3 64 ms is 1.81x rust (35 ms), tripwire 1.20x
gate: BIG WARN (fix this): typed-array-sum: cp3 64 ms is 1.15x go (55 ms), tripwire 1.00x
```
<!-- test:typed-array-sum:end -->

<!-- test:graph-adj-list:start -->
### graph-adj-list
_Updated 2026-12-12T23:44:06 by `python benchmarks/runner/run_benchmark.py --only graph-adj-list --reps 5`._

```text
  * graph-adj-list  expected = 50000
57288 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%        vs cp3  RSS MiB  bin KiB
  -------------------------------------------------------------------------
  goose       21.33    20.67   95.00   91.6  2.09x faster      8.8       58
  cpp         35.54    33.82   109.8   67.1  1.25x faster     11.9       22
  go          37.72    34.54   343.5  138.2  1.18x faster     18.8     1752
  rust        41.76    39.90   199.0   97.4  1.07x faster     14.1      845
  cp3         44.51    34.23   366.5  117.8      baseline     18.4      536
  js          107.6    106.6   116.4    3.7  2.42x slower     78.7        -
  java        123.4    105.9   168.7   19.6  2.77x slower     51.1        2
  python      154.9    152.6   179.8    7.2  3.48x slower     25.7        -
    +  output verified: 8/8 match oracle '50000\n57288'

gate: BIG WARN (fix this): graph-adj-list: cp3 45 ms is 1.25x cpp (36 ms), tripwire 1.20x
gate: WARN graph-adj-list: cp3 45 ms is 1.07x rust (42 ms), watch 1.05x
gate: BIG WARN (fix this): graph-adj-list: cp3 45 ms is 1.18x go (38 ms), tripwire 1.00x
```
<!-- test:graph-adj-list:end -->

<!-- test:graph-bfs:start -->
### graph-bfs
_Updated 2026-12-13T10:30:07 by `python benchmarks/runner/run_benchmark.py --only graph-bfs --reps 5`._

```text
  * graph-bfs  cross-check only (no oracle yet) | graph-bfs | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%        vs cp3  RSS MiB  bin KiB
  -------------------------------------------------------------------------
  rust        34.08    33.95   171.5   91.3  2.37x faster     10.9      840
  go          37.45    26.96   408.6  154.4  2.16x faster     12.1     1752
  cpp         42.84    40.91   103.7   48.9  1.89x faster      9.7       47
  cp3         80.93    56.55   410.6   87.9      baseline     18.2      531
  java        168.6    163.7   203.3    9.1  2.08x slower     73.2        1
  js          250.0    236.8   339.4   17.4  3.09x slower     87.7        -
  python      741.9    710.5   856.7    7.5  9.17x slower     32.8        -
    +  output verified: 7/7 match across languages

gate: BIG WARN (fix this): graph-bfs: cp3 81 ms is 1.89x cpp (43 ms), tripwire 1.20x
gate: BIG WARN (fix this): graph-bfs: cp3 81 ms is 2.37x rust (34 ms), tripwire 1.20x
gate: BIG WARN (fix this): graph-bfs: cp3 81 ms is 2.16x go (37 ms), tripwire 1.00x
```
<!-- test:graph-bfs:end -->

<!-- test:graph-big-traversal:start -->
### graph-big-traversal
_Updated 2026-12-12T23:48:52 by `python benchmarks/runner/run_benchmark.py --only graph-big-traversal --reps 5`._

```text
  * graph-big-traversal  expected = 200000
38831 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms   CV%        vs cp3  RSS MiB  bin KiB
  ------------------------------------------------------------------------
  goose       63.09    60.71   174.1  58.0  4.37x faster     30.8       58
  rust        140.5    125.3   331.8  49.6  1.96x faster     46.0      842
  go          142.9    129.6   524.2  75.5  1.93x faster     72.1     1752
  cpp         161.4    135.8   210.4  16.3  1.71x faster     29.7       22
  cp3         275.9    246.9   559.2  39.3      baseline     61.1      554
  js          347.7    318.6   355.4   4.8  1.26x slower    140.3        -
  java        438.2    400.7   448.3   4.3  1.59x slower    139.2        2
  python      945.7    916.0  1065.2   6.2  3.43x slower     93.7        -
    +  output verified: 8/8 match oracle '200000\n38831'

gate: BIG WARN (fix this): graph-big-traversal: cp3 276 ms is 1.71x cpp (161 ms), tripwire 1.20x
gate: BIG WARN (fix this): graph-big-traversal: cp3 276 ms is 1.96x rust (140 ms), tripwire 1.20x
gate: BIG WARN (fix this): graph-big-traversal: cp3 276 ms is 1.93x go (143 ms), tripwire 1.00x
```
<!-- test:graph-big-traversal:end -->

<!-- test:hash-string-int:start -->
### hash-string-int
_Updated 2026-12-13T11:06:00 by `python benchmarks/runner/run_benchmark.py --only hash-string-int --reps 5`._

```text
  * hash-string-int  expected = 181169
34992 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%         vs cp3  RSS MiB  bin KiB
  --------------------------------------------------------------------------
  goose       39.40    36.20   110.7   60.9   1.42x faster     20.9       60
  cpp         48.85    48.10   88.15   31.0   1.15x faster     33.7       22
  go          51.16    48.55   336.9  119.1   1.09x faster     27.4     1755
  cp3         56.01    53.63   316.4   87.1       baseline     35.6      538
  rust        65.28    64.31   218.5   71.8   1.17x slower     30.9      842
  java        142.9    131.0   146.8    4.5   2.55x slower     75.2        3
  js          564.2    555.6   575.8    1.3  10.07x slower     64.6        -
  python     1731.4   1713.8  1736.5    0.6  30.91x slower     61.4        -
    +  output verified: 8/8 match oracle '181169\n34992'

gate: WARN hash-string-int: cp3 56 ms is 1.15x cpp (49 ms), watch 1.05x
gate: BIG WARN (fix this): hash-string-int: cp3 56 ms is 1.09x go (51 ms), tripwire 1.00x
```
<!-- test:hash-string-int:end -->

<!-- test:map-churn:start -->
### map-churn
_Updated 2026-12-13T16:41:34 by `python benchmarks/runner/run_benchmark.py --only sort-comparator,dp-algorithms,fannkuch-redux,avl-tree,bst-ops,parent-tree,binary-search-heap,tree-walk,records,spectral-norm,embedding-cosine-search,particles,nbody,sum-array,typed-array-sum,binary-serialization,json-parse-large,json-roundtrip,json-stream-incremental,json-schema-validation,regex-redux,regex-scan,fasta,tokenizer-bpe,base64-hex,string-builder,os-probe,path-join,buffer-copy,prompt-context-builder,subprocess-streaming,state-hibernate-resume,map-churn,small-map-churn,set-growth,ordered-map-churn,zero-copy-buffer-slice,hello-world,tool-dispatch,sieve,string-churn,array-sort,array-parallel-sort --reps 5 --hello-reps 15 --cp3c build/windows-release/bin/cp3c.exe --results C:\Users\KRISHN~1\AppData\Local\Temp\cp3-bench-all`._

```text
  ◆ map-churn  expected = 942471769 | 100,000-key hash map, delete/reinsert/update churn | median/best/p95 ms; CV = va…
  lang    median ms  best ms  p95 ms    CV%        vs cp3  RSS MiB  bin KiB
  ─────────────────────────────────────────────────────────────────────────
  cp3         19.87    19.14   388.7  129.7      baseline      9.9      787
  rust        19.90    18.21   189.9  140.6  1.00x slower      6.4      847
  go          21.34    19.74   331.3  166.6  1.07x slower      8.5     1756
  cpp         24.59    23.05   61.71   52.0  1.24x slower      9.0       21
  js          86.80    84.88   101.6    9.0  4.37x slower     49.4        -
  python      87.36    84.91   99.55    6.8  4.40x slower     23.9        -
  java        121.8    108.4   141.5   10.9  6.13x slower     70.7        1
    ✓  output verified: 7/7 match oracle '942471769'
```
<!-- test:map-churn:end -->

<!-- test:ordered-map-churn:start -->
### ordered-map-churn
_Updated 2026-12-13T16:42:16 by `python benchmarks/runner/run_benchmark.py --only sort-comparator,dp-algorithms,fannkuch-redux,avl-tree,bst-ops,parent-tree,binary-search-heap,tree-walk,records,spectral-norm,embedding-cosine-search,particles,nbody,sum-array,typed-array-sum,binary-serialization,json-parse-large,json-roundtrip,json-stream-incremental,json-schema-validation,regex-redux,regex-scan,fasta,tokenizer-bpe,base64-hex,string-builder,os-probe,path-join,buffer-copy,prompt-context-builder,subprocess-streaming,state-hibernate-resume,map-churn,small-map-churn,set-growth,ordered-map-churn,zero-copy-buffer-slice,hello-world,tool-dispatch,sieve,string-churn,array-sort,array-parallel-sort --reps 5 --hello-reps 15 --cp3c build/windows-release/bin/cp3c.exe --results C:\Users\KRISHN~1\AppData\Local\Temp\cp3-bench-all`._

```text
  ◆ ordered-map-churn  expected = 150000
246706973 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms   CV%        vs cp3  RSS MiB  bin KiB
  ────────────────────────────────────────────────────────────────────────
  cp3         65.49    60.48   418.5  93.8      baseline     40.1      804
  goose       81.17    59.93   149.0  38.1  1.24x slower     27.2       61
  go          131.1    124.2   424.6  68.4  2.00x slower     58.6     1764
  cpp         164.0    156.6   205.7  11.8  2.50x slower     44.0       28
  rust        171.0    169.9   370.0  41.8  2.61x slower     33.6      851
  python      217.9    203.0   264.1  11.2  3.33x slower     39.0        -
  java        236.2    232.4   253.9   3.8  3.61x slower    127.3        2
  js          355.6    331.0   362.2   4.4  5.43x slower    103.3        -
    ✓  output verified: 8/8 match oracle '150000\n246706973'
```
<!-- test:ordered-map-churn:end -->

<!-- test:push:start -->
### push
_Updated 2026-12-13T10:30:58 by `python benchmarks/runner/run_benchmark.py --only push --reps 5`._

```text
  * push  expected = 1000000
15625
499758894813
750050 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%         vs cp3  RSS MiB  bin KiB
  --------------------------------------------------------------------------
  cpp         19.79    18.86   100.2  100.2   1.39x faster     12.8       46
  go          21.76    19.97   326.2  163.9   1.27x faster     23.1     1752
  rust        23.04    18.96   118.1  101.9   1.20x faster     21.2      839
  cp3         27.58    26.25   285.6  113.0       baseline     34.2      529
  java        115.0    105.2   126.0    7.4   4.17x slower     78.6        1
  js          394.2    365.2   440.5    7.2  14.29x slower    299.5        -
  python      798.1    744.5   809.3    4.1  28.94x slower    114.6        -
    +  output verified: 7/7 match oracle '1000000\n15625\n499758894813\n750050'

gate: BIG WARN (fix this): push: cp3 28 ms is 1.39x cpp (20 ms), tripwire 1.20x
gate: WARN push: cp3 28 ms is 1.20x rust (23 ms), watch 1.05x
gate: BIG WARN (fix this): push: cp3 28 ms is 1.27x go (22 ms), tripwire 1.00x
```
<!-- test:push:end -->

<!-- test:set-growth:start -->
### set-growth
_Updated 2026-12-13T16:41:58 by `python benchmarks/runner/run_benchmark.py --only sort-comparator,dp-algorithms,fannkuch-redux,avl-tree,bst-ops,parent-tree,binary-search-heap,tree-walk,records,spectral-norm,embedding-cosine-search,particles,nbody,sum-array,typed-array-sum,binary-serialization,json-parse-large,json-roundtrip,json-stream-incremental,json-schema-validation,regex-redux,regex-scan,fasta,tokenizer-bpe,base64-hex,string-builder,os-probe,path-join,buffer-copy,prompt-context-builder,subprocess-streaming,state-hibernate-resume,map-churn,small-map-churn,set-growth,ordered-map-churn,zero-copy-buffer-slice,hello-world,tool-dispatch,sieve,string-churn,array-sort,array-parallel-sort --reps 5 --hello-reps 15 --cp3c build/windows-release/bin/cp3c.exe --results C:\Users\KRISHN~1\AppData\Local\Temp\cp3-bench-all`._

```text
  ◆ set-growth  expected = 200000
19999900000 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%        vs cp3  RSS MiB  bin KiB
  ─────────────────────────────────────────────────────────────────────────
  rust        17.84    16.75   192.3  144.3  2.12x faster      7.0      844
  goose       20.07    17.62   107.5  106.3  1.88x faster     10.4       58
  cpp         27.22    25.75   94.74   75.6  1.39x faster     12.5       22
  cp3         37.79    35.31   397.4  111.6      baseline     14.1      784
  go          44.41    29.49   416.2  143.6  1.18x slower     11.7     1751
  python      80.32    56.55   88.48   19.6  2.13x slower     28.5        -
  java        103.6    97.82   125.1   10.9  2.74x slower     57.3        1
  js          110.8    88.49   127.1   13.5  2.93x slower     53.0        -
    ✓  output verified: 8/8 match oracle '200000\n19999900000'

gate: BIG WARN (fix this): set-growth: cp3 38 ms is 1.39x cpp (27 ms), tripwire 1.20x
gate: BIG WARN (fix this): set-growth: cp3 38 ms is 2.12x rust (18 ms), tripwire 1.20x
```
<!-- test:set-growth:end -->

<!-- test:skip-list:start -->
### skip-list
_Updated 2026-12-12T23:44:41 by `python benchmarks/runner/run_benchmark.py --only skip-list --reps 5`._

```text
  * skip-list  expected = 50000
18096 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%        vs cp3  RSS MiB  bin KiB
  -------------------------------------------------------------------------
  goose       62.01    61.27   138.8   43.6  2.00x faster     14.4       58
  go          68.48    66.77   397.4  110.2  1.81x faster     12.5     1754
  rust        79.49    77.88   230.4   62.1  1.56x faster     13.6      843
  cpp         79.54    65.51   134.3   31.6  1.56x faster     12.1       23
  cp3         124.1    119.6   424.3   66.3      baseline     18.0      541
  java        154.9    141.0   166.8    7.2  1.25x slower     53.0        2
  js          172.6    168.2   181.4    3.1  1.39x slower     68.4        -
  python     1107.4   1102.2  1273.1    6.4  8.92x slower     34.3        -
    +  output verified: 8/8 match oracle '50000\n18096'

gate: BIG WARN (fix this): skip-list: cp3 124 ms is 1.56x cpp (80 ms), tripwire 1.20x
gate: BIG WARN (fix this): skip-list: cp3 124 ms is 1.56x rust (79 ms), tripwire 1.20x
gate: BIG WARN (fix this): skip-list: cp3 124 ms is 1.81x go (68 ms), tripwire 1.00x
```
<!-- test:skip-list:end -->

<!-- test:small-map-churn:start -->
### small-map-churn
_Updated 2026-12-13T16:41:45 by `python benchmarks/runner/run_benchmark.py --only sort-comparator,dp-algorithms,fannkuch-redux,avl-tree,bst-ops,parent-tree,binary-search-heap,tree-walk,records,spectral-norm,embedding-cosine-search,particles,nbody,sum-array,typed-array-sum,binary-serialization,json-parse-large,json-roundtrip,json-stream-incremental,json-schema-validation,regex-redux,regex-scan,fasta,tokenizer-bpe,base64-hex,string-builder,os-probe,path-join,buffer-copy,prompt-context-builder,subprocess-streaming,state-hibernate-resume,map-churn,small-map-churn,set-growth,ordered-map-churn,zero-copy-buffer-slice,hello-world,tool-dispatch,sieve,string-churn,array-sort,array-parallel-sort --reps 5 --hello-reps 15 --cp3c build/windows-release/bin/cp3c.exe --results C:\Users\KRISHN~1\AppData\Local\Temp\cp3-bench-all`._

```text
  ◆ small-map-churn  expected = 174080512000 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%        vs cp3  RSS MiB  bin KiB
  ─────────────────────────────────────────────────────────────────────────
  cp3         22.35    20.25   390.5  125.6      baseline      7.0      780
  rust        25.42    23.72   197.1  128.9  1.14x slower      4.7      844
  go          31.60    25.53   374.7  155.3  1.41x slower      5.9     1751
  cpp         37.93    31.18   112.1   67.5  1.70x slower      4.7       21
  python      87.90    85.74   105.7    9.3  3.93x slower     11.0        -
  js          94.87    84.43   116.7   13.8  4.25x slower     42.7        -
  java        108.6    106.9   127.6    7.9  4.86x slower     62.0        1
    ✓  output verified: 7/7 match oracle '174080512000'
```
<!-- test:small-map-churn:end -->

<!-- test:union-find-objects:start -->
### union-find-objects
_Updated 2026-12-13T11:04:08 by `python benchmarks/runner/run_benchmark.py --only union-find-objects --reps 5`._

```text
  * union-find-objects  expected = 10779
856 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%        vs cp3  RSS MiB  bin KiB
  -------------------------------------------------------------------------
  goose       23.03    19.54   81.15   79.2  3.44x faster      9.0       57
  cpp         29.04    28.39   112.2   81.9  2.73x faster     12.4       21
  go          38.76    30.07   358.0  144.8  2.04x faster     13.6     1752
  rust        58.14    56.34   212.7   78.5  1.36x faster     18.5      842
  cp3         79.25    75.70   366.8   78.5      baseline     33.7      536
  java        118.2    103.2   124.7    7.5  1.49x slower     45.7        2
  js          229.7    217.2   232.6    2.8  2.90x slower     89.0        -
  python      488.8    478.2   506.2    2.3  6.17x slower     40.2        -
    +  output verified: 8/8 match oracle '10779\n856'

gate: BIG WARN (fix this): union-find-objects: cp3 79 ms is 2.73x cpp (29 ms), tripwire 1.20x
gate: BIG WARN (fix this): union-find-objects: cp3 79 ms is 1.36x rust (58 ms), tripwire 1.20x
gate: BIG WARN (fix this): union-find-objects: cp3 79 ms is 2.04x go (39 ms), tripwire 1.00x
```
<!-- test:union-find-objects:end -->

<!-- test:ast-interp:start -->
### ast-interp
_Updated 2026-12-12T23:45:58 by `python benchmarks/runner/run_benchmark.py --only ast-interp --reps 5`._

```text
  * ast-interp  expected = 742
35079 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%        vs cp3  RSS MiB  bin KiB
  -------------------------------------------------------------------------
  rust        14.15    13.70   150.0  146.8  2.16x faster      5.3      840
  go          17.56    17.20   256.8  152.8  1.74x faster      5.7     1754
  goose       18.18    16.64   89.75  100.7  1.68x faster      4.4       58
  cpp         20.80    19.25   88.22   89.1  1.47x faster      4.7       23
  cp3         30.62    25.55   246.3  103.3      baseline      6.8      522
  java        91.56    87.71   103.0    6.4  2.99x slower     38.9        2
  js          112.3    96.88   121.7    9.1  3.67x slower     43.0        -
  python      264.4    256.7   283.8    4.8  8.63x slower     11.2        -
    +  output verified: 8/8 match oracle '742\n35079'

gate: BIG WARN (fix this): ast-interp: cp3 31 ms is 1.47x cpp (21 ms), tripwire 1.20x
gate: BIG WARN (fix this): ast-interp: cp3 31 ms is 2.16x rust (14 ms), tripwire 1.20x
gate: BIG WARN (fix this): ast-interp: cp3 31 ms is 1.74x go (18 ms), tripwire 1.00x
```
<!-- test:ast-interp:end -->

<!-- test:avl-tree:start -->
### avl-tree
_Updated 2026-12-13T16:22:24 by `python benchmarks/runner/run_benchmark.py --only sort-comparator,dp-algorithms,fannkuch-redux,avl-tree,bst-ops,parent-tree,binary-search-heap,tree-walk,records,spectral-norm,embedding-cosine-search,particles,nbody,sum-array,typed-array-sum,binary-serialization,json-parse-large,json-roundtrip,json-stream-incremental,json-schema-validation,regex-redux,regex-scan,fasta,tokenizer-bpe,base64-hex,string-builder,os-probe,path-join,buffer-copy,prompt-context-builder,subprocess-streaming,state-hibernate-resume,map-churn,small-map-churn,set-growth,ordered-map-churn,zero-copy-buffer-slice,hello-world,tool-dispatch,sieve,string-churn,array-sort,array-parallel-sort --reps 5 --hello-reps 15 --cp3c build/windows-release/bin/cp3c.exe --results C:\Users\KRISHN~1\AppData\Local\Temp\cp3-bench-all`._

```text
  ◆ avl-tree  expected = 50000
33029 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%        vs cp3  RSS MiB  bin KiB
  ─────────────────────────────────────────────────────────────────────────
  cpp         35.69    32.49   112.2   64.9  3.84x faster      9.4       25
  go          42.34    41.09   238.1  107.8  3.24x faster     10.6     1756
  goose       47.38    46.96   113.3   48.4  2.89x faster      7.4       59
  rust        49.31    48.69   198.0   84.1  2.78x faster      9.3      842
  js          112.8    107.3   154.4   16.4  1.22x faster     49.6        -
  java        125.3    105.9   128.3    7.4  1.09x faster     43.5        3
  cp3         137.1    134.8   401.6   57.5      baseline     18.9      514
  python     1092.8   1081.0  1142.1    2.2  7.97x slower     25.4        -
    ✓  output verified: 8/8 match oracle '50000\n33029'

gate: BIG WARN (fix this): avl-tree: cp3 137 ms is 3.84x cpp (36 ms), tripwire 1.20x
gate: BIG WARN (fix this): avl-tree: cp3 137 ms is 2.78x rust (49 ms), tripwire 1.20x
gate: BIG WARN (fix this): avl-tree: cp3 137 ms is 3.24x go (42 ms), tripwire 1.00x
gate: BIG WARN (fix this): avl-tree: cp3 137 ms is 1.22x js (113 ms), tripwire 1.00x
gate: BIG WARN (fix this): avl-tree: cp3 137 ms is 1.09x java (125 ms), tripwire 1.00x
```
<!-- test:avl-tree:end -->

<!-- test:binary-trees:start -->
### binary-trees
_Updated 2026-12-13T11:04:25 by `python benchmarks/runner/run_benchmark.py --only binary-trees --reps 5`._

```text
  * binary-trees  expected = 1348958 | full binary trees to depth 13, recursive build and check | median/best/p95 ms; CV = vari..
  lang    median ms  best ms  p95 ms    CV%        vs cp3  RSS MiB  bin KiB
  -------------------------------------------------------------------------
  rust        38.74    35.95   188.7   98.9  1.42x faster      5.2      840
  go          45.57    41.75   378.1  134.3  1.21x faster     12.0     1751
  cp3         55.09    53.60   229.9   85.2      baseline     10.3      522
  cpp         73.12    65.29   155.9   43.4  1.33x slower      5.8       34
  js          92.63    78.31   105.5   10.5  1.68x slower     47.2        -
  java        92.91    83.44   98.29    6.6  1.69x slower     60.3        1
  python      281.1    274.3   303.9    4.3  5.10x slower     12.6        -
    +  output verified: 7/7 match oracle '1348958'

gate: BIG WARN (fix this): binary-trees: cp3 55 ms is 1.42x rust (39 ms), tripwire 1.20x
gate: BIG WARN (fix this): binary-trees: cp3 55 ms is 1.21x go (46 ms), tripwire 1.00x
```
<!-- test:binary-trees:end -->

<!-- test:bst-ops:start -->
### bst-ops
_Updated 2026-12-13T16:22:42 by `python benchmarks/runner/run_benchmark.py --only sort-comparator,dp-algorithms,fannkuch-redux,avl-tree,bst-ops,parent-tree,binary-search-heap,tree-walk,records,spectral-norm,embedding-cosine-search,particles,nbody,sum-array,typed-array-sum,binary-serialization,json-parse-large,json-roundtrip,json-stream-incremental,json-schema-validation,regex-redux,regex-scan,fasta,tokenizer-bpe,base64-hex,string-builder,os-probe,path-join,buffer-copy,prompt-context-builder,subprocess-streaming,state-hibernate-resume,map-churn,small-map-churn,set-growth,ordered-map-churn,zero-copy-buffer-slice,hello-world,tool-dispatch,sieve,string-churn,array-sort,array-parallel-sort --reps 5 --hello-reps 15 --cp3c build/windows-release/bin/cp3c.exe --results C:\Users\KRISHN~1\AppData\Local\Temp\cp3-bench-all`._

```text
  ◆ bst-ops  expected = 46406
45716 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms   CV%        vs cp3  RSS MiB  bin KiB
  ────────────────────────────────────────────────────────────────────────
  cpp         80.12    79.27   124.9  22.7  2.55x faster      8.2       24
  go          84.74    83.65   283.6  71.7  2.42x faster      8.4     1754
  goose       85.11    82.41   128.1  21.3  2.40x faster      6.5       58
  rust        86.74    83.07   184.1  41.9  2.36x faster      7.8      840
  java        145.0    141.0   153.3   3.7  1.41x faster     43.6        2
  cp3         204.7    192.4   425.1  38.4      baseline     18.0      510
  js          243.7    236.9   260.8   3.7  1.19x slower     62.3        -
  python      971.8    955.3   981.2   1.0  4.75x slower     23.0        -
    ✓  output verified: 8/8 match oracle '46406\n45716'

gate: BIG WARN (fix this): bst-ops: cp3 205 ms is 2.55x cpp (80 ms), tripwire 1.20x
gate: BIG WARN (fix this): bst-ops: cp3 205 ms is 2.36x rust (87 ms), tripwire 1.20x
gate: BIG WARN (fix this): bst-ops: cp3 205 ms is 2.42x go (85 ms), tripwire 1.00x
gate: BIG WARN (fix this): bst-ops: cp3 205 ms is 1.41x java (145 ms), tripwire 1.00x
```
<!-- test:bst-ops:end -->

<!-- test:interp:start -->
### interp
_Updated 2026-12-03T23:50:45 by `python benchmarks/runner/run_benchmark.py --reps 10 --seconds 10`._

```text
  ◆ interp  expected = 24
914237 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%        vs cp3  RSS MiB  bin KiB
  ─────────────────────────────────────────────────────────────────────────
  cpp         15.56    13.43   85.14   95.2  1.04x faster      3.3       51
  cp3         16.14    14.65   207.7  142.5      baseline      6.1      518
  python      41.04    37.20   69.24   24.2  2.54x slower     11.1        -
  js          70.29    61.66   82.26   10.7  4.35x slower     35.4        -
  java        72.15    67.40   87.76    7.8  4.47x slower     38.8        1
    ✓  output verified: 5/5 match oracle '24\n914237'
```
<!-- test:interp:end -->

<!-- test:linked-list:start -->
### linked-list
_Updated 2026-12-13T11:03:09 by `python benchmarks/runner/run_benchmark.py --only linked-list --reps 5`._

```text
  * linked-list  expected = 500000
922 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%        vs cp3  RSS MiB  bin KiB
  -------------------------------------------------------------------------
  goose       41.58    40.80   90.50   42.7  2.59x faster     10.1       57
  go          50.71    49.76   378.2  126.2  2.13x faster     15.2     1751
  cpp         70.72    67.98   131.2   33.4  1.52x faster     20.1       20
  rust        76.75    74.27   218.1   58.0  1.40x faster     20.2      839
  java        102.9    100.1   125.4    9.9  1.05x faster     49.6        1
  cp3         107.8    105.3   398.6   69.1      baseline     61.1      522
  js          121.7    118.2   150.9   10.7  1.13x slower     73.1        -
  python      507.3    487.1   510.2    2.1  4.71x slower     74.7        -
    +  output verified: 8/8 match oracle '500000\n922'

gate: BIG WARN (fix this): linked-list: cp3 108 ms is 1.52x cpp (71 ms), tripwire 1.20x
gate: BIG WARN (fix this): linked-list: cp3 108 ms is 1.40x rust (77 ms), tripwire 1.20x
gate: BIG WARN (fix this): linked-list: cp3 108 ms is 2.13x go (51 ms), tripwire 1.00x
gate: BIG WARN (fix this): linked-list: cp3 108 ms is 1.05x java (103 ms), tripwire 1.00x
```
<!-- test:linked-list:end -->

<!-- test:object-churn:start -->
### object-churn
_Updated 2026-12-03T23:41:08 by `python benchmarks/runner/run_benchmark.py --reps 10 --seconds 10`._

```text
  ◆ object-churn  expected = 90641269 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms   CV%         vs cp3  RSS MiB  bin KiB
  ─────────────────────────────────────────────────────────────────────────
  cp3         50.57    46.15   267.1  88.4       baseline     25.2      522
  go          94.02    63.42   464.8  97.9   1.86x slower     46.2     1751
  rust        149.8    144.5   377.9  41.8   2.96x slower     62.0      841
  java        205.9    167.4   261.5  15.2   4.07x slower    131.0        1
  cpp         351.3    346.3   415.1   5.7   6.95x slower     62.1       23
  js          428.7    392.2   606.4  13.8   8.48x slower    307.2        -
  python     1845.9   1762.8  1976.4   3.2  36.50x slower    234.3        -
    ✓  output verified: 7/7 match oracle '90641269'
```
<!-- test:object-churn:end -->

<!-- test:parent-tree:start -->
### parent-tree
_Updated 2026-12-13T16:22:55 by `python benchmarks/runner/run_benchmark.py --only sort-comparator,dp-algorithms,fannkuch-redux,avl-tree,bst-ops,parent-tree,binary-search-heap,tree-walk,records,spectral-norm,embedding-cosine-search,particles,nbody,sum-array,typed-array-sum,binary-serialization,json-parse-large,json-roundtrip,json-stream-incremental,json-schema-validation,regex-redux,regex-scan,fasta,tokenizer-bpe,base64-hex,string-builder,os-probe,path-join,buffer-copy,prompt-context-builder,subprocess-streaming,state-hibernate-resume,map-churn,small-map-churn,set-growth,ordered-map-churn,zero-copy-buffer-slice,hello-world,tool-dispatch,sieve,string-churn,array-sort,array-parallel-sort --reps 5 --hello-reps 15 --cp3c build/windows-release/bin/cp3c.exe --results C:\Users\KRISHN~1\AppData\Local\Temp\cp3-bench-all`._

```text
  ◆ parent-tree  expected = 32767
44205 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%        vs cp3  RSS MiB  bin KiB
  ─────────────────────────────────────────────────────────────────────────
  goose       18.57    18.43   77.36   84.6  2.45x faster      5.4       57
  go          19.44    18.43   244.7  156.4  2.34x faster      7.3     1752
  rust        20.54    19.50   133.6  117.3  2.21x faster      6.8      840
  cp3         45.49    28.56   211.9   91.1      baseline     10.2      508
  java        74.94    73.54   83.05    5.2  1.65x slower     40.3        1
  js          114.0    112.2   114.9    1.1  2.51x slower     49.3        -
  cpp         147.8    146.0   217.3   19.4  3.25x slower      7.3       72
  python      219.1    215.3   240.5    4.7  4.82x slower     17.2        -
    ✓  output verified: 8/8 match oracle '32767\n44205'

gate: BIG WARN (fix this): parent-tree: cp3 45 ms is 2.21x rust (21 ms), tripwire 1.20x
gate: BIG WARN (fix this): parent-tree: cp3 45 ms is 2.34x go (19 ms), tripwire 1.00x
```
<!-- test:parent-tree:end -->

<!-- test:records:start -->
### records
_Updated 2026-12-13T16:31:19 by `python benchmarks/runner/run_benchmark.py --only sort-comparator,dp-algorithms,fannkuch-redux,avl-tree,bst-ops,parent-tree,binary-search-heap,tree-walk,records,spectral-norm,embedding-cosine-search,particles,nbody,sum-array,typed-array-sum,binary-serialization,json-parse-large,json-roundtrip,json-stream-incremental,json-schema-validation,regex-redux,regex-scan,fasta,tokenizer-bpe,base64-hex,string-builder,os-probe,path-join,buffer-copy,prompt-context-builder,subprocess-streaming,state-hibernate-resume,map-churn,small-map-churn,set-growth,ordered-map-churn,zero-copy-buffer-slice,hello-world,tool-dispatch,sieve,string-churn,array-sort,array-parallel-sort --reps 5 --hello-reps 15 --cp3c build/windows-release/bin/cp3c.exe --results C:\Users\KRISHN~1\AppData\Local\Temp\cp3-bench-all`._

```text
  ◆ records  expected = 100000
17463411840 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%        vs cp3  RSS MiB  bin KiB
  ─────────────────────────────────────────────────────────────────────────
  rust        20.01    18.71   128.5  116.4  1.43x faster     11.8      839
  cpp         23.01    22.51   90.60   80.9  1.25x faster      9.3       47
  goose       24.41    19.70   78.38   71.1  1.18x faster      8.4       58
  cp3         28.70    21.74   224.7  106.1      baseline     10.6      506
  go          28.80    19.01   256.7  143.8  1.00x slower     11.4     1752
  java        95.78    95.10   104.3    4.1  3.34x slower     45.0        2
  js          136.0    122.3   151.7    8.0  4.74x slower     71.8        -
  python      243.1    233.7   258.2    4.0  8.47x slower     26.3        -
    ✓  output verified: 8/8 match oracle '100000\n17463411840'

gate: BIG WARN (fix this): records: cp3 29 ms is 1.25x cpp (23 ms), tripwire 1.20x
gate: BIG WARN (fix this): records: cp3 29 ms is 1.43x rust (20 ms), tripwire 1.20x
```
<!-- test:records:end -->

<!-- test:scene:start -->
### scene
_Updated 2026-12-03T23:52:08 by `python benchmarks/runner/run_benchmark.py --reps 10 --seconds 10`._

```text
  ◆ scene  expected = 23
4747 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%        vs cp3  RSS MiB  bin KiB
  ─────────────────────────────────────────────────────────────────────────
  goose       10.43     9.97   86.96  127.8  1.37x faster      4.3       60
  cpp         14.17     9.96   102.7  120.3  1.01x faster      4.7       54
  cp3         14.34    11.97   212.0  153.5      baseline      5.2      532
  rust        16.26    12.19   245.8  187.5  1.13x slower      3.7      842
  go          18.62    13.97   287.6  189.4  1.30x slower      5.4     1752
  python      40.52    33.00   76.26   29.2  2.83x slower     11.1        -
  js          61.45    58.40   79.94   11.1  4.29x slower     35.5        -
  java        73.05    65.62   98.47   15.6  5.10x slower     38.9        2
    ✓  output verified: 8/8 match oracle '23\n4747'
```
<!-- test:scene:end -->

<!-- test:shipping-quotes:start -->
### shipping-quotes
_Updated 2026-12-19T11:43:22 by `python benchmarks/custom/runner/run_benchmark.py --only buffer-move,shipping-quotes --reps 7 --cp3c build/windows-041-final/bin/cp3c.exe --results build/benchmarks-patch-verification-clean`._

```text
  * shipping-quotes  expected = 4919964972 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%         vs cp3  RSS MiB  bin KiB
  --------------------------------------------------------------------------
  cpp         14.82    13.32   71.64   92.6   1.98x faster      4.6       20
  goose       15.60    14.64   54.80   69.5   1.88x faster      4.8       57
  rust        18.07    17.19   142.9  132.0   1.62x faster      4.8      858
  go          18.67    15.90   209.5  159.1   1.57x faster      6.3     1751
  cp3         29.35    25.42   223.3  111.0       baseline      6.9      515
  js          84.25    72.69   95.93    8.6   2.87x slower     42.3        -
  java        93.61    79.56   118.1   13.3   3.19x slower     40.1        1
  python      684.3    653.3   883.8   13.4  23.31x slower     14.3        -
    +  output verified: 8/8 match oracle '4919964972'

gate: BIG WARN (fix this): shipping-quotes: cp3 29 ms is 1.98x cpp (15 ms), tripwire 1.20x
gate: BIG WARN (fix this): shipping-quotes: cp3 29 ms is 1.62x rust (18 ms), tripwire 1.20x
gate: BIG WARN (fix this): shipping-quotes: cp3 29 ms is 1.57x go (19 ms), tripwire 1.00x
```
<!-- test:shipping-quotes:end -->

<!-- test:tree-walk:start -->
### tree-walk
_Updated 2026-12-13T16:31:01 by `python benchmarks/runner/run_benchmark.py --only sort-comparator,dp-algorithms,fannkuch-redux,avl-tree,bst-ops,parent-tree,binary-search-heap,tree-walk,records,spectral-norm,embedding-cosine-search,particles,nbody,sum-array,typed-array-sum,binary-serialization,json-parse-large,json-roundtrip,json-stream-incremental,json-schema-validation,regex-redux,regex-scan,fasta,tokenizer-bpe,base64-hex,string-builder,os-probe,path-join,buffer-copy,prompt-context-builder,subprocess-streaming,state-hibernate-resume,map-churn,small-map-churn,set-growth,ordered-map-churn,zero-copy-buffer-slice,hello-world,tool-dispatch,sieve,string-churn,array-sort,array-parallel-sort --reps 5 --hello-reps 15 --cp3c build/windows-release/bin/cp3c.exe --results C:\Users\KRISHN~1\AppData\Local\Temp\cp3-bench-all`._

```text
  ◆ tree-walk  expected = 16383
66134180 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms    p95 ms    CV%        vs cp3  RSS MiB  bin KiB
  ───────────────────────────────────────────────────────────────────────────
  go          12.94    11.75  219758.9  223.2  2.12x faster      8.2     1752
  rust        13.71    10.75     109.2  134.6  2.00x faster      3.8      839
  cpp         14.23    13.82     81.97  108.9  1.93x faster      5.0       97
  cp3         27.43    19.96     227.9  110.1      baseline      8.5      508
  python      71.76    66.94     96.78   15.6  2.62x slower     12.5        -
  js          84.05    77.21    1170.9  155.7  3.06x slower     46.3        -
  java        106.2    96.50     152.9   19.2  3.87x slower     38.6        1
    ✓  output verified: 7/7 match oracle '16383\n66134180'

gate: BIG WARN (fix this): tree-walk: cp3 27 ms is 1.93x cpp (14 ms), tripwire 1.20x
gate: BIG WARN (fix this): tree-walk: cp3 27 ms is 2.00x rust (14 ms), tripwire 1.20x
gate: BIG WARN (fix this): tree-walk: cp3 27 ms is 2.12x go (13 ms), tripwire 1.00x
```
<!-- test:tree-walk:end -->

<!-- test:base64-hex:start -->
### base64-hex
_Updated 2026-12-13T16:36:40 by `python benchmarks/runner/run_benchmark.py --only sort-comparator,dp-algorithms,fannkuch-redux,avl-tree,bst-ops,parent-tree,binary-search-heap,tree-walk,records,spectral-norm,embedding-cosine-search,particles,nbody,sum-array,typed-array-sum,binary-serialization,json-parse-large,json-roundtrip,json-stream-incremental,json-schema-validation,regex-redux,regex-scan,fasta,tokenizer-bpe,base64-hex,string-builder,os-probe,path-join,buffer-copy,prompt-context-builder,subprocess-streaming,state-hibernate-resume,map-churn,small-map-churn,set-growth,ordered-map-churn,zero-copy-buffer-slice,hello-world,tool-dispatch,sieve,string-churn,array-sort,array-parallel-sort --reps 5 --hello-reps 15 --cp3c build/windows-release/bin/cp3c.exe --results C:\Users\KRISHN~1\AppData\Local\Temp\cp3-bench-all`._

```text
  ◆ base64-hex  expected = 300003
29759 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%         vs cp3  RSS MiB  bin KiB
  ──────────────────────────────────────────────────────────────────────────
  rust        16.23    15.91   118.5  122.6   1.82x faster      7.0      840
  cpp         18.89    18.03   78.40   87.4   1.57x faster      6.5       21
  go          19.97    18.27   383.9  176.3   1.48x faster      8.1     1752
  goose       21.69    18.99   106.8   97.6   1.36x faster      6.7       59
  cp3         29.58    20.63   322.6  115.7       baseline      6.3      512
  java        108.9    95.36   130.8   12.7   3.68x slower     40.7        2
  js          130.4    125.5   137.2    3.4   4.41x slower     47.5        -
  python      313.0    302.3   335.7    4.3  10.58x slower     18.1        -
    ✓  output verified: 8/8 match oracle '300003\n29759'

gate: BIG WARN (fix this): base64-hex: cp3 30 ms is 1.57x cpp (19 ms), tripwire 1.20x
gate: BIG WARN (fix this): base64-hex: cp3 30 ms is 1.82x rust (16 ms), tripwire 1.20x
gate: BIG WARN (fix this): base64-hex: cp3 30 ms is 1.48x go (20 ms), tripwire 1.00x
```
<!-- test:base64-hex:end -->

<!-- test:char-iteration:start -->
### char-iteration
_Updated 2026-12-13T09:14:24 by `python benchmarks/runner/run_benchmark.py --only char-iteration --reps 5`._

```text
  * char-iteration  expected = 1000000
40484 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%        vs cp3  RSS MiB  bin KiB
  -------------------------------------------------------------------------
  go          21.79    21.36   136.4  115.1  1.29x faster     14.7     1752
  goose       27.13    26.30   71.95   55.7  1.03x faster     12.1       57
  cp3         28.06    25.94   148.2   86.1      baseline     14.4      528
  rust        37.85    35.42   209.6  107.9  1.35x slower     12.4      839
  cpp         42.45    35.73   101.9   51.9  1.51x slower     12.3       21
  js          172.6    168.2   185.5    3.8  6.15x slower     98.1        -
  java        244.1    219.2   358.5   21.5  8.70x slower     46.6        1
  python          -        -       -      -             -     27.8        -
    x python  run failed: [runner] command timed out after 900s and was killed
    +  output verified: 7/7 match oracle '1000000\n40484'

gate: BIG WARN (fix this): char-iteration: cp3 28 ms is 1.29x go (22 ms), tripwire 1.00x
```
<!-- test:char-iteration:end -->

<!-- test:kmp-search:start -->
### kmp-search
_Updated 2026-12-13T09:17:38 by `python benchmarks/runner/run_benchmark.py --only kmp-search --reps 5`._

```text
  * kmp-search  expected = 4
48080 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%         vs cp3  RSS MiB  bin KiB
  --------------------------------------------------------------------------
  rust        12.83    11.95   134.6  148.2   1.65x faster      8.0      841
  goose       13.86    13.66   92.03  105.7   1.53x faster      7.9       58
  go          15.62    15.34   342.9  180.5   1.36x faster      3.6     1752
  cpp         16.63    15.00   94.28  105.0   1.28x faster      6.2       22
  cp3         21.21    16.73   329.0  123.6       baseline     10.9      539
  java        107.4    81.02   118.5   14.7   5.06x slower     40.2        1
  js          141.8    137.1   143.4    1.9   6.69x slower     44.7        -
  python      256.4    251.5   269.2    2.8  12.09x slower     20.6        -
    +  output verified: 8/8 match oracle '4\n48080'

gate: BIG WARN (fix this): kmp-search: cp3 21 ms is 1.28x cpp (17 ms), tripwire 1.20x
gate: BIG WARN (fix this): kmp-search: cp3 21 ms is 1.65x rust (13 ms), tripwire 1.20x
gate: BIG WARN (fix this): kmp-search: cp3 21 ms is 1.36x go (16 ms), tripwire 1.00x
```
<!-- test:kmp-search:end -->

<!-- test:parse-numbers:start -->
### parse-numbers
_Updated 2026-12-13T09:18:35 by `python benchmarks/runner/run_benchmark.py --only parse-numbers --reps 5`._

```text
  * parse-numbers  expected = 200000
61894 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%         vs cp3  RSS MiB  bin KiB
  --------------------------------------------------------------------------
  goose       34.79    33.38   106.8   66.3   2.18x faster     21.5       59
  rust        37.16    36.43   188.3  100.6   2.04x faster     18.6      843
  go          49.22    46.73   419.8  124.9   1.54x faster     21.5     1754
  cp3         75.91    75.05   373.0   81.0       baseline     52.3      533
  cpp         76.72    76.12   155.2   38.1   1.01x slower     18.6       25
  java        173.8    138.8   187.2   11.9   2.29x slower     72.5        2
  js          241.0    226.1   254.0    5.3   3.18x slower    147.7        -
  python     1131.3   1121.6  1138.3    0.6  14.90x slower     51.1        -
    +  output verified: 8/8 match oracle '200000\n61894'

gate: BIG WARN (fix this): parse-numbers: cp3 76 ms is 2.04x rust (37 ms), tripwire 1.20x
gate: BIG WARN (fix this): parse-numbers: cp3 76 ms is 1.54x go (49 ms), tripwire 1.00x
```
<!-- test:parse-numbers:end -->

<!-- test:regex-scan:start -->
### regex-scan
_Updated 2026-12-13T16:35:48 by `python benchmarks/runner/run_benchmark.py --only sort-comparator,dp-algorithms,fannkuch-redux,avl-tree,bst-ops,parent-tree,binary-search-heap,tree-walk,records,spectral-norm,embedding-cosine-search,particles,nbody,sum-array,typed-array-sum,binary-serialization,json-parse-large,json-roundtrip,json-stream-incremental,json-schema-validation,regex-redux,regex-scan,fasta,tokenizer-bpe,base64-hex,string-builder,os-probe,path-join,buffer-copy,prompt-context-builder,subprocess-streaming,state-hibernate-resume,map-churn,small-map-churn,set-growth,ordered-map-churn,zero-copy-buffer-slice,hello-world,tool-dispatch,sieve,string-churn,array-sort,array-parallel-sort --reps 5 --hello-reps 15 --cp3c build/windows-release/bin/cp3c.exe --results C:\Users\KRISHN~1\AppData\Local\Temp\cp3-bench-all`._

```text
  ◆ regex-scan  expected = 735703090 | 240,000-byte text, global [0-9]+ scan, 8 rounds | median/best/p95 ms; CV = vari…
  lang    median ms  best ms  p95 ms    CV%        vs cp3  RSS MiB  bin KiB
  ─────────────────────────────────────────────────────────────────────────
  cp3         32.36    30.70   429.7  118.1      baseline      9.6     1225
  js          89.42    76.84   146.2   27.6  2.76x slower     46.7        -
  go          93.13    90.24   463.8   99.4  2.88x slower     12.1     2074
  python      101.3    99.83   167.4   25.0  3.13x slower     15.3        -
  cpp         124.8    122.2   184.2   19.4  3.86x slower      5.1      130
  java        142.5    139.9   157.6    5.1  4.40x slower     56.0        1
    ✓  output verified: 6/6 match oracle '735703090'
```
<!-- test:regex-scan:end -->

<!-- test:sexp:start -->
### sexp
_Updated 2026-12-13T10:31:37 by `python benchmarks/runner/run_benchmark.py --only sexp --reps 5`._

```text
  * sexp  expected = 56938
13287444230854067034 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%        vs cp3  RSS MiB  bin KiB
  -------------------------------------------------------------------------
  go          11.35    10.92   279.9  183.3  1.35x faster      6.3     1754
  rust        12.39     9.98   162.8  159.0  1.24x faster      5.0      839
  cp3         15.31    13.42   267.2  124.8      baseline      6.5      519
  cpp         18.78    15.24   73.93   74.1  1.23x slower      3.6       52
  java        82.16    72.45   113.1   17.7  5.37x slower     38.8        1
  js          87.93    74.64   120.8   19.0  5.74x slower     46.1        -
  python      109.1    104.6   131.6    9.4  7.12x slower     11.7        -
    +  output verified: 7/7 match oracle '56938\n13287444230854067034'

gate: BIG WARN (fix this): sexp: cp3 15 ms is 1.24x rust (12 ms), tripwire 1.20x
gate: BIG WARN (fix this): sexp: cp3 15 ms is 1.35x go (11 ms), tripwire 1.00x
```
<!-- test:sexp:end -->

<!-- test:string-builder:start -->
### string-builder
_Updated 2026-12-13T16:36:55 by `python benchmarks/runner/run_benchmark.py --only sort-comparator,dp-algorithms,fannkuch-redux,avl-tree,bst-ops,parent-tree,binary-search-heap,tree-walk,records,spectral-norm,embedding-cosine-search,particles,nbody,sum-array,typed-array-sum,binary-serialization,json-parse-large,json-roundtrip,json-stream-incremental,json-schema-validation,regex-redux,regex-scan,fasta,tokenizer-bpe,base64-hex,string-builder,os-probe,path-join,buffer-copy,prompt-context-builder,subprocess-streaming,state-hibernate-resume,map-churn,small-map-churn,set-growth,ordered-map-churn,zero-copy-buffer-slice,hello-world,tool-dispatch,sieve,string-churn,array-sort,array-parallel-sort --reps 5 --hello-reps 15 --cp3c build/windows-release/bin/cp3c.exe --results C:\Users\KRISHN~1\AppData\Local\Temp\cp3-bench-all`._

```text
  ◆ string-builder  expected = 600000
26015 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%         vs cp3  RSS MiB  bin KiB
  ──────────────────────────────────────────────────────────────────────────
  goose       19.89    18.44   104.6  104.6   1.95x faster      8.5       58
  cp3         38.82    32.27   299.2  103.0       baseline     20.1      522
  go          45.96    44.43   399.9  135.9   1.18x slower     22.5     1754
  rust        56.97    34.17   208.0   85.7   1.47x slower     13.3      843
  cpp         110.6    87.22   220.7   41.1   2.85x slower     13.5       24
  java        171.5    159.1   184.4    5.2   4.42x slower     86.8        2
  js          192.9    191.8   200.7    1.9   4.97x slower     88.6        -
  python      457.1    425.6   486.3    6.0  11.78x slower     22.2        -
    ✓  output verified: 8/8 match oracle '600000\n26015'
```
<!-- test:string-builder:end -->

<!-- test:string-churn:start -->
### string-churn
_Updated 2026-12-13T16:45:05 by `python benchmarks/runner/run_benchmark.py --only sort-comparator,dp-algorithms,fannkuch-redux,avl-tree,bst-ops,parent-tree,binary-search-heap,tree-walk,records,spectral-norm,embedding-cosine-search,particles,nbody,sum-array,typed-array-sum,binary-serialization,json-parse-large,json-roundtrip,json-stream-incremental,json-schema-validation,regex-redux,regex-scan,fasta,tokenizer-bpe,base64-hex,string-builder,os-probe,path-join,buffer-copy,prompt-context-builder,subprocess-streaming,state-hibernate-resume,map-churn,small-map-churn,set-growth,ordered-map-churn,zero-copy-buffer-slice,hello-world,tool-dispatch,sieve,string-churn,array-sort,array-parallel-sort --reps 5 --hello-reps 15 --cp3c build/windows-release/bin/cp3c.exe --results C:\Users\KRISHN~1\AppData\Local\Temp\cp3-bench-all`._

```text
  ◆ string-churn  expected = 852167 | scale: default (50000 iterations) | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms   CV%         vs cp3  RSS MiB  bin KiB
  ─────────────────────────────────────────────────────────────────────────
  cp3         191.7    184.4   345.4  30.0       baseline      6.8      574
  rust        392.3    374.9   557.4  18.3   2.05x slower      5.0      841
  python     2010.2   1962.9  2018.0   1.2  10.49x slower     11.1        -
  cpp        2068.1   2042.9  2128.4   1.6  10.79x slower      5.1       23
  js         2689.9   2669.7  2701.5   0.5  14.03x slower     49.0        -
  java       2809.6   2801.1  2834.3   0.6  14.66x slower    440.8        2
  go         3895.7   3246.6  4203.5  10.1  20.33x slower     90.2     1765
    ✓  output verified: 7/7 match oracle '852167'
```
<!-- test:string-churn:end -->

<!-- test:strings-ops:start -->
### strings-ops
_Updated 2026-12-12T23:45:22 by `python benchmarks/runner/run_benchmark.py --only strings-ops --reps 5`._

```text
  * strings-ops  expected = 20000
29925 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%        vs cp3  RSS MiB  bin KiB
  -------------------------------------------------------------------------
  rust        14.19    13.88   128.1  137.5  1.37x faster      6.0      842
  goose       14.28    13.66   52.20   78.8  1.36x faster      7.1       58
  cpp         17.48    16.41   88.93   89.1  1.11x faster      8.7       23
  cp3         19.48    18.61   293.8  119.8      baseline     12.3      532
  go          19.82    18.77   321.5  168.2  1.02x slower     14.6     1753
  js          108.0    101.2   115.7    5.7  5.54x slower     56.1        -
  java        126.7    109.5   140.7   10.0  6.51x slower     45.0        2
  python      143.7    141.4   183.1   11.7  7.37x slower     17.3        -
    +  output verified: 8/8 match oracle '20000\n29925'

gate: WARN strings-ops: cp3 19 ms is 1.11x cpp (17 ms), watch 1.05x
gate: BIG WARN (fix this): strings-ops: cp3 19 ms is 1.37x rust (14 ms), tripwire 1.20x
```
<!-- test:strings-ops:end -->

<!-- test:strlist:start -->
### strlist
_Updated 2026-12-13T10:33:12 by `python benchmarks/runner/run_benchmark.py --only strlist --reps 5`._

```text
  * strlist  expected = 100000
92177148 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%         vs cp3  RSS MiB  bin KiB
  --------------------------------------------------------------------------
  rust        22.77    22.61   174.4  127.6   1.37x faster     10.1      839
  cpp         24.80    19.45   120.1   98.3   1.26x faster      9.7       47
  go          29.72    26.56   370.4  148.9   1.05x faster     12.0     1751
  cp3         31.24    30.64   353.5  118.0       baseline     14.6      544
  java        140.0    116.7   141.5    8.5   4.48x slower     52.4        1
  js          278.2    265.8   302.7    5.8   8.91x slower     86.1        -
  python      819.6    809.3   837.5    1.5  26.23x slower     18.2        -
    +  output verified: 7/7 match oracle '100000\n92177148'

gate: BIG WARN (fix this): strlist: cp3 31 ms is 1.26x cpp (25 ms), tripwire 1.20x
gate: BIG WARN (fix this): strlist: cp3 31 ms is 1.37x rust (23 ms), tripwire 1.20x
gate: BIG WARN (fix this): strlist: cp3 31 ms is 1.05x go (30 ms), tripwire 1.00x
```
<!-- test:strlist:end -->

<!-- test:template-format:start -->
### template-format
_Updated 2026-12-13T10:27:47 by `python benchmarks/runner/run_benchmark.py --only template-format --reps 5`._

```text
  * template-format  expected = 20000
28308 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%         vs cp3  RSS MiB  bin KiB
  --------------------------------------------------------------------------
  rust        16.59    16.38   123.4  124.0   1.63x faster      4.7      844
  goose       19.28    19.10   91.76   83.6   1.40x faster      4.4       61
  go          24.81    20.96   371.9  159.3   1.09x faster      6.2     1756
  cp3         27.05    25.00   248.8  108.4       baseline      6.7      539
  cpp         40.20    38.12   80.91   36.1   1.49x slower      4.2       24
  java        110.4    109.3   125.6    6.2   4.08x slower     52.7        3
  js          130.5    122.3   154.7    9.7   4.83x slower     45.6        -
  python      441.7    424.4   477.6    4.4  16.33x slower     11.7        -
    +  output verified: 8/8 match oracle '20000\n28308'

gate: BIG WARN (fix this): template-format: cp3 27 ms is 1.63x rust (17 ms), tripwire 1.20x
gate: BIG WARN (fix this): template-format: cp3 27 ms is 1.09x go (25 ms), tripwire 1.00x
```
<!-- test:template-format:end -->

<!-- test:tokenizer-bpe:start -->
### tokenizer-bpe
_Updated 2026-12-13T16:36:26 by `python benchmarks/runner/run_benchmark.py --only sort-comparator,dp-algorithms,fannkuch-redux,avl-tree,bst-ops,parent-tree,binary-search-heap,tree-walk,records,spectral-norm,embedding-cosine-search,particles,nbody,sum-array,typed-array-sum,binary-serialization,json-parse-large,json-roundtrip,json-stream-incremental,json-schema-validation,regex-redux,regex-scan,fasta,tokenizer-bpe,base64-hex,string-builder,os-probe,path-join,buffer-copy,prompt-context-builder,subprocess-streaming,state-hibernate-resume,map-churn,small-map-churn,set-growth,ordered-map-churn,zero-copy-buffer-slice,hello-world,tool-dispatch,sieve,string-churn,array-sort,array-parallel-sort --reps 5 --hello-reps 15 --cp3c build/windows-release/bin/cp3c.exe --results C:\Users\KRISHN~1\AppData\Local\Temp\cp3-bench-all`._

```text
  ◆ tokenizer-bpe  expected = 233339
6459
66666
1 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms   CV%         vs cp3  RSS MiB  bin KiB
  ─────────────────────────────────────────────────────────────────────────
  cpp         36.17    36.03   94.93  54.2   1.78x faster     10.1       25
  goose       41.80    38.18   122.1  64.3   1.54x faster     11.8       64
  cp3         64.29    57.48   356.5  89.8       baseline     21.2      550
  rust        71.13    68.53   234.5  70.9   1.11x slower     11.5      844
  go          84.12    72.75   403.8  96.7   1.31x slower     27.8     1756
  java        142.4    132.8   182.8  13.4   2.22x slower     77.6        3
  js          346.5    336.2   386.1   5.6   5.39x slower    154.5        -
  python     1833.6   1622.6  1967.1   7.4  28.52x slower     25.5        -
    ✓  output verified: 8/8 match oracle '233339\n6459\n66666\n1'

gate: BIG WARN (fix this): tokenizer-bpe: cp3 64 ms is 1.78x cpp (36 ms), tripwire 1.20x
```
<!-- test:tokenizer-bpe:end -->

<!-- test:trie:start -->
### trie
_Updated 2026-12-13T11:03:34 by `python benchmarks/runner/run_benchmark.py --only trie --reps 5`._

```text
  * trie  expected = 264534
25805 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%        vs cp3  RSS MiB  bin KiB
  -------------------------------------------------------------------------
  goose       68.88    68.06   164.5   48.5  2.38x faster     10.7       58
  go          75.93    75.00   436.6  109.0  2.16x faster     16.2     1752
  cpp         77.01    75.73   159.6   39.0  2.13x faster     16.9       21
  rust        124.9    116.2   271.1   43.2  1.31x faster     21.1      843
  java        126.4    123.1   134.4    3.4  1.30x faster     46.7        2
  cp3         163.8    153.7   373.1   43.1      baseline     48.1      539
  js          324.9    323.2   343.3    2.6  1.98x slower     89.0        -
  python      946.6    940.2   987.1    2.0  5.78x slower     39.9        -
    +  output verified: 8/8 match oracle '264534\n25805'

gate: BIG WARN (fix this): trie: cp3 164 ms is 2.13x cpp (77 ms), tripwire 1.20x
gate: BIG WARN (fix this): trie: cp3 164 ms is 1.31x rust (125 ms), tripwire 1.20x
gate: BIG WARN (fix this): trie: cp3 164 ms is 2.16x go (76 ms), tripwire 1.00x
gate: BIG WARN (fix this): trie: cp3 164 ms is 1.30x java (126 ms), tripwire 1.00x
```
<!-- test:trie:end -->

<!-- test:unicode-upper:start -->
### unicode-upper
_Updated 2026-12-12T23:56:58 by `python benchmarks/runner/run_benchmark.py --only unicode-upper --reps 5`._

```text
  * unicode-upper  expected = 200000
60754 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%         vs cp3  RSS MiB  bin KiB
  --------------------------------------------------------------------------
  rust        15.17    12.27   181.2  145.7   1.16x faster      5.8      839
  cpp         17.49    15.07   113.6  119.5   1.01x faster      5.8       21
  cp3         17.64    16.75   127.0  124.3       baseline      8.2      526
  go          19.60    15.39   338.4  175.1   1.11x slower      7.3     1751
  goose       21.07    19.32   120.8  109.7   1.19x slower      6.3       57
  java        80.47    79.29   90.54    5.7   4.56x slower     41.2        1
  js          96.43    95.29   101.8    2.8   5.47x slower     46.1        -
  python      233.5    227.5   267.0    6.8  13.23x slower     12.6        -
    +  output verified: 8/8 match oracle '200000\n60754'

gate: WARN unicode-upper: cp3 18 ms is 1.16x rust (15 ms), watch 1.05x
```
<!-- test:unicode-upper:end -->

<!-- test:utf8-text:start -->
### utf8-text
_Updated 2026-12-13T10:35:44 by `python benchmarks/runner/run_benchmark.py --only utf8-text --reps 5`._

```text
  * utf8-text  expected = 78156718 | 417,792-byte UTF-8 text, 32 manual decode rounds | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms   CV%         vs cp3  RSS MiB  bin KiB
  -------------------------------------------------------------------------
  cpp         48.87    45.29   131.8  53.9   1.35x faster      5.1       21
  rust        50.59    49.15   210.3  86.5   1.31x faster      5.1      840
  go          52.01    50.93   256.5  98.7   1.27x faster      6.4     1756
  cp3         66.19    64.06   356.7  86.4       baseline      7.1      540
  java        131.1    118.5   136.1   6.5   1.98x slower     42.3        2
  js          199.0    186.7   224.7   8.0   3.01x slower     43.3        -
  python     2226.2   2217.0  2421.7   4.1  33.63x slower     12.5        -
    +  output verified: 7/7 match oracle '78156718'

gate: BIG WARN (fix this): utf8-text: cp3 66 ms is 1.35x cpp (49 ms), tripwire 1.20x
gate: BIG WARN (fix this): utf8-text: cp3 66 ms is 1.31x rust (51 ms), tripwire 1.20x
gate: BIG WARN (fix this): utf8-text: cp3 66 ms is 1.27x go (52 ms), tripwire 1.00x
```
<!-- test:utf8-text:end -->

<!-- test:word-frequency:start -->
### word-frequency
_Updated 2026-12-13T11:05:14 by `python benchmarks/runner/run_benchmark.py --only word-frequency --reps 5`._

```text
  * word-frequency  expected = 37425343 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%        vs cp3  RSS MiB  bin KiB
  -------------------------------------------------------------------------
  go          65.10    47.76   332.4  106.8  1.66x faster      6.1     1762
  rust        66.80    64.03   221.6   70.8  1.62x faster      4.8      847
  cpp         68.15    59.63   111.8   28.8  1.59x faster      4.7       23
  cp3         108.1    106.7   406.4   67.8      baseline      6.8      821
  java        143.9    137.7   173.0    9.5  1.33x slower     73.1        1
  js          229.1    218.2   237.8    3.1  2.12x slower     41.3        -
  python      661.5    651.0   690.1    2.3  6.12x slower     11.1        -
    +  output verified: 7/7 match oracle '37425343'

gate: BIG WARN (fix this): word-frequency: cp3 108 ms is 1.59x cpp (68 ms), tripwire 1.20x
gate: BIG WARN (fix this): word-frequency: cp3 108 ms is 1.62x rust (67 ms), tripwire 1.20x
gate: BIG WARN (fix this): word-frequency: cp3 108 ms is 1.66x go (65 ms), tripwire 1.00x
```
<!-- test:word-frequency:end -->

<!-- test:async-frame-capture:start -->
### async-frame-capture
_Updated 2026-12-10T09:43:07 by `python benchmarks/runner/run_benchmark.py --only sse-stream-parser,json-stream-incremental,http-client-concurrent,prompt-context-builder,tokenizer-bpe,json-schema-validation,tool-dispatch,context-deduplication,embedding-cosine-search,binary-serialization,async-task-density,async-task-churn,state-hibernate-resume,actor-mailbox,actor-ping-pong,actor-broadcast,recursive-task-spawn,dag-scheduler,worker-transfer,durable-checkpoint,subprocess-streaming,runtime-soak,promise-chain,async-frame-capture,refcount-churn,cyclic-object-graph,zero-copy-buffer-slice,bounded-async-queue,async-cancellation,timer-density --reps 1`._

```text
  * async-frame-capture  expected = 795404 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms  CV%        vs cp3  RSS MiB  bin KiB
  -----------------------------------------------------------------------
  cp3         380.4    380.4   380.4    -      baseline     80.2      594
  js          532.4    532.4   532.4    -  1.40x slower    289.7        -
  go          806.7    806.7   806.7    -  2.12x slower    693.0     1760
  java       1430.8   1430.8  1430.8    -  3.76x slower    277.4        3
  python     1553.6   1553.6  1553.6    -  4.08x slower    192.7        -
    +  output verified: 5/5 match oracle '795404'
```
<!-- test:async-frame-capture:end -->

<!-- test:async-task-density:start -->
### async-task-density
_Updated 2026-12-10T09:25:50 by `python benchmarks/runner/run_benchmark.py --only sse-stream-parser,json-stream-incremental,http-client-concurrent,prompt-context-builder,tokenizer-bpe,json-schema-validation,tool-dispatch,context-deduplication,embedding-cosine-search,binary-serialization,async-task-density,async-task-churn,state-hibernate-resume,actor-mailbox,actor-ping-pong,actor-broadcast,recursive-task-spawn,dag-scheduler,worker-transfer,durable-checkpoint,subprocess-streaming,runtime-soak,promise-chain,async-frame-capture,refcount-churn,cyclic-object-graph,zero-copy-buffer-slice,bounded-async-queue,async-cancellation,timer-density --reps 1`._

```text
  * async-task-density  expected = 80000
462999973 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms   p95 ms  CV%         vs cp3  RSS MiB  bin KiB
  -------------------------------------------------------------------------
  cp3        2508.0   2508.0   2508.0    -       baseline     97.6      600
  js         5702.1   5702.1   5702.1    -   2.27x slower    232.1        -
  java      15262.7  15262.7  15262.7    -   6.09x slower    285.6        3
  go        15306.4  15306.4  15306.4    -   6.10x slower    535.9     1760
  python    72873.2  72873.2  72873.2    -  29.06x slower    126.5        -
    +  output verified: 5/5 match oracle '80000\n462999973'
```
<!-- test:async-task-density:end -->

<!-- test:context-deduplication:start -->
### context-deduplication
_Updated 2026-12-13T11:06:41 by `python benchmarks/runner/run_benchmark.py --only context-deduplication --reps 5`._

```text
  * context-deduplication  expected = 40
696265 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%        vs cp3  RSS MiB  bin KiB
  -------------------------------------------------------------------------
  goose       37.89    36.23   136.0   77.4  4.75x faster      7.1       58
  go          41.80    38.79   393.1  141.4  4.31x faster     10.3     1752
  js          107.3    100.7   128.7    9.7  1.68x faster     47.5        -
  java        118.2    110.6   130.9    7.0  1.52x faster     44.2        2
  rust        175.2    174.3   334.1   34.5  1.03x faster    259.4      840
  cpp         175.4    158.1   190.8    7.7  1.03x faster    259.2       24
  cp3         180.1    165.7   428.9   46.2      baseline    295.0      546
  python      355.8    355.7   396.1    4.9  1.98x slower     14.2        -
    +  output verified: 8/8 match oracle '40\n696265'

gate: BIG WARN (fix this): context-deduplication: cp3 180 ms is 4.31x go (42 ms), tripwire 1.00x
gate: BIG WARN (fix this): context-deduplication: cp3 180 ms is 1.68x js (107 ms), tripwire 1.00x
gate: BIG WARN (fix this): context-deduplication: cp3 180 ms is 1.52x java (118 ms), tripwire 1.00x
```
<!-- test:context-deduplication:end -->

<!-- test:cyclic-object-graph:start -->
### cyclic-object-graph
_Updated 2026-12-10T09:44:12 by `python benchmarks/runner/run_benchmark.py --only sse-stream-parser,json-stream-incremental,http-client-concurrent,prompt-context-builder,tokenizer-bpe,json-schema-validation,tool-dispatch,context-deduplication,embedding-cosine-search,binary-serialization,async-task-density,async-task-churn,state-hibernate-resume,actor-mailbox,actor-ping-pong,actor-broadcast,recursive-task-spawn,dag-scheduler,worker-transfer,durable-checkpoint,subprocess-streaming,runtime-soak,promise-chain,async-frame-capture,refcount-churn,cyclic-object-graph,zero-copy-buffer-slice,bounded-async-queue,async-cancellation,timer-density --reps 1`._

```text
  * cyclic-object-graph  expected = 7372
1501750 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms   p95 ms  CV%         vs cp3  RSS MiB  bin KiB
  -------------------------------------------------------------------------
  goose       118.2    118.2    118.2    -   2.52x faster      4.8       57
  java        190.6    190.6    190.6    -   1.56x faster     54.1        1
  cp3         298.3    298.3    298.3    -       baseline      7.2      550
  rust        300.2    300.2    300.2    -   1.01x slower      4.9      840
  python      494.0    494.0    494.0    -   1.66x slower     27.9        -
  go          519.5    519.5    519.5    -   1.74x slower     11.5     1751
  cpp         566.0    566.0    566.0    -   1.90x slower      5.1       40
  js        11691.8  11691.8  11691.8    -  39.19x slower     43.8        -
    +  output verified: 8/8 match oracle '7372\n1501750'

gate: BIG WARN (fix this): cyclic-object-graph: cp3 298 ms is 1.56x java (191 ms), tripwire 1.00x
```
<!-- test:cyclic-object-graph:end -->

<!-- test:refcount-churn:start -->
### refcount-churn
_Updated 2026-12-13T09:19:27 by `python benchmarks/runner/run_benchmark.py --only refcount-churn --reps 5`._

```text
  * refcount-churn  expected = 772673190 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%          vs cp3  RSS MiB  bin KiB
  ---------------------------------------------------------------------------
  go          43.81    41.89   400.0  134.2    1.23x faster      6.1     1751
  rust        45.48    43.67   215.3   96.4    1.19x faster      5.2      840
  cp3         54.07    51.86   341.7   92.5        baseline      7.1      531
  java        109.2    102.8   115.2    4.7    2.02x slower     39.5        1
  js          178.5    164.2   197.0    6.8    3.30x slower     40.5        -
  cpp         701.2    700.9   818.6    7.2   12.97x slower      4.9       23
  python     6185.4   5780.4  6506.0    4.2  114.41x slower     11.4        -
    +  output verified: 7/7 match oracle '772673190'

gate: WARN refcount-churn: cp3 54 ms is 1.19x rust (45 ms), watch 1.05x
gate: BIG WARN (fix this): refcount-churn: cp3 54 ms is 1.23x go (44 ms), tripwire 1.00x
```
<!-- test:refcount-churn:end -->

<!-- test:runtime-soak:start -->
### runtime-soak
_Updated 2026-12-12T23:53:02 by `python benchmarks/runner/run_benchmark.py --only runtime-soak --reps 5`._

```text
  * runtime-soak  expected = 417395
1 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms   CV%        vs cp3  RSS MiB  bin KiB
  ------------------------------------------------------------------------
  cpp         94.66    90.34   154.1  25.6  1.50x faster      5.2       30
  js          108.4    103.3   145.6  16.1  1.31x faster     44.2        -
  goose       119.7    102.3   203.4  30.2  1.19x faster      4.6       58
  go          126.3    121.5   437.4  74.3  1.13x faster      7.2     1922
  cp3         142.2    134.9   737.9  85.3      baseline     11.0     1772
  java        160.6    154.2   186.1   7.6  1.13x slower     43.1        3
  rust        163.9    123.7   361.7  50.9  1.15x slower      5.2      846
  python     1158.5   1121.1  1184.0   2.2  8.15x slower     23.9        -
    +  output verified: 8/8 match oracle '417395\n1'

gate: BIG WARN (fix this): runtime-soak: cp3 142 ms is 1.50x cpp (95 ms), tripwire 1.20x
gate: BIG WARN (fix this): runtime-soak: cp3 142 ms is 1.13x go (126 ms), tripwire 1.00x
gate: BIG WARN (fix this): runtime-soak: cp3 142 ms is 1.31x js (108 ms), tripwire 1.00x
```
<!-- test:runtime-soak:end -->

<!-- test:zero-copy-buffer-slice:start -->
### zero-copy-buffer-slice
_Updated 2026-12-13T16:42:51 by `python benchmarks/runner/run_benchmark.py --only sort-comparator,dp-algorithms,fannkuch-redux,avl-tree,bst-ops,parent-tree,binary-search-heap,tree-walk,records,spectral-norm,embedding-cosine-search,particles,nbody,sum-array,typed-array-sum,binary-serialization,json-parse-large,json-roundtrip,json-stream-incremental,json-schema-validation,regex-redux,regex-scan,fasta,tokenizer-bpe,base64-hex,string-builder,os-probe,path-join,buffer-copy,prompt-context-builder,subprocess-streaming,state-hibernate-resume,map-churn,small-map-churn,set-growth,ordered-map-churn,zero-copy-buffer-slice,hello-world,tool-dispatch,sieve,string-churn,array-sort,array-parallel-sort --reps 5 --hello-reps 15 --cp3c build/windows-release/bin/cp3c.exe --results C:\Users\KRISHN~1\AppData\Local\Temp\cp3-bench-all`._

```text
  ◆ zero-copy-buffer-slice  expected = 5000000
184935811 | cross-language checksum | median/best/p95 ms; CV = variatio…
  lang    median ms  best ms  p95 ms   CV%        vs cp3  RSS MiB  bin KiB
  ────────────────────────────────────────────────────────────────────────
  rust        56.23    52.42   221.1  84.4  8.21x faster     12.7      839
  cpp         58.56    56.80   130.9  44.1  7.88x faster     12.7       20
  goose       61.01    57.79   160.4  54.7  7.56x faster     12.4       57
  go          90.32    80.76   430.7  98.5  5.11x faster     15.0     1750
  java        153.5    149.7   210.4  15.4  3.01x faster     56.2        1
  cp3         461.5    393.0  1007.7  44.7      baseline     23.1      522
  js          509.1    462.7   548.3   6.7  1.10x slower     50.9        -
  python     3533.4   3443.1  3602.3   2.0  7.66x slower     19.0        -
    ✓  output verified: 8/8 match oracle '5000000\n184935811'

gate: BIG WARN (fix this): zero-copy-buffer-slice: cp3 461 ms is 7.88x cpp (59 ms), tripwire 1.20x
gate: BIG WARN (fix this): zero-copy-buffer-slice: cp3 461 ms is 8.21x rust (56 ms), tripwire 1.20x
gate: BIG WARN (fix this): zero-copy-buffer-slice: cp3 461 ms is 5.11x go (90 ms), tripwire 1.00x
gate: BIG WARN (fix this): zero-copy-buffer-slice: cp3 461 ms is 3.01x java (153 ms), tripwire 1.00x
```
<!-- test:zero-copy-buffer-slice:end -->

<!-- test:compatibility:start -->
### compatibility
_Updated 2026-12-20T20:52:03 by `python benchmarks/custom/runner/run_benchmark.py --cp3c build/scratch/native-interop-clean/build/windows-release/bin/cp3c.exe --only native-install/compatibility,native-install/speed --reps 15 --results build/scratch/native-bench-probe/verified`._

```text
  * compatibility  Native Install / C API compatibility
  CP3 native-install, distinct accepted or rejected public function names
  SDK           accepted  reported  accepted %
  --------------------------------------------
  brotli              17        17     100.00%
  libsodium          753       753     100.00%
  libuv              319       319     100.00%
  mimalloc           229       229     100.00%
  openssl           4672      4672     100.00%
  pcre2              237       237     100.00%
  xxhash              42        42     100.00%
  zlib                89        89     100.00%
  libpq              183       183     100.00%
  cuda_driver        452       452     100.00%
  cuda_runtime       317       317     100.00%
  nvrtc               26        26     100.00%
  cublas             530       530     100.00%
  cudnn              228       228     100.00%
  opencv             395       395     100.00%
  torch              304       304     100.00%
  cpython           1125      1125     100.00%
  numpy_random        68        68     100.00%
  all               9986      9986     100.00%
  C++ only, cv::cuda free function names (excluded from C totals)
  SDK          accepted  reported  accepted %
  -------------------------------------------
  opencv_cuda        17        54      31.48%
  CP3 direct bindings against independent Clang external C names
  SDK           bound  rejected  unreported  external  bound %
  ------------------------------------------------------------
  brotli           17         0           0        17  100.00%
  libsodium       753         0           0       753  100.00%
  libuv           319         0           0       319  100.00%
  mimalloc        220         0           0       220  100.00%
  openssl        4165         0           0      4165  100.00%
  pcre2           237         0           0       237  100.00%
  xxhash           42         0           0        42  100.00%
  zlib             89         0           0        89  100.00%
  libpq           183         0           0       183  100.00%
  cuda_driver     452         0           0       452  100.00%
  cuda_runtime    317         0           0       317  100.00%
  nvrtc            26         0           0        26  100.00%
  cublas          529         0           0       529  100.00%
  cudnn           228         0           0       228  100.00%
  opencv          350         0           0       350  100.00%
  torch           303         0           0       303  100.00%
  cpython        1037         0           0      1037  100.00%
  numpy_random     68         0           0        68  100.00%
  all            9335         0           0      9335  100.00%
  Fixed ABI prototypes (1027 distinct shapes, pointers treated as opaque)
  SDK           excluded  tested   cp3    go    js  python
  --------------------------------------------------------
  brotli               0      17    17    17    17      17
  libsodium            0     753   753   753   753     753
  libuv                2     317   317   317   317     317
  mimalloc             6     214   214   214   214     214
  openssl             20    4145  4145  4145  4145    4145
  pcre2                0     237   237   237   237     237
  xxhash               7      35    35    35    35      35
  zlib                 1      88    88    88    88      88
  libpq                0     183   183   183   183     183
  cuda_driver          4     448   448   448   448     448
  cuda_runtime        12     305   305   305   305     305
  nvrtc                0      26    26    26    26      26
  cublas               0     529   529   529   529     529
  cudnn                0     228   228   228   228     228
  opencv              73     277   277   277   277     277
  torch                2     301   301   301   301     301
  cpython             47     990   990   990   990     990
  numpy_random         0      68    68    68    68      68
  all                174    9161  9161  9161  9161    9161
  Header acceptance excludes unreported declarations. No SDK binaries are invoked.
  Matched probes use generated symbols. They measure ABI binding construction only.
```
<!-- test:compatibility:end -->

<!-- test:speed:start -->
### speed
_Updated 2026-12-20T20:53:04 by `python benchmarks/custom/runner/run_benchmark.py --cp3c build/scratch/native-interop-clean/build/windows-release/bin/cp3c.exe --only native-install/compatibility,native-install/speed --reps 15 --results build/scratch/native-bench-probe/verified`._

```text
  * speed  Native Install / C call speed
  Median ns/call across 15 processes, 524,288 calls per operation
  operation   checksum     cp3       go       js   python
  -------------------------------------------------------
  scalar      66846720   1.369   60.773   26.051  436.836
  label       51609600   1.094   68.182   51.696  491.449
  names       57147392  23.410  119.560   97.159  792.143
  point        6815744   0.920   62.382   38.051  635.908
  write_byte  66846720   1.287   68.513   89.871  880.325
  response    10747904   4.618  102.918  442.625  545.403
  gcc (MinGW-W64 x86_64-ucrt-posix-seh, built by Brecht Sanders, r2) 16.1.0
  JavaScript uses Bun 1.3.14
```
<!-- test:speed:end -->

<!-- test:binary-serialization:start -->
### binary-serialization
_Updated 2026-12-13T16:33:32 by `python benchmarks/runner/run_benchmark.py --only sort-comparator,dp-algorithms,fannkuch-redux,avl-tree,bst-ops,parent-tree,binary-search-heap,tree-walk,records,spectral-norm,embedding-cosine-search,particles,nbody,sum-array,typed-array-sum,binary-serialization,json-parse-large,json-roundtrip,json-stream-incremental,json-schema-validation,regex-redux,regex-scan,fasta,tokenizer-bpe,base64-hex,string-builder,os-probe,path-join,buffer-copy,prompt-context-builder,subprocess-streaming,state-hibernate-resume,map-churn,small-map-churn,set-growth,ordered-map-churn,zero-copy-buffer-slice,hello-world,tool-dispatch,sieve,string-churn,array-sort,array-parallel-sort --reps 5 --hello-reps 15 --cp3c build/windows-release/bin/cp3c.exe --results C:\Users\KRISHN~1\AppData\Local\Temp\cp3-bench-all`._

```text
  ◆ binary-serialization  expected = 2762230
199959979
555859615
305707 | cross-language checksum | median/best/p95 ms…
  lang    median ms  best ms  p95 ms    CV%         vs cp3  RSS MiB  bin KiB
  ──────────────────────────────────────────────────────────────────────────
  goose       23.36    22.03   121.9  102.7   2.10x faster     10.9       60
  cpp         39.28    37.47   95.04   50.4   1.25x faster     20.8       27
  cp3         49.13    45.62   357.0   99.0       baseline     26.2      565
  go          51.17    50.31   370.6  123.5   1.04x slower     24.6     1768
  rust        72.50    51.33   143.0   41.1   1.48x slower     22.5      846
  java        167.6    158.7   185.4    6.3   3.41x slower     76.8        4
  js          294.8    292.8   368.6   10.6   6.00x slower    247.3        -
  python      543.8    530.9   571.8    3.3  11.07x slower     46.5        -
    ✓  output verified: 8/8 match oracle '2762230\n199959979\n555859615\n305707'

gate: BIG WARN (fix this): binary-serialization: cp3 49 ms is 1.25x cpp (39 ms), tripwire 1.20x
```
<!-- test:binary-serialization:end -->

<!-- test:calc:start -->
### calc
_Updated 2026-12-13T10:29:21 by `python benchmarks/runner/run_benchmark.py --only calc --reps 5`._

```text
  * calc  expected = 3750
1250
580458 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%        vs cp3  RSS MiB  bin KiB
  -------------------------------------------------------------------------
  rust        10.65     9.10   169.2  170.5  1.61x faster      5.2      842
  go          14.03    11.80   233.5  171.6  1.22x faster      5.7     1754
  cpp         14.32    12.82   82.03   99.4  1.20x faster      4.7       54
  cp3         17.13    12.32   256.1  124.0      baseline      7.0      526
  goose       27.36     9.59   75.35   71.8  1.60x slower      3.3       58
  python      76.12    73.80   107.6   17.3  4.44x slower     11.4        -
  js          76.59    71.88   89.15    8.3  4.47x slower     45.9        -
  java        93.82    93.17   111.6    9.0  5.48x slower     42.3        2
    +  output verified: 8/8 match oracle '3750\n1250\n580458'

gate: WARN calc: cp3 17 ms is 1.20x cpp (14 ms), watch 1.05x
gate: BIG WARN (fix this): calc: cp3 17 ms is 1.61x rust (11 ms), tripwire 1.20x
gate: BIG WARN (fix this): calc: cp3 17 ms is 1.22x go (14 ms), tripwire 1.00x
```
<!-- test:calc:end -->

<!-- test:date-format:start -->
### date-format
_Updated 2026-12-03T23:45:55 by `python benchmarks/runner/run_benchmark.py --reps 10 --seconds 10`._

```text
  ◆ date-format  expected = 796897 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%        vs cp3  RSS MiB  bin KiB
  ─────────────────────────────────────────────────────────────────────────
  cp3         24.36    23.70   193.8  121.8      baseline      6.0      551
  cpp         27.49    24.82   89.27   56.8  1.13x slower      4.8       51
  go          31.27    28.32   397.7  170.6  1.28x slower      7.4     1815
  js          89.67    86.47   99.65    4.7  3.68x slower     40.8        -
  java        127.8    110.6   156.7   11.9  5.25x slower     55.1        2
  python      202.3    192.2   234.6    6.8  8.30x slower     11.3        -
    ✓  output verified: 6/6 match oracle '796897'
```
<!-- test:date-format:end -->

<!-- test:durable-checkpoint:start -->
### durable-checkpoint
_Updated 2026-12-12T17:08:16 by `python benchmarks/runner/run_benchmark.py --only durable-checkpoint --reps 5`._

```text
  * durable-checkpoint  expected = 20000
993378 | kill-and-recover checkpoint: 10000 fsync commits, hard-kill, recover to 20000..
  lang    median ms  best ms  p95 ms  CV%        vs cp3  RSS MiB  bin KiB
  -----------------------------------------------------------------------
  goose      3399.7   3399.7  3399.7    -  2.26x faster        -       59
  cpp        6639.5   6639.5  6639.5    -  1.16x faster        -       42
  go         7008.4   7008.4  7008.4    -  1.09x faster        -     1915
  rust       7107.1   7107.1  7107.1    -  1.08x faster        -      849
  js         7137.8   7137.8  7137.8    -  1.07x faster        -        -
  python     7318.9   7318.9  7318.9    -  1.05x faster        -        -
  java       7633.0   7633.0  7633.0    -  1.01x faster        -        5
  cp3        7672.9   7672.9  7672.9    -      baseline        -     1758
    +  output verified: 8/8 match oracle '20000\n993378'

gate: WARN durable-checkpoint: cp3 7673 ms is 1.16x cpp (6640 ms), watch 1.05x
gate: WARN durable-checkpoint: cp3 7673 ms is 1.08x rust (7107 ms), watch 1.05x
gate: BIG WARN (fix this): durable-checkpoint: cp3 7673 ms is 1.09x go (7008 ms), tripwire 1.00x
gate: BIG WARN (fix this): durable-checkpoint: cp3 7673 ms is 1.07x js (7138 ms), tripwire 1.00x
gate: BIG WARN (fix this): durable-checkpoint: cp3 7673 ms is 1.05x python (7319 ms), tripwire 1.00x
gate: BIG WARN (fix this): durable-checkpoint: cp3 7673 ms is 1.01x java (7633 ms), tripwire 1.00x
```
<!-- test:durable-checkpoint:end -->

<!-- test:env-injection:start -->
### env-injection
_Updated 2026-12-03T23:44:37 by `python benchmarks/runner/run_benchmark.py --reps 10 --seconds 10`._

```text
  ◆ env-injection  expected = 133644 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms   CV%        vs cp3  RSS MiB  bin KiB
  ────────────────────────────────────────────────────────────────────────
  cp3         56.44    51.98   285.1  88.8      baseline      6.5      842
  java        124.0    112.1   161.7  11.8  2.20x slower     60.8        1
  rust        132.3    127.6   345.5  42.7  2.34x slower      4.8      840
  go          160.8    156.7   531.3  58.1  2.85x slower     12.6     1755
  cpp         185.3    177.6   262.1  14.5  3.28x slower      4.2       23
  js          346.0    330.8   403.7   7.2  6.13x slower     40.7        -
  python      388.3    383.4   424.3   4.2  6.88x slower     11.1        -
    ✓  output verified: 7/7 match oracle '133644'
```
<!-- test:env-injection:end -->

<!-- test:file-roundtrip:start -->
### file-roundtrip
_Updated 2026-12-03T23:45:12 by `python benchmarks/runner/run_benchmark.py --reps 10 --seconds 10`._

```text
  ◆ file-roundtrip  expected = 698140 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms   CV%        vs cp3  RSS MiB  bin KiB
  ────────────────────────────────────────────────────────────────────────
  java        225.3    212.2   251.2   5.6  1.46x faster     43.6        2
  rust        286.5    241.6   636.3  38.6  1.15x faster      4.9      842
  go          302.1    279.4   715.1  37.6  1.09x faster      8.0     1900
  cp3         329.9    282.9   928.0  51.0      baseline      9.6     1382
  js          350.0    332.9   391.4   4.7  1.06x slower     40.8        -
  python      408.3    382.6   510.3  10.9  1.24x slower     13.9        -
  cpp         452.3    412.5   732.8  20.0  1.37x slower      5.3       35
    ✓  output verified: 7/7 match oracle '698140'

gate: WARN file-roundtrip: cp3 330 ms is 1.15x rust (286 ms), watch 1.05x
gate: BIG WARN (fix this): file-roundtrip: cp3 330 ms is 1.09x go (302 ms), tripwire 1.00x
gate: BIG WARN (fix this): file-roundtrip: cp3 330 ms is 1.46x java (225 ms), tripwire 1.00x
```
<!-- test:file-roundtrip:end -->

<!-- test:json-file-startup:start -->
### json-file-startup
_Updated 2026-12-21T21:27:43 by `python benchmarks/custom/runner/run_benchmark.py --only stdlib/json-file-startup --reps 15 --results build/json-file-startup-final`._

```text
  * json-file-startup  one synchronous file read, JSON parse and print | spawn -> exit wall time; 15 runs | median/best/p95 ms;..
  lang    median ms  best ms  p95 ms    CV%         vs cp3  RSS MiB  bin KiB
  --------------------------------------------------------------------------
  rust        14.12    12.65   231.0  190.5   2.19x faster      5.0     1006
  go          18.20    14.84   20.48  189.6   1.69x faster      6.8     2330
  goose       25.50    18.02   102.3  202.6   1.21x faster      5.1      107
  cp3         30.85    24.45   216.8  147.7       baseline     10.2     1730
  cpp         43.29    37.11   49.51   55.3   1.40x slower      5.1      206
  python      141.4    128.7   165.1    9.3   4.58x slower     13.3        -
  js          141.8    118.5   152.8    8.9   4.60x slower     54.9        -
  dotnet      202.6    168.4   257.1   42.1   6.57x slower     25.0        5
  java        631.4    561.1   680.5    6.1  20.47x slower     70.3        1
    +  output verified: 9/9 match oracle '{"active":true,"contact":{"email":"ada@example.com","name":"Ada Lovelace","phone":"+44
       20 7946 0958"},"id":48271,"items":{"names":["Notebook","Pencil","Eraser"],"quantities":[2,5,1],"tags":["paper","writing","o
       ffice"]},"notes":"Deliver to the \\"front
       desk\\".","priority":false,"shipping":{"city":"London","country":"GB","postalCode":"SW1A 1AA"},"total":93.5}'

gate: BIG WARN (fix this): json-file-startup: cp3 31 ms is 2.19x rust (14 ms), tripwire 1.20x
gate: BIG WARN (fix this): json-file-startup: cp3 31 ms is 1.69x go (18 ms), tripwire 1.00x
```
<!-- test:json-file-startup:end -->

<!-- test:json-parse-large:start -->
### json-parse-large
_Updated 2026-12-13T16:33:54 by `python benchmarks/runner/run_benchmark.py --only sort-comparator,dp-algorithms,fannkuch-redux,avl-tree,bst-ops,parent-tree,binary-search-heap,tree-walk,records,spectral-norm,embedding-cosine-search,particles,nbody,sum-array,typed-array-sum,binary-serialization,json-parse-large,json-roundtrip,json-stream-incremental,json-schema-validation,regex-redux,regex-scan,fasta,tokenizer-bpe,base64-hex,string-builder,os-probe,path-join,buffer-copy,prompt-context-builder,subprocess-streaming,state-hibernate-resume,map-churn,small-map-churn,set-growth,ordered-map-churn,zero-copy-buffer-slice,hello-world,tool-dispatch,sieve,string-churn,array-sort,array-parallel-sort --reps 5 --hello-reps 15 --cp3c build/windows-release/bin/cp3c.exe --results C:\Users\KRISHN~1\AppData\Local\Temp\cp3-bench-all`._

```text
  ◆ json-parse-large  expected = 613781 | 204,472-byte JSON record, 20 parse rounds | median/best/p95 ms; CV = variati…
  lang    median ms  best ms  p95 ms    CV%        vs cp3  RSS MiB  bin KiB
  ─────────────────────────────────────────────────────────────────────────
  cp3         30.07    28.92   320.1  110.8      baseline     14.2      866
  js          106.6    91.61   138.5   17.4  3.54x slower     54.3        -
  go          137.9    129.4   614.4   90.3  4.58x slower     15.4     2154
  python      144.5    142.7   183.1   11.6  4.80x slower     16.6        -
  java        204.7    190.3   221.2    6.0  6.81x slower    129.7        3
    ✓  output verified: 5/5 match oracle '613781'
```
<!-- test:json-parse-large:end -->

<!-- test:json-roundtrip:start -->
### json-roundtrip
_Updated 2026-12-13T16:34:15 by `python benchmarks/runner/run_benchmark.py --only sort-comparator,dp-algorithms,fannkuch-redux,avl-tree,bst-ops,parent-tree,binary-search-heap,tree-walk,records,spectral-norm,embedding-cosine-search,particles,nbody,sum-array,typed-array-sum,binary-serialization,json-parse-large,json-roundtrip,json-stream-incremental,json-schema-validation,regex-redux,regex-scan,fasta,tokenizer-bpe,base64-hex,string-builder,os-probe,path-join,buffer-copy,prompt-context-builder,subprocess-streaming,state-hibernate-resume,map-churn,small-map-churn,set-growth,ordered-map-churn,zero-copy-buffer-slice,hello-world,tool-dispatch,sieve,string-churn,array-sort,array-parallel-sort --reps 5 --hello-reps 15 --cp3c build/windows-release/bin/cp3c.exe --results C:\Users\KRISHN~1\AppData\Local\Temp\cp3-bench-all`._

```text
  ◆ json-roundtrip  expected = 664346 | 20,000 parse+stringify round trips of one 310-byte record | median/best/p95 ms…
  lang    median ms  best ms  p95 ms   CV%        vs cp3  RSS MiB  bin KiB
  ────────────────────────────────────────────────────────────────────────
  cp3         69.56    55.62   307.0  81.3      baseline      6.9      883
  js          126.8    110.3   158.9  15.4  1.82x slower     42.9        -
  go          159.1    147.0   517.9  71.4  2.29x slower     12.6     2154
  java        267.1    253.7   294.3   7.2  3.84x slower    152.8        4
  python      295.4    282.4   343.4   8.0  4.25x slower     12.6        -
    ✓  output verified: 5/5 match oracle '664346'
```
<!-- test:json-roundtrip:end -->

<!-- test:json-schema-validation:start -->
### json-schema-validation
_Updated 2026-12-13T16:35:19 by `python benchmarks/runner/run_benchmark.py --only sort-comparator,dp-algorithms,fannkuch-redux,avl-tree,bst-ops,parent-tree,binary-search-heap,tree-walk,records,spectral-norm,embedding-cosine-search,particles,nbody,sum-array,typed-array-sum,binary-serialization,json-parse-large,json-roundtrip,json-stream-incremental,json-schema-validation,regex-redux,regex-scan,fasta,tokenizer-bpe,base64-hex,string-builder,os-probe,path-join,buffer-copy,prompt-context-builder,subprocess-streaming,state-hibernate-resume,map-churn,small-map-churn,set-growth,ordered-map-churn,zero-copy-buffer-slice,hello-world,tool-dispatch,sieve,string-churn,array-sort,array-parallel-sort --reps 5 --hello-reps 15 --cp3c build/windows-release/bin/cp3c.exe --results C:\Users\KRISHN~1\AppData\Local\Temp\cp3-bench-all`._

```text
  ◆ json-schema-validation  expected = 35232,937,923,994,966,948 | cross-language checksum | median/best/p95 ms; CV = …
  lang    median ms  best ms  p95 ms   CV%        vs cp3  RSS MiB  bin KiB
  ────────────────────────────────────────────────────────────────────────
  goose       32.07    25.64   142.3  95.5  2.46x faster      4.5      103
  cp3         78.99    77.43   472.1  90.3      baseline      6.9      935
  cpp         122.9    119.6   194.0  23.1  1.56x slower      4.8      107
  rust        147.0    137.8   329.4  43.1  1.86x slower      4.8      861
  go          194.8    190.1   573.3  62.3  2.47x slower     14.6     2168
  js          298.8    281.6   325.1   6.3  3.78x slower     51.1        -
  java        391.2    389.8   402.8   1.3  4.95x slower    163.7        7
  python      582.8    576.8   618.3   2.8  7.38x slower     13.2        -
    ✓  output verified: 8/8 match oracle '35232,937,923,994,966,948'
```
<!-- test:json-schema-validation:end -->

<!-- test:json-stream-incremental:start -->
### json-stream-incremental
_Updated 2026-12-13T16:34:46 by `python benchmarks/runner/run_benchmark.py --only sort-comparator,dp-algorithms,fannkuch-redux,avl-tree,bst-ops,parent-tree,binary-search-heap,tree-walk,records,spectral-norm,embedding-cosine-search,particles,nbody,sum-array,typed-array-sum,binary-serialization,json-parse-large,json-roundtrip,json-stream-incremental,json-schema-validation,regex-redux,regex-scan,fasta,tokenizer-bpe,base64-hex,string-builder,os-probe,path-join,buffer-copy,prompt-context-builder,subprocess-streaming,state-hibernate-resume,map-churn,small-map-churn,set-growth,ordered-map-churn,zero-copy-buffer-slice,hello-world,tool-dispatch,sieve,string-churn,array-sort,array-parallel-sort --reps 5 --hello-reps 15 --cp3c build/windows-release/bin/cp3c.exe --results C:\Users\KRISHN~1\AppData\Local\Temp\cp3-bench-all`._

```text
  ◆ json-stream-incremental  expected = 647211,120000 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms   CV%        vs cp3  RSS MiB  bin KiB
  ────────────────────────────────────────────────────────────────────────
  goose       46.77    40.09   156.5  74.9  2.83x faster     11.9       59
  rust        65.31    54.69   210.9  73.5  2.03x faster     12.2      842
  cpp         73.42    71.00   134.0  32.6  1.81x faster     12.2       52
  cp3         132.6    128.9   489.5  67.5      baseline     34.6      874
  java        198.5    186.5   203.1   3.5  1.50x slower     72.9        3
  go          225.5    223.1   620.6  58.3  1.70x slower     25.7     2154
  js          320.0    317.5   377.7   8.3  2.41x slower    151.5        -
  python     1105.1   1048.5  1138.6   3.3  8.34x slower     43.1        -
    ✓  output verified: 8/8 match oracle '647211,120000'

gate: BIG WARN (fix this): json-stream-incremental: cp3 133 ms is 1.81x cpp (73 ms), tripwire 1.20x
gate: BIG WARN (fix this): json-stream-incremental: cp3 133 ms is 2.03x rust (65 ms), tripwire 1.20x
```
<!-- test:json-stream-incremental:end -->

<!-- test:math-kernel:start -->
### math-kernel
_Updated 2026-12-03T23:40:06 by `python benchmarks/runner/run_benchmark.py --reps 10 --seconds 10`._

```text
  ◆ math-kernel  expected = 177047762 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%         vs cp3  RSS MiB  bin KiB
  ──────────────────────────────────────────────────────────────────────────
  cpp         44.69    41.23   126.6   50.1   1.06x faster      4.2       23
  cp3         47.49    45.71   243.6   85.6       baseline      6.0      536
  rust        48.63    45.30   271.8  100.6   1.02x slower      4.7      840
  go          111.0    84.87   502.5   84.7   2.34x slower      5.9     1762
  js          114.6    102.9   284.7   41.0   2.41x slower     40.4        -
  java        184.3    163.0   190.4    5.7   3.88x slower     39.3        1
  python     3036.6   2520.7  5515.0   25.4  63.94x slower     11.2        -
    ✓  output verified: 7/7 match oracle '177047762'

gate: WARN math-kernel: cp3 47 ms is 1.06x cpp (45 ms), watch 1.05x
```
<!-- test:math-kernel:end -->

<!-- test:os-probe:start -->
### os-probe
_Updated 2026-12-13T16:37:23 by `python benchmarks/runner/run_benchmark.py --only sort-comparator,dp-algorithms,fannkuch-redux,avl-tree,bst-ops,parent-tree,binary-search-heap,tree-walk,records,spectral-norm,embedding-cosine-search,particles,nbody,sum-array,typed-array-sum,binary-serialization,json-parse-large,json-roundtrip,json-stream-incremental,json-schema-validation,regex-redux,regex-scan,fasta,tokenizer-bpe,base64-hex,string-builder,os-probe,path-join,buffer-copy,prompt-context-builder,subprocess-streaming,state-hibernate-resume,map-churn,small-map-churn,set-growth,ordered-map-churn,zero-copy-buffer-slice,hello-world,tool-dispatch,sieve,string-churn,array-sort,array-parallel-sort --reps 5 --hello-reps 15 --cp3c build/windows-release/bin/cp3c.exe --results C:\Users\KRISHN~1\AppData\Local\Temp\cp3-bench-all`._

```text
  ◆ os-probe  expected = 208981 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%         vs cp3  RSS MiB  bin KiB
  ──────────────────────────────────────────────────────────────────────────
  cp3         23.57    16.84   454.8  126.3       baseline      8.9      732
  java        222.0    216.8   233.1    3.2   9.42x slower     42.9        2
  cpp         263.0    261.3   346.8   13.5  11.16x slower      4.7       21
  go          507.5    491.9   862.7   28.0  21.53x slower     12.2     1758
  python      632.0    622.7   688.1    4.1  26.81x slower     14.3        -
  js         2101.3   1985.4  2277.5    5.0  89.15x slower     44.2        -
    ✓  output verified: 6/6 match oracle '208981'
```
<!-- test:os-probe:end -->

<!-- test:particles:start -->
### particles
_Updated 2026-12-13T16:32:08 by `python benchmarks/runner/run_benchmark.py --only sort-comparator,dp-algorithms,fannkuch-redux,avl-tree,bst-ops,parent-tree,binary-search-heap,tree-walk,records,spectral-norm,embedding-cosine-search,particles,nbody,sum-array,typed-array-sum,binary-serialization,json-parse-large,json-roundtrip,json-stream-incremental,json-schema-validation,regex-redux,regex-scan,fasta,tokenizer-bpe,base64-hex,string-builder,os-probe,path-join,buffer-copy,prompt-context-builder,subprocess-streaming,state-hibernate-resume,map-churn,small-map-churn,set-growth,ordered-map-churn,zero-copy-buffer-slice,hello-world,tool-dispatch,sieve,string-churn,array-sort,array-parallel-sort --reps 5 --hello-reps 15 --cp3c build/windows-release/bin/cp3c.exe --results C:\Users\KRISHN~1\AppData\Local\Temp\cp3-bench-all`._

```text
  ◆ particles  expected = 5000
28315536 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%         vs cp3  RSS MiB  bin KiB
  ──────────────────────────────────────────────────────────────────────────
  rust        10.55     9.91   105.4  142.6   1.57x faster      2.6      839
  go          16.47    14.27   225.0  161.5   1.01x faster      4.4     1752
  cp3         16.59    15.62   230.3  123.8       baseline      6.1      546
  goose       18.43    14.88   71.22   81.9   1.11x slower      4.2       58
  cpp         31.60    17.36   66.55   56.1   1.90x slower      4.6       45
  js          83.32    76.81   158.8   35.8   5.02x slower     43.0        -
  java        95.39    92.75   163.0   27.1   5.75x slower     38.1        1
  python      476.9    459.4   630.5   13.7  28.74x slower     11.9        -
    ✓  output verified: 8/8 match oracle '5000\n28315536'

gate: BIG WARN (fix this): particles: cp3 17 ms is 1.57x rust (11 ms), tripwire 1.20x
gate: BIG WARN (fix this): particles: cp3 17 ms is 1.01x go (16 ms), tripwire 1.00x
```
<!-- test:particles:end -->

<!-- test:path-join:start -->
### path-join
_Updated 2026-12-13T16:37:52 by `python benchmarks/runner/run_benchmark.py --only sort-comparator,dp-algorithms,fannkuch-redux,avl-tree,bst-ops,parent-tree,binary-search-heap,tree-walk,records,spectral-norm,embedding-cosine-search,particles,nbody,sum-array,typed-array-sum,binary-serialization,json-parse-large,json-roundtrip,json-stream-incremental,json-schema-validation,regex-redux,regex-scan,fasta,tokenizer-bpe,base64-hex,string-builder,os-probe,path-join,buffer-copy,prompt-context-builder,subprocess-streaming,state-hibernate-resume,map-churn,small-map-churn,set-growth,ordered-map-churn,zero-copy-buffer-slice,hello-world,tool-dispatch,sieve,string-churn,array-sort,array-parallel-sort --reps 5 --hello-reps 15 --cp3c build/windows-release/bin/cp3c.exe --results C:\Users\KRISHN~1\AppData\Local\Temp\cp3-bench-all`._

```text
  ◆ path-join  expected = 425577 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms   CV%         vs cp3  RSS MiB  bin KiB
  ─────────────────────────────────────────────────────────────────────────
  cp3         57.68    52.46   227.8  71.7       baseline      6.7      528
  go          76.71    69.34   248.7  69.0   1.33x slower     12.2     1768
  rust        163.0    148.1   311.0  37.0   2.83x slower      4.8      841
  java        336.7    324.5   342.8   2.4   5.84x slower    146.7        1
  js          451.3    410.1   551.4  11.5   7.82x slower     44.0        -
  cpp         497.5    495.3   558.7   5.4   8.63x slower      4.9       31
  python      779.6    778.0   830.8   2.9  13.52x slower     11.1        -
    ✓  output verified: 7/7 match oracle '425577'
```
<!-- test:path-join:end -->

<!-- test:prompt-context-builder:start -->
### prompt-context-builder
_Updated 2026-12-13T16:38:50 by `python benchmarks/runner/run_benchmark.py --only sort-comparator,dp-algorithms,fannkuch-redux,avl-tree,bst-ops,parent-tree,binary-search-heap,tree-walk,records,spectral-norm,embedding-cosine-search,particles,nbody,sum-array,typed-array-sum,binary-serialization,json-parse-large,json-roundtrip,json-stream-incremental,json-schema-validation,regex-redux,regex-scan,fasta,tokenizer-bpe,base64-hex,string-builder,os-probe,path-join,buffer-copy,prompt-context-builder,subprocess-streaming,state-hibernate-resume,map-churn,small-map-churn,set-growth,ordered-map-churn,zero-copy-buffer-slice,hello-world,tool-dispatch,sieve,string-churn,array-sort,array-parallel-sort --reps 5 --hello-reps 15 --cp3c build/windows-release/bin/cp3c.exe --results C:\Users\KRISHN~1\AppData\Local\Temp\cp3-bench-all`._

```text
  ◆ prompt-context-builder  expected = 992524290 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms   CV%        vs cp3  RSS MiB  bin KiB
  ────────────────────────────────────────────────────────────────────────
  goose       305.5    288.0   416.6  16.6  1.38x faster      5.0       58
  cp3         420.7    413.6   584.3  16.1      baseline      9.4      594
  go          508.1    482.4   881.9  29.6  1.21x slower     35.7     1770
  cpp         567.3    541.3   594.3   3.5  1.35x slower      6.1       29
  java        762.9    755.6   788.9   1.7  1.81x slower    390.2        3
  rust        766.2    740.1   881.3   8.1  1.82x slower      8.4      846
  js          937.3    928.0   970.3   1.8  2.23x slower    117.3        -
  python     1326.1   1292.0  1364.1   2.0  3.15x slower     14.3        -
    ✓  output verified: 8/8 match oracle '992524290'
```
<!-- test:prompt-context-builder:end -->

<!-- test:respond:start -->
### respond
_Updated 2026-12-13T09:19:51 by `python benchmarks/runner/run_benchmark.py --only respond --reps 5`._

```text
  * respond  expected = 578079
3348416444655930007 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%         vs cp3  RSS MiB  bin KiB
  --------------------------------------------------------------------------
  rust        11.66    11.30   176.7  152.3   1.32x faster      5.0      841
  goose       13.65    11.09   94.83  125.1   1.12x faster      4.8       58
  go          14.95    13.97   350.8  182.1   1.03x faster     10.6     1756
  cp3         15.34    13.56   327.2  129.4       baseline      8.0      538
  cpp         17.83    14.94   85.04  100.2   1.16x slower      3.3       50
  java        97.80    92.35   123.8   15.0   6.37x slower     43.8        2
  js          122.6    118.2   133.8    4.9   7.99x slower     61.7        -
  python     1002.6    978.2  2058.6   39.7  65.34x slower     13.2        -
    +  output verified: 8/8 match oracle '578079\n3348416444655930007'

gate: BIG WARN (fix this): respond: cp3 15 ms is 1.32x rust (12 ms), tripwire 1.20x
gate: BIG WARN (fix this): respond: cp3 15 ms is 1.03x go (15 ms), tripwire 1.00x
```
<!-- test:respond:end -->

<!-- test:sha256-churn:start -->
### sha256-churn
_Updated 2026-12-03T23:38:39 by `python benchmarks/runner/run_benchmark.py --reps 10 --seconds 10`._

```text
  ◆ sha256-churn  expected = 218229 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%        vs cp3  RSS MiB  bin KiB
  ─────────────────────────────────────────────────────────────────────────
  cp3         25.96    21.57   272.6  140.1      baseline      6.4      779
  go          58.43    56.56   373.8  109.7  2.25x slower      5.9     1922
  python      141.1    134.8   252.7   23.3  5.43x slower     13.4        -
  js          153.0    138.9   267.7   25.4  5.89x slower     42.0        -
  java        173.9    167.8   189.3    4.4  6.70x slower     50.1        1
    ✓  output verified: 5/5 match oracle '218229'
```
<!-- test:sha256-churn:end -->

<!-- test:sse-stream-parser:start -->
### sse-stream-parser
_Updated 2026-12-13T10:22:24 by `python benchmarks/runner/run_benchmark.py --only sse-stream-parser --reps 5`._

```text
  * sse-stream-parser  expected = 300000
150657 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms   CV%        vs cp3  RSS MiB  bin KiB
  ------------------------------------------------------------------------
  cpp         97.54    96.57   183.0  32.5  1.69x faster     21.0       29
  goose       114.6    113.0   188.6  25.1  1.44x faster     20.5       60
  rust        140.5    138.0   334.4  48.5  1.17x faster     20.9      844
  cp3         164.7    163.2   281.7  27.9      baseline     57.3      938
  go          382.0    355.5  1550.4  76.4  2.32x slower     60.8     2160
  python     1004.4    997.7  1060.2   2.5  6.10x slower     63.5        -
  js         1093.8   1066.6  1199.7   4.8  6.64x slower    292.8        -
  java            -        -       -     -             -        -        2
    x java  run failed: [runner] command timed out after 900s and was killed
    +  output verified: 7/7 match oracle '300000\n150657'

gate: BIG WARN (fix this): sse-stream-parser: cp3 165 ms is 1.69x cpp (98 ms), tripwire 1.20x
gate: WARN sse-stream-parser: cp3 165 ms is 1.17x rust (141 ms), watch 1.05x
```
<!-- test:sse-stream-parser:end -->

<!-- test:state-hibernate-resume:start -->
### state-hibernate-resume
_Updated 2026-12-13T16:41:22 by `python benchmarks/runner/run_benchmark.py --only sort-comparator,dp-algorithms,fannkuch-redux,avl-tree,bst-ops,parent-tree,binary-search-heap,tree-walk,records,spectral-norm,embedding-cosine-search,particles,nbody,sum-array,typed-array-sum,binary-serialization,json-parse-large,json-roundtrip,json-stream-incremental,json-schema-validation,regex-redux,regex-scan,fasta,tokenizer-bpe,base64-hex,string-builder,os-probe,path-join,buffer-copy,prompt-context-builder,subprocess-streaming,state-hibernate-resume,map-churn,small-map-churn,set-growth,ordered-map-churn,zero-copy-buffer-slice,hello-world,tool-dispatch,sieve,string-churn,array-sort,array-parallel-sort --reps 5 --hello-reps 15 --cp3c build/windows-release/bin/cp3c.exe --results C:\Users\KRISHN~1\AppData\Local\Temp\cp3-bench-all`._

```text
  ◆ state-hibernate-resume  expected = 91568022 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms   CV%        vs cp3  RSS MiB  bin KiB
  ────────────────────────────────────────────────────────────────────────
  goose       128.4    117.9   205.6  24.4  6.77x faster     34.8       60
  cpp         250.6    229.0   285.1   8.4  3.47x faster     36.8       41
  rust        295.1    277.0   389.5  14.5  2.95x faster     34.8      849
  java        327.0    298.7   354.4   7.1  2.66x faster    174.9        4
  js          388.8    365.1   400.0   3.6  2.24x faster    188.3        -
  go          833.3    816.2  1184.3  17.8  1.04x faster     67.0     2322
  cp3         869.7    309.2  1565.5  48.3      baseline    119.1     1785
  python     1327.6   1305.3  1386.3   2.3  1.53x slower     71.1        -
    ✓  output verified: 8/8 match oracle '91568022'

gate: BIG WARN (fix this): state-hibernate-resume: cp3 870 ms is 3.47x cpp (251 ms), tripwire 1.20x
gate: BIG WARN (fix this): state-hibernate-resume: cp3 870 ms is 2.95x rust (295 ms), tripwire 1.20x
gate: BIG WARN (fix this): state-hibernate-resume: cp3 870 ms is 1.04x go (833 ms), tripwire 1.00x
gate: BIG WARN (fix this): state-hibernate-resume: cp3 870 ms is 2.24x js (389 ms), tripwire 1.00x
gate: BIG WARN (fix this): state-hibernate-resume: cp3 870 ms is 2.66x java (327 ms), tripwire 1.00x
```
<!-- test:state-hibernate-resume:end -->

<!-- test:subprocess-streaming:start -->
### subprocess-streaming
_Updated 2026-12-13T16:40:38 by `python benchmarks/runner/run_benchmark.py --only sort-comparator,dp-algorithms,fannkuch-redux,avl-tree,bst-ops,parent-tree,binary-search-heap,tree-walk,records,spectral-norm,embedding-cosine-search,particles,nbody,sum-array,typed-array-sum,binary-serialization,json-parse-large,json-roundtrip,json-stream-incremental,json-schema-validation,regex-redux,regex-scan,fasta,tokenizer-bpe,base64-hex,string-builder,os-probe,path-join,buffer-copy,prompt-context-builder,subprocess-streaming,state-hibernate-resume,map-churn,small-map-churn,set-growth,ordered-map-churn,zero-copy-buffer-slice,hello-world,tool-dispatch,sieve,string-churn,array-sort,array-parallel-sort --reps 5 --hello-reps 15 --cp3c build/windows-release/bin/cp3c.exe --results C:\Users\KRISHN~1\AppData\Local\Temp\cp3-bench-all`._

```text
  ◆ subprocess-streaming  expected = stdout_bytes=331 stderr_bytes=331 byte_fold=41634 exit3_count=48 killed_nonzero=1…
  lang    median ms  best ms  p95 ms   CV%        vs cp3  RSS MiB  bin KiB
  ────────────────────────────────────────────────────────────────────────
  js         1672.6   1660.8  1989.6   9.7  1.69x faster     44.7        -
  cpp        2479.2   2418.3  2677.2   4.1  1.14x faster      5.7       28
  python     2483.4   1321.8  2755.8  33.5  1.14x faster     14.2        -
  rust       2484.0   2138.7  2645.4   9.6  1.13x faster      8.2      861
  java       2666.3   2374.9  2861.2   6.7  1.06x faster     48.8        4
  cp3        2819.3   2648.3  3282.8  10.3      baseline     44.5     1592
  go         3067.5   2799.9  3426.2   7.7  1.09x slower     15.1     2140
    ✓  output verified: 7/7 match oracle 'stdout_bytes=331 stderr_bytes=331 byte_fold=41634 exit3_count=48
       killed_nonzero=1'

gate: WARN subprocess-streaming: cp3 2819 ms is 1.14x cpp (2479 ms), watch 1.05x
gate: WARN subprocess-streaming: cp3 2819 ms is 1.13x rust (2484 ms), watch 1.05x
gate: BIG WARN (fix this): subprocess-streaming: cp3 2819 ms is 1.69x js (1673 ms), tripwire 1.00x
gate: BIG WARN (fix this): subprocess-streaming: cp3 2819 ms is 1.14x python (2483 ms), tripwire 1.00x
gate: BIG WARN (fix this): subprocess-streaming: cp3 2819 ms is 1.06x java (2666 ms), tripwire 1.00x
```
<!-- test:subprocess-streaming:end -->
<!-- latest-by-test:end -->

## Linux live-master checkpoint (2026-12-19, candidate held)

<!-- linux-live-20261219-g1-held:start -->

Build passed, with exact output and silent stderr for Hello World and three
focused regression fixtures. This **performance candidate was not accepted**.
The matched Map case ran slower in 6/8 pairs despite lower peak RAM; the JSON
roundtrip runtime result was inconclusive. Do not infer rank, universal wins, or
attribution from guards or the unchanged AVL A/A control. No full suite ran.

- Baseline code `71ad6bd029b24f13e5469d3c12121b6ec62144f7`; candidate code
  `2cd324bfaadef3f1891379a4a9681563798ebc5e` (not this docs revision).
- Baseline and candidate compiler SHA-256: `0d65f0625a10a177033ae9e04e8faf047a3ee247b744d2286a898995d3498ad1`,
  `5236dae391d67506a2dd59801ce4398c713ab63f3818fcb12fa7a613a6c818e9`.
- One quiet Linux host, 9 allowed logical CPUs, 08:50:01–08:56:02 UTC. Same boot
  and CPU affinity at both endpoints; global CPU pressure and throttling were
  not visible in the sandbox. Each entry ran in a fresh process and CWD.
- Same explicit Clang 19 Release app compilation/link command after normalizing
  SDK/directory roots, exact output oracle and silent stderr required, one
  warmup and 8 paired alternating repetitions. All 540 row outputs (including
  warmups) passed. Native helper used monotonic wall time and Linux wait4 maximum
  process RSS. Whole-process latency includes startup, not compiler build time.
- C++20 GCC 14 `-O3`; Rust 1.85.1 `-C opt-level=3`; Go 1.24.4 default
  build opt level; Node and Python use their native interpreters; JDK21 normal
  JVM launch. Existing JSON stock peers omit C++ and Rust by design. Goose
  executable was not available on this Linux host. Do not combine these values
  with other-machine or Windows rows.
- Sealed manifest SHA-256 `562aac6cc8bc2a6df345552a4a23637e0882e80b1ec0fa2c73ae0acf868a4385`;
  complete group `47bfc0bcf05909b544df5af796c208052eec2e146fac8a34347eb7f67bac6d53`;
  independent residency observations `7a7e59a08c2d9a5f453d5d6decff35cc322b7467091c095d2fe9289183e765f5`.

```text
dsa-array/rolling-rank-window complete
  cp3-old      11.751 ms 2.035 MiB
  cp3-new      9.731 ms 1.910 MiB
  cpp          5.723 ms 1.500 MiB
  rust         4.593 ms 1.082 MiB
  go           9.528 ms 1.734 MiB
  js           868.163 ms 40.820 MiB
  python       294.489 ms 5.875 MiB
  java         163.560 ms 37.172 MiB
  CP3 Before/after executables byte-identical: False
  wall_ms: 11.751 to 9.731 (-17.19%); paired delta -0.733 (-12.092 to +10.357), lower/tied/higher 5/0/3
  peak_KiB: 2084.000 to 1956.000 (-6.14%); paired delta -128.000 (-156.000 to -112.000), lower/tied/higher 8/0/0
stdlib/json-parse-large complete
  cp3-old      39.879 ms 8.654 MiB
  cp3-new      36.978 ms 7.537 MiB
  go           253.036 ms 7.230 MiB
  js           215.401 ms 53.945 MiB
  python       172.102 ms 11.154 MiB
  java         484.176 ms 116.381 MiB
  CP3 Before/after executables byte-identical: False
  wall_ms: 39.879 to 36.978 (-7.27%); paired delta -5.122 (-27.631 to +25.739), lower/tied/higher 5/0/3
  peak_KiB: 8862.000 to 7718.000 (-12.91%); paired delta -1144.000 (-1280.000 to -1024.000), lower/tied/higher 8/0/0
stdlib/json-roundtrip complete
  cp3-old      99.271 ms 2.234 MiB
  cp3-new      102.020 ms 2.230 MiB
  go           440.277 ms 7.492 MiB
  js           292.110 ms 44.361 MiB
  python       516.653 ms 7.125 MiB
  java         746.031 ms 166.801 MiB
  CP3 Before/after executables byte-identical: False
  wall_ms: 99.271 to 102.020 (+2.77%); paired delta +20.619 (-38.550 to +64.737), lower/tied/higher 3/0/5
  peak_KiB: 2288.000 to 2284.000 (-0.17%); paired delta +28.000 (-128.000 to +120.000), lower/tied/higher 4/0/4
stdlib/state-hibernate-resume complete
  cp3-old      608.847 ms 95.494 MiB
  cp3-new      573.718 ms 95.367 MiB
  cpp          368.212 ms 39.078 MiB
  rust         355.813 ms 36.275 MiB
  go           2428.256 ms 59.623 MiB
  js           1141.558 ms 200.539 MiB
  python       2918.691 ms 68.783 MiB
  java         968.534 ms 153.033 MiB
  CP3 Before/after executables byte-identical: False
  wall_ms: 608.847 to 573.718 (-5.77%); paired delta -14.645 (-718.059 to +329.524), lower/tied/higher 5/0/3
  peak_KiB: 97786.000 to 97656.000 (-0.13%); paired delta -140.000 (-208.000 to +176.000), lower/tied/higher 7/0/1
  Omissions: {'goose': 'real toolchain not confirmed'}
dsa-map/ordered-map-churn complete
  cp3-old      143.703 ms 35.633 MiB
  cp3-new      176.307 ms 34.309 MiB
  cpp          483.420 ms 40.279 MiB
  rust         378.171 ms 28.273 MiB
  go           418.306 ms 51.801 MiB
  js           912.134 ms 101.654 MiB
  python       413.025 ms 33.594 MiB
  java         518.776 ms 119.576 MiB
  CP3 Before/after executables byte-identical: False
  wall_ms: 143.703 to 176.307 (+22.69%); paired delta +53.380 (-61.075 to +387.727), lower/tied/higher 2/0/6
  peak_KiB: 36488.000 to 35132.000 (-3.72%); paired delta -1298.000 (-1396.000 to -1124.000), lower/tied/higher 8/0/0
  Omissions: {'goose': 'real toolchain not confirmed'}
dsa-map/ordered-set-churn complete
  cp3-old      13.475 ms 5.125 MiB
  cp3-new      12.166 ms 5.123 MiB
  cpp          15.348 ms 5.250 MiB
  rust         15.123 ms 2.660 MiB
  go           13.273 ms 5.887 MiB
  js           146.078 ms 46.936 MiB
  python       37.279 ms 7.846 MiB
  java         197.929 ms 51.113 MiB
  CP3 Before/after executables byte-identical: False
  wall_ms: 13.475 to 12.166 (-9.71%); paired delta -0.848 (-6.797 to +4.622), lower/tied/higher 4/0/4
  peak_KiB: 5248.000 to 5246.000 (-0.04%); paired delta +2.000 (-64.000 to +64.000), lower/tied/higher 2/2/4
  Omissions: {'goose': 'real toolchain not confirmed'}
dsa-map/graph-big-traversal complete
  cp3-old      1003.699 ms 58.047 MiB
  cp3-new      820.034 ms 58.045 MiB
  cpp          453.759 ms 24.656 MiB
  rust         428.505 ms 37.326 MiB
  go           686.795 ms 65.480 MiB
  js           1536.078 ms 128.336 MiB
  python       3637.180 ms 85.250 MiB
  java         1609.058 ms 139.922 MiB
  CP3 Before/after executables byte-identical: False
  wall_ms: 1003.699 to 820.034 (-18.30%); paired delta -183.797 (-510.292 to +248.325), lower/tied/higher 5/0/3
  peak_KiB: 59440.000 to 59438.000 (-0.00%); paired delta +0.000 (-128.000 to +128.000), lower/tied/higher 3/3/2
  Omissions: {'goose': 'real toolchain not confirmed'}
dsa-object/avl-tree complete
  cp3-old      249.516 ms 12.535 MiB
  cp3-new      236.534 ms 12.521 MiB
  cpp          59.548 ms 6.125 MiB
  rust         80.702 ms 5.578 MiB
  go           56.193 ms 4.984 MiB
  js           250.181 ms 50.256 MiB
  python       2350.090 ms 18.312 MiB
  java         179.926 ms 43.938 MiB
  CP3 Before/after executables byte-identical: True
  wall_ms: 249.516 to 236.534 (-5.20%); paired delta +7.031 (-183.069 to +213.203), lower/tied/higher 3/0/5
  peak_KiB: 12836.000 to 12822.000 (-0.11%); paired delta -8.000 (-144.000 to +236.000), lower/tied/higher 5/2/1
  Omissions: {'goose': 'real toolchain not confirmed'}
```

### Separate CP3 end-of-main residency (KiB)
Median of 4 probes for each variant, same executable bytes per row with the
same measurement shim, read Linux smaps_rollup after main returned and before
process exit. Not live heap, whole-process peak, elapsed time, or a long-lived
server's steady memory.

| Case | Before total RSS | Before anonymous | After total RSS | After anonymous |
| --- | ---: | ---: | ---: | ---: |
| dsa-array/rolling-rank-window | 2200 | 528 | 2044 | 372 |
| stdlib/json-parse-large | 9066 | 7130 | 7862 | 5950 |
| stdlib/json-roundtrip | 2352 | 460 | 2350 | 464 |
| stdlib/state-hibernate-resume | 97870 | 95794 | 97796 | 95696 |
| dsa-map/ordered-map-churn | 36570 | 34584 | 35356 | 33406 |
| dsa-map/ordered-set-churn | 5446 | 3436 | 5416 | 3428 |
| dsa-map/graph-big-traversal | 59572 | 57876 | 59568 | 57876 |
| dsa-object/avl-tree | 12954 | 11278 | 12952 | 11276 |

The two industry targets were **functional-only controls**. Benchmarks Game,
Binary Trees official depth 10: CP3, C++, Go, JavaScript and Python passed both
profiles' exact prerecorded oracle. Kostya typed streaming JSON smoke: CP3,
Go, JavaScript and Python passed both; candidate-window C++ peer compilation
timed out within preparation, not a CP3 failure. The smoke data were not part of
the quiet matrix and do not constitute industry timings or upstream ranks.
The existing custom Buffer slice program's stale `std/data` import could
not resolve on the baseline; the executable AVL control replaced that slot.

<!-- linux-live-20261219-g1-held:end -->

<!-- live-g1-secondary-diagnostic:start -->

### G1 controlled ablation: not a replacement performance acceptance

The original quiet primary G1 report and HOLD remain immutable (full table
`bc2ae8d031455bf07b46f65cc879c3f6ec88c3d7d3f5131159594526b4585e8b`; separate docs-only
primary receipt). The later secondary
diagnostic presealed three cases, 16 counterordered blocks per case, 128 checked
outputs, hard 600s per case and 1800s combined, no peers, native application-only
builds. Shared exact compile+link recipes after SDK/project normalization,
matching ELF interpreter/dependency SHA sets and unchanged workload oracles.
Stock reference is context only. Each isolated treatment vs ablated pair used
the same grouped `5236dae391d67506a2dd59801ce4398c713ab63f3818fcb12fa7a613a6c818e9`
cp3c compiler and only the named production SDK toggle.

- Map no-Map `6af7162f` → full `2cd324bf`: wall 211.059→171.001 ms,
  median paired difference −37.408 ms, 12/16 lower, range −340.339 to +160.208 ms.
  Peak 36,400→35,200 KiB, 16/16 lower, median paired change −1,270 KiB.
  Separate stock context 188.218 ms, 36,462 KiB. This does not replicate the
  primary Map slowdown, but does not erase the observed primary slowdown or
  establish a broad wall-time win.
- JSON Array-only `a2330571` → no-Map `6af7162f`: wall 94.319→96.195 ms,
  median paired difference +6.376 ms, 11/16 higher, range −42.414 to +82.285 ms.
  Peak 2,288→2,284 KiB with median paired difference 0, 7 lower/2 ties/7 higher.
  Stock context 94.371 ms, 2,288 KiB. No validated Roundtrip timing win.
- Exact AVL ELF SHA prefix `48e79a2e8853`: A/A old→candidate median wall
  234.860→273.539ms, yet median paired change −11.194ms, 10/16 lower.
  The range −1083.458 to +180.077 ms demonstrates substantial host variance.
  Identical ELF and dependency bytes make this explicitly a noise control.

Verdict: no finished performance approval for the combined snapshot. Map peak
reduction reproduces, but its primary vs diagnostic timing directions conflict.
Roundtrip shows an adverse timing tendency in both windows without isolation
of host noise sufficient for causal certainty; do not label it resolved.
Do not combine paired or group statistics across windows. No public ranking.

Manifest e59a98673b55294e71466863b940aac2f0f316f98f6cc572f52815736fbb2cad.
Group f93e46e1865b1b9e0c0154b50f6eadb3ec745aca87e8e2b4b03fcebf810ce11a.

<!-- live-g1-secondary-diagnostic:end -->
