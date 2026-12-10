

## Latest results by test

<!-- latest-by-test:start -->
<!-- test:health-server:start -->
### health-server
_Updated 2026-12-09T17:09:34 by `python benchmarks/runner/run_benchmark.py --only compute-single,hello-world,string-churn,dev-reload,array-parallel-sort,health-server,json-post-route --reps 1 --hello-reps 2 --seconds 2 --latency 20 --warmup 10`._

```text
  * health-server  median boot/req/s; pooled latency p50/p95; CV = run-to-run variation %
  lang        ok/run  boot ms  p50 ms  p95 ms   req/s  RPS CV%  errors        vs cp3  RSS MiB  bin KiB
  ----------------------------------------------------------------------------------------------------
  dotnet         1/1    552.3    0.28    0.44   8,756        -       0  1.17x faster     89.6        8
  cpp            1/1    169.8    0.13    0.15   8,360        -       0  1.12x faster      6.3       60
  cp3            1/1   1341.2    0.24    0.40   7,454        -       0      baseline     18.1     7608
  java           1/1   4265.6    1.37    1.83   6,668        -       0  1.12x slower    231.0    19584
  js             1/1    285.9    0.53    0.71   6,096        -       0  1.22x slower     58.2        -
  go             1/1    272.2    0.38    0.43   5,880        -       0  1.27x slower     68.3    15630
  python         1/1    486.3    0.55    0.63   5,720        -       0  1.30x slower     25.9        -
  rust           0/0        -       -       -  no run        -       0             -        -        -
  js-fastify     0/0        -       -       -  no run        -       0             -        -        -
    x rust  build failed: error: linker `link.exe` not found

gate: WARN health-server: cp3 7454 req/s is 1.12x slower than cpp (8360 req/s), watch 1.05x
gate: BIG WARN (fix this): health-server: cp3 7454 req/s is 1.17x slower than dotnet (8756 req/s), tripwire 1.00x
```
<!-- test:health-server:end -->

<!-- test:health-server-multi:start -->
### health-server-multi
_Updated 2026-12-03T23:20:26 by `python benchmarks/runner/run_benchmark.py --reps 10 --seconds 10`._

```text
  ◆ health-server-multi  median boot/req/s; pooled latency p50/p95; CV = run-to-run variation %
  lang        ok/run  boot ms  p50 ms  p95 ms   req/s  RPS CV%  errors        vs cp3  RSS MiB  bin KiB
  ────────────────────────────────────────────────────────────────────────────────────────────────────
  cp3            1/1    520.6    0.16    0.32  69,962        -       0      baseline     30.7     7612
  cpp            1/1    520.1    0.13    0.15  69,646        -      12  1.00x slower      6.0       66
  rust           1/1    508.5    0.14    0.19  59,953        -       0  1.17x slower     10.0     2154
  go             1/1    514.2    0.14    0.19  53,039        -       0  1.32x slower     72.0    15630
  python         1/1    510.9    0.20    0.30  39,846        -       0  1.76x slower     22.4        -
  js-fastify     1/1   1552.9    0.32    0.40  37,153        -       0  1.88x slower     54.5        -
  dotnet         1/1    544.4    0.23    0.32  34,020        -       0  2.06x slower    363.5        9
  js             1/1   1545.9    0.31    0.41  30,963        -       0  2.26x slower     50.9        -
  java           1/1   2171.8    0.56    0.87  28,846        -       0  2.43x slower    381.6    19584
```
<!-- test:health-server-multi:end -->

<!-- test:http-client-concurrent:start -->
### http-client-concurrent
_Updated 2026-12-10T10:12:10 by `python benchmarks/runner/run_benchmark.py --only http-client-concurrent --reps 1`._

```text
  * http-client-concurrent  expected = 2500
fold=96853750 | outbound concurrent HTTP client: 2500 GET /item requests in waves o..
  lang    median ms  best ms  p95 ms  CV%        vs cp3  RSS MiB  bin KiB
  -----------------------------------------------------------------------
  js         1071.0   1071.0  1071.0    -  2.98x faster    115.6        -
  go         1148.2   1148.2  1148.2    -  2.78x faster     56.3     6290
  cpp        2156.9   2156.9  2156.9    -  1.48x faster      6.7       57
  java       2338.5   2338.5  2338.5    -  1.37x faster    199.4        5
  python     2755.2   2755.2  2755.2    -  1.16x faster     24.4        -
  cp3        3195.1   3195.1  3195.1    -      baseline     20.9     8109
  rust       4267.3   4267.3  4267.3    -  1.34x slower      6.3      858
    +  output verified: 7/7 match oracle '2500\nfold=96853750'

gate: BIG WARN (fix this): http-client-concurrent: cp3 3195 ms is 1.48x cpp (2157 ms), tripwire 1.20x
gate: BIG WARN (fix this): http-client-concurrent: cp3 3195 ms is 2.78x go (1148 ms), tripwire 1.00x
gate: BIG WARN (fix this): http-client-concurrent: cp3 3195 ms is 2.98x js (1071 ms), tripwire 1.00x
gate: BIG WARN (fix this): http-client-concurrent: cp3 3195 ms is 1.16x python (2755 ms), tripwire 1.00x
gate: BIG WARN (fix this): http-client-concurrent: cp3 3195 ms is 1.37x java (2339 ms), tripwire 1.00x
```
<!-- test:http-client-concurrent:end -->

<!-- test:json-post-route:start -->
### json-post-route
_Updated 2026-12-09T17:10:59 by `python benchmarks/runner/run_benchmark.py --only compute-single,hello-world,string-churn,dev-reload,array-parallel-sort,health-server,json-post-route --reps 1 --hello-reps 2 --seconds 2 --latency 20 --warmup 10`._

```text
  * json-post-route  median boot/req/s; pooled latency p50/p95; CV = run-to-run variation %
  lang    ok/run  boot ms  p50 ms  p95 ms   req/s  RPS CV%  errors  vs cp3  RSS MiB  bin KiB
  ------------------------------------------------------------------------------------------
  rust       1/1    252.4    0.38    0.54   6,967        -       0       -      7.2      859
  cpp        1/1    171.6    0.30    0.36   6,906        -       0       -      6.4       74
  js         1/1    248.6    0.62    0.71   6,318        -       0       -     59.6        -
  java       1/1    507.4    1.25    1.82   5,460        -       0       -    351.9        6
  go         1/1   1103.4    0.45    0.50   5,197        -       0       -     56.7     6212
  python     1/1    443.8    0.62    0.66   3,911        -       0       -     24.5        -
  cp3        0/0        -       -       -  no run        -       0       -        -        -
  goose      0/0        -       -       -  no run        -       0       -        -        -
    ! cp3  not runnable yet: C:/Users/Krishnesh/dev/cp3\src/std/data/include\cp3/std/data.hpp:1299:21: error: functions that
           differ only in their return type cannot be overloaded
    x goose  build failed: C:\Users\Krishnesh\dev\cp3\benchmarks\runner\.cache\20261209T170117-08bd68\cases\network\json-post-rout
             e\goose\main.goose:23: error: cannot find the module net, looked for
```
<!-- test:json-post-route:end -->

<!-- test:keepalive-connections:start -->
### keepalive-connections
_Updated 2026-12-09T15:55:06 by `python benchmarks/runner/run_benchmark.py --only json-post-route,keepalive-connections,large-response,static-files,websocket-echo,latency-rss --reps 3`._

```text
  * keepalive-connections  median boot/req/s; pooled latency p50/p95; CV = run-to-run variation %
  lang    ok/run  boot ms  p50 ms  p95 ms   req/s  RPS CV%  errors  vs cp3  RSS MiB  bin KiB
  ------------------------------------------------------------------------------------------
  go         1/1   1106.7    0.24    0.31     155        -       0       -    259.1     6161
  js         1/1    118.5    0.17    0.36     150        -       0       -    178.1        -
  cpp        1/1    118.4    0.22    0.32     141        -       0       -    221.5       67
  rust       1/1    300.5    0.27    0.34     128        -       0       -    208.2      861
  python     1/1    199.7    0.43    0.88       0        -   10054       -     21.8        -
  java       1/1    125.1    0.27    0.80       0        -   10002       -     45.4        6
  cp3        0/0        -       -       -  no run        -       0       -        -        -
  goose      0/0        -       -       -  no run        -       0       -        -        -
    ! cp3  not runnable yet: ld.lld: error: undefined symbol:
           cp3::runtime::network::tcp::detail::tcpClientStart(std::shared_ptr<cp3::runtime::network::tcp::detail::TcpSocketImpl>
           const&, std::__cxx11::basic_string<char, std::char_traits<char>, std::allocator<char>> const&, int, double)
    x goose  build failed: C:\Users\Krishnesh\dev\cp3\benchmarks\cases\network\keepalive-connections\goose\main.goose:27: error:
             cannot find the module net, looked for
```
<!-- test:keepalive-connections:end -->

<!-- test:large-response:start -->
### large-response
_Updated 2026-12-09T15:59:46 by `python benchmarks/runner/run_benchmark.py --only json-post-route,keepalive-connections,large-response,static-files,websocket-echo,latency-rss --reps 3`._

```text
  * large-response  median boot/req/s; pooled latency p50/p95; CV = run-to-run variation %
  lang    ok/run  boot ms  p50 ms  p95 ms   req/s  RPS CV%  errors        vs cp3  RSS MiB  bin KiB
  ------------------------------------------------------------------------------------------------
  rust       3/3     73.8    0.65    0.88   5,008      2.6       0  2.35x faster      6.1      854
  cpp        3/3    219.3    0.82    1.20   4,649     34.1    8994  2.18x faster      6.7       55
  go         3/3     48.2    1.18   21.66   4,598      6.6       0  2.16x faster     20.7     6162
  java       3/3    244.0    0.93    6.81   3,446      8.9       0  1.62x faster    353.5        4
  python     3/3    254.6    1.00    1.94   3,353     29.8       0  1.57x faster     25.1        -
  cp3        3/3     67.6    1.05   15.48   2,132     39.7       0      baseline     13.4     7610
  js         3/3    151.4    1.54   15.31   1,901     58.4       0  1.12x slower     59.3        -
  goose      0/0        -       -       -  no run        -       0             -        -        -
    x goose  build failed: collect2.exe: error: ld returned 1 exit status

gate: BIG WARN (fix this): large-response: cp3 2132 req/s is 2.18x slower than cpp (4649 req/s), tripwire 1.20x
gate: BIG WARN (fix this): large-response: cp3 2132 req/s is 2.35x slower than rust (5008 req/s), tripwire 1.20x
gate: BIG WARN (fix this): large-response: cp3 2132 req/s is 2.16x slower than go (4598 req/s), tripwire 1.00x
gate: BIG WARN (fix this): large-response: cp3 2132 req/s is 1.57x slower than python (3353 req/s), tripwire 1.00x
gate: BIG WARN (fix this): large-response: cp3 2132 req/s is 1.62x slower than java (3446 req/s), tripwire 1.00x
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
_Updated 2026-12-10T09:33:31 by `python benchmarks/runner/run_benchmark.py --only sse-stream-parser,json-stream-incremental,http-client-concurrent,prompt-context-builder,tokenizer-bpe,json-schema-validation,tool-dispatch,context-deduplication,embedding-cosine-search,binary-serialization,async-task-density,async-task-churn,state-hibernate-resume,actor-mailbox,actor-ping-pong,actor-broadcast,recursive-task-spawn,dag-scheduler,worker-transfer,durable-checkpoint,subprocess-streaming,runtime-soak,promise-chain,async-frame-capture,refcount-churn,cyclic-object-graph,zero-copy-buffer-slice,bounded-async-queue,async-cancellation,timer-density --reps 1`._

```text
  * actor-broadcast  expected = 30000
540893951 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms  CV%        vs cp3  RSS MiB  bin KiB
  -----------------------------------------------------------------------
  go          407.1    407.1   407.1    -  1.06x faster      7.5     1754
  cp3         431.3    431.3   431.3    -      baseline     10.9      580
  js          557.9    557.9   557.9    -  1.29x slower     43.7        -
  goose       558.4    558.4   558.4    -  1.29x slower      4.4       58
  java        575.7    575.7   575.7    -  1.33x slower     63.3        3
  python     3124.0   3124.0  3124.0    -  7.24x slower     23.1        -
    +  output verified: 6/6 match oracle '30000\n540893951'

gate: BIG WARN (fix this): actor-broadcast: cp3 431 ms is 1.06x go (407 ms), tripwire 1.00x
```
<!-- test:actor-broadcast:end -->

<!-- test:actor-mailbox:start -->
### actor-mailbox
_Updated 2026-12-10T09:32:37 by `python benchmarks/runner/run_benchmark.py --only sse-stream-parser,json-stream-incremental,http-client-concurrent,prompt-context-builder,tokenizer-bpe,json-schema-validation,tool-dispatch,context-deduplication,embedding-cosine-search,binary-serialization,async-task-density,async-task-churn,state-hibernate-resume,actor-mailbox,actor-ping-pong,actor-broadcast,recursive-task-spawn,dag-scheduler,worker-transfer,durable-checkpoint,subprocess-streaming,runtime-soak,promise-chain,async-frame-capture,refcount-churn,cyclic-object-graph,zero-copy-buffer-slice,bounded-async-queue,async-cancellation,timer-density --reps 1`._

```text
  * actor-mailbox  expected = 256000
1280214994
2744000 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms  CV%        vs cp3  RSS MiB  bin KiB
  -----------------------------------------------------------------------
  cpp         64.67    64.67   64.67    -  5.63x faster      7.8       21
  goose       86.16    86.16   86.16    -  4.23x faster      6.3       57
  rust        116.7    116.7   116.7    -  3.12x faster      3.6      840
  java        149.9    149.9   149.9    -  2.43x faster     48.8        1
  js          180.3    180.3   180.3    -  2.02x faster     60.7        -
  go          210.1    210.1   210.1    -  1.73x faster      8.1     1755
  cp3         364.0    364.0   364.0    -      baseline      9.9      563
  python     1978.8   1978.8  1978.8    -  5.44x slower     33.5        -
    +  output verified: 8/8 match oracle '256000\n1280214994\n2744000'

gate: BIG WARN (fix this): actor-mailbox: cp3 364 ms is 5.63x cpp (65 ms), tripwire 1.20x
gate: BIG WARN (fix this): actor-mailbox: cp3 364 ms is 3.12x rust (117 ms), tripwire 1.20x
gate: BIG WARN (fix this): actor-mailbox: cp3 364 ms is 1.73x go (210 ms), tripwire 1.00x
gate: BIG WARN (fix this): actor-mailbox: cp3 364 ms is 2.02x js (180 ms), tripwire 1.00x
gate: BIG WARN (fix this): actor-mailbox: cp3 364 ms is 2.43x java (150 ms), tripwire 1.00x
```
<!-- test:actor-mailbox:end -->

<!-- test:actor-ping-pong:start -->
### actor-ping-pong
_Updated 2026-12-10T09:33:12 by `python benchmarks/runner/run_benchmark.py --only sse-stream-parser,json-stream-incremental,http-client-concurrent,prompt-context-builder,tokenizer-bpe,json-schema-validation,tool-dispatch,context-deduplication,embedding-cosine-search,binary-serialization,async-task-density,async-task-churn,state-hibernate-resume,actor-mailbox,actor-ping-pong,actor-broadcast,recursive-task-spawn,dag-scheduler,worker-transfer,durable-checkpoint,subprocess-streaming,runtime-soak,promise-chain,async-frame-capture,refcount-churn,cyclic-object-graph,zero-copy-buffer-slice,bounded-async-queue,async-cancellation,timer-density --reps 1`._

```text
  * actor-ping-pong  expected = 250373033
750000 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms  CV%         vs cp3  RSS MiB  bin KiB
  ------------------------------------------------------------------------
  js          260.7    260.7   260.7    -   3.31x faster     43.3        -
  rust        667.3    667.3   667.3    -   1.29x faster      4.7      849
  go          674.2    674.2   674.2    -   1.28x faster      5.9     1751
  goose       696.1    696.1   696.1    -   1.24x faster      4.3       57
  java        740.4    740.4   740.4    -   1.17x faster    104.3        2
  cp3         863.5    863.5   863.5    -       baseline    103.2      566
  cpp        8169.6   8169.6  8169.6    -   9.46x slower      5.1       22
  python     9343.6   9343.6  9343.6    -  10.82x slower     22.5        -
    +  output verified: 8/8 match oracle '250373033\n750000'

gate: BIG WARN (fix this): actor-ping-pong: cp3 863 ms is 1.29x rust (667 ms), tripwire 1.20x
gate: BIG WARN (fix this): actor-ping-pong: cp3 863 ms is 1.28x go (674 ms), tripwire 1.00x
gate: BIG WARN (fix this): actor-ping-pong: cp3 863 ms is 3.31x js (261 ms), tripwire 1.00x
gate: BIG WARN (fix this): actor-ping-pong: cp3 863 ms is 1.17x java (740 ms), tripwire 1.00x
```
<!-- test:actor-ping-pong:end -->

<!-- test:async-cancellation:start -->
### async-cancellation
_Updated 2026-12-10T09:45:31 by `python benchmarks/runner/run_benchmark.py --only sse-stream-parser,json-stream-incremental,http-client-concurrent,prompt-context-builder,tokenizer-bpe,json-schema-validation,tool-dispatch,context-deduplication,embedding-cosine-search,binary-serialization,async-task-density,async-task-churn,state-hibernate-resume,actor-mailbox,actor-ping-pong,actor-broadcast,recursive-task-spawn,dag-scheduler,worker-transfer,durable-checkpoint,subprocess-streaming,runtime-soak,promise-chain,async-frame-capture,refcount-churn,cyclic-object-graph,zero-copy-buffer-slice,bounded-async-queue,async-cancellation,timer-density --reps 1`._

```text
  * async-cancellation  expected = fired_sum=625000000
cancelled=25000
finally=50000 | cross-language checksum | median/best/p9..
  lang    median ms  best ms  p95 ms  CV%  vs cp3  RSS MiB  bin KiB
  -----------------------------------------------------------------
  js         1157.4   1157.4  1157.4    -       -    288.7        -
  go         1222.8   1222.8  1222.8    -       -    464.8     1900
  python     1298.0   1298.0  1298.0    -       -    112.5        -
  java       1450.3   1450.3  1450.3    -       -    137.2        3
  cp3             -        -       -    -       -        -        -
    ! cp3  not runnable yet: src/index.cp3:55:1: error: CP3301: cannot find name 'AbortController'; did you mean 'controller'?
    +  output verified: 4/4 match oracle 'fired_sum=625000000\ncancelled=25000\nfinally=50000'
```
<!-- test:async-cancellation:end -->

<!-- test:async-fanout:start -->
### async-fanout
_Updated 2026-12-03T23:44:15 by `python benchmarks/runner/run_benchmark.py --reps 10 --seconds 10`._

```text
  ◆ async-fanout  expected = 99898 | 10,000-timer fan-out joined at once, then 10,000 chained awaits | median/best/p95 ms; CV = …
  lang    median ms  best ms  p95 ms    CV%         vs cp3  RSS MiB  bin KiB
  ──────────────────────────────────────────────────────────────────────────
  go          14.98    14.33   330.4  211.1   1.04x faster     12.0     1760
  cp3         15.54    15.11   240.4  152.6       baseline     10.2      913
  js          80.22    72.01   120.8   17.1   5.16x slower     51.2        -
  java        197.4    174.8   219.2    6.8  12.70x slower     96.8        3
  python      258.8    241.3   411.9   18.5  16.65x slower     35.2        -
    ✓  output verified: 5/5 match oracle '99898'

gate: BIG WARN (fix this): async-fanout: cp3 16 ms is 1.04x go (15 ms), tripwire 1.00x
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
_Updated 2026-12-09T15:13:16 by `python benchmarks/runner/run_benchmark.py --only backtracking --reps 3`._

```text
  * backtracking  expected = 14200
27860 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%        vs cp3  RSS MiB  bin KiB
  -------------------------------------------------------------------------
  cpp         67.99    66.29   222.8   75.5  3.46x faster      4.7       21
  rust        70.86    64.93   407.2  108.2  3.32x faster      4.7      841
  go          71.07    67.14   697.1  130.2  3.31x faster      6.0     1754
  goose       74.38    70.35   244.0   76.5  3.17x faster      4.4       59
  java        132.1    125.4   137.9    4.8  1.78x faster     39.2        2
  js          156.5    142.4   169.5    8.7  1.50x faster     37.6        -
  cp3         235.5    80.50   274.0   52.1      baseline      6.1      532
  python      649.6    648.9   667.5    1.6  2.76x slower     11.3        -
    +  output verified: 8/8 match oracle '14200\n27860'

gate: BIG WARN (fix this): backtracking: cp3 235 ms is 3.46x cpp (68 ms), tripwire 1.20x
gate: BIG WARN (fix this): backtracking: cp3 235 ms is 3.32x rust (71 ms), tripwire 1.20x
gate: BIG WARN (fix this): backtracking: cp3 235 ms is 3.31x go (71 ms), tripwire 1.00x
gate: BIG WARN (fix this): backtracking: cp3 235 ms is 1.50x js (157 ms), tripwire 1.00x
gate: BIG WARN (fix this): backtracking: cp3 235 ms is 1.78x java (132 ms), tripwire 1.00x
```
<!-- test:backtracking:end -->

<!-- test:binary-search-heap:start -->
### binary-search-heap
_Updated 2026-12-09T14:39:10 by `python benchmarks/runner/run_benchmark.py --only binary-search-heap --reps 3`._

```text
  * binary-search-heap  expected = 20000
28904 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%        vs cp3  RSS MiB  bin KiB
  -------------------------------------------------------------------------
  goose       67.19    66.82   249.3   82.4  4.91x faster      9.8       61
  rust        77.14    72.73   348.6   95.1  4.28x faster     12.9      845
  go          84.00    80.24   625.1  119.1  3.93x faster     16.2     1756
  cpp         91.26    69.92   189.6   54.6  3.62x faster     13.4       25
  js          229.6    229.1   238.6    2.3  1.44x faster     65.2        -
  java        300.1    298.0   307.4    1.6  1.10x faster    118.5        5
  cp3         330.1    164.3   331.7   34.9      baseline     17.3      545
  python     1692.8   1691.9  1721.0    1.0  5.13x slower     39.1        -
    +  output verified: 8/8 match oracle '20000\n28904'

gate: BIG WARN (fix this): binary-search-heap: cp3 330 ms is 3.62x cpp (91 ms), tripwire 1.20x
gate: BIG WARN (fix this): binary-search-heap: cp3 330 ms is 4.28x rust (77 ms), tripwire 1.20x
gate: BIG WARN (fix this): binary-search-heap: cp3 330 ms is 3.93x go (84 ms), tripwire 1.00x
gate: BIG WARN (fix this): binary-search-heap: cp3 330 ms is 1.44x js (230 ms), tripwire 1.00x
gate: BIG WARN (fix this): binary-search-heap: cp3 330 ms is 1.10x java (300 ms), tripwire 1.00x
```
<!-- test:binary-search-heap:end -->

<!-- test:bounded-async-queue:start -->
### bounded-async-queue
_Updated 2026-12-10T09:45:19 by `python benchmarks/runner/run_benchmark.py --only sse-stream-parser,json-stream-incremental,http-client-concurrent,prompt-context-builder,tokenizer-bpe,json-schema-validation,tool-dispatch,context-deduplication,embedding-cosine-search,binary-serialization,async-task-density,async-task-churn,state-hibernate-resume,actor-mailbox,actor-ping-pong,actor-broadcast,recursive-task-spawn,dag-scheduler,worker-transfer,durable-checkpoint,subprocess-streaming,runtime-soak,promise-chain,async-frame-capture,refcount-churn,cyclic-object-graph,zero-copy-buffer-slice,bounded-async-queue,async-cancellation,timer-density --reps 1`._

```text
  * bounded-async-queue  expected = 1000000
499999500000 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms  CV%        vs cp3  RSS MiB  bin KiB
  -----------------------------------------------------------------------
  js          501.4    501.4   501.4    -  1.92x faster     45.0        -
  java        694.8    694.8   694.8    -  1.39x faster     38.3        3
  cpp         876.8    876.8   876.8    -  1.10x faster      5.2       25
  cp3         962.7    962.7   962.7    -      baseline    167.4      588
  rust       1021.6   1021.6  1021.6    -  1.06x slower      4.9      860
  python     1041.6   1041.6  1041.6    -  1.08x slower     22.4        -
  go         1051.0   1051.0  1051.0    -  1.09x slower      6.3     1774
  goose      1548.5   1548.5  1548.5    -  1.61x slower      4.5       58
    +  output verified: 8/8 match oracle '1000000\n499999500000'

gate: WARN bounded-async-queue: cp3 963 ms is 1.10x cpp (877 ms), watch 1.05x
gate: BIG WARN (fix this): bounded-async-queue: cp3 963 ms is 1.92x js (501 ms), tripwire 1.00x
gate: BIG WARN (fix this): bounded-async-queue: cp3 963 ms is 1.39x java (695 ms), tripwire 1.00x
```
<!-- test:bounded-async-queue:end -->

<!-- test:callback-emitter:start -->
### callback-emitter
_Updated 2026-12-09T15:11:19 by `python benchmarks/runner/run_benchmark.py --only callback-emitter --reps 3`._

```text
  * callback-emitter  expected = 20000
30895 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%        vs cp3  RSS MiB  bin KiB
  -------------------------------------------------------------------------
  go          106.8    105.6   792.3  118.3  4.44x faster      7.2     1752
  cpp         114.7    100.5   255.3   54.6  4.13x faster      5.7       21
  rust        115.5    113.6   491.9   90.7  4.10x faster      5.9      841
  goose       118.1    117.1   311.4   61.4  4.01x faster      4.9       57
  java        215.1    209.1   240.8    7.6  2.20x faster     40.3        2
  js          225.2    223.3   230.2    1.6  2.10x faster     45.8        -
  cp3         474.1    316.1   474.7   21.7      baseline      8.0      530
  python     2091.0   2085.0  2157.6    1.9  4.41x slower     17.5        -
    +  output verified: 8/8 match oracle '20000\n30895'

gate: BIG WARN (fix this): callback-emitter: cp3 474 ms is 4.13x cpp (115 ms), tripwire 1.20x
gate: BIG WARN (fix this): callback-emitter: cp3 474 ms is 4.10x rust (116 ms), tripwire 1.20x
gate: BIG WARN (fix this): callback-emitter: cp3 474 ms is 4.44x go (107 ms), tripwire 1.00x
gate: BIG WARN (fix this): callback-emitter: cp3 474 ms is 2.10x js (225 ms), tripwire 1.00x
gate: BIG WARN (fix this): callback-emitter: cp3 474 ms is 2.20x java (215 ms), tripwire 1.00x
```
<!-- test:callback-emitter:end -->

<!-- test:closure-capture:start -->
### closure-capture
_Updated 2026-12-03T23:42:30 by `python benchmarks/runner/run_benchmark.py --reps 10 --seconds 10`._

```text
  ◆ closure-capture  expected = 16666688333331 998521500000 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%         vs cp3  RSS MiB  bin KiB
  ──────────────────────────────────────────────────────────────────────────
  go          19.74    18.43   394.3  197.9   2.27x faster      5.8     1752
  rust        20.21    18.34   188.5  142.5   2.22x faster      4.5      840
  cp3         44.77    39.76   110.8   48.9       baseline     82.6      526
  cpp         86.97    83.71   165.8   26.4   1.94x slower    182.4       24
  java        143.7    132.4   162.2    6.7   3.21x slower     78.7        2
  js          779.7    767.4   794.6    1.0  17.41x slower    293.3        -
  python     1481.1   1454.7  1843.5    7.7  33.08x slower     11.5        -
    ✓  output verified: 7/7 match oracle '16666688333331 998521500000'

gate: BIG WARN (fix this): closure-capture: cp3 45 ms is 2.22x rust (20 ms), tripwire 1.20x
gate: BIG WARN (fix this): closure-capture: cp3 45 ms is 2.27x go (20 ms), tripwire 1.00x
```
<!-- test:closure-capture:end -->

<!-- test:compute-multi:start -->
### compute-multi
_Updated 2026-12-06T08:43:28 by `python benchmarks/runner/run_benchmark.py --reps 7 --seconds 10 --only compute-multi`._

```text
  ◆ compute-multi  expected = 131434424 (same total split across all cores) | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%         vs cp3  RSS MiB  bin KiB
  ──────────────────────────────────────────────────────────────────────────
  rust        29.39    27.16   50.47   25.7   1.36x faster      4.9      849
  cp3         39.99    39.02   248.1  100.8       baseline      7.8      817
  cpp         42.22    37.00   64.31   20.7   1.06x slower      5.0       24
  go          43.98    41.85   87.26   32.4   1.10x slower      6.8     1759
  java        130.2    118.6   158.4   11.7   3.26x slower     40.6        1
  js          306.6    296.3   345.4    5.6   7.67x slower    284.3        -
  python     1513.0   1426.9  1581.5    4.2  37.84x slower     19.8        -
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
_Updated 2026-12-03T23:27:55 by `python benchmarks/runner/run_benchmark.py --reps 10 --seconds 10`._

```text
  ◆ compute-single-int  expected = 131434424 (total Collatz steps for 1..1,000,000) | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms   CV%         vs cp3  RSS MiB  bin KiB
  ─────────────────────────────────────────────────────────────────────────
  rust        132.3    125.4   197.4  15.4   2.57x faster      4.6      839
  cpp         184.2    176.2   212.1   6.2   1.84x faster      4.2       22
  go          188.1    186.5   306.5  18.5   1.81x faster      5.7     1750
  java        255.5    250.6   287.9   4.5   1.33x faster     39.0        1
  cp3         339.7    321.7   404.6   7.0       baseline      6.0      512
  js         1061.0   1043.7  1140.6   3.5   3.12x slower     38.6        -
  python     6283.6   6242.5  6366.7   0.6  18.50x slower     11.0        -
    ✓  output verified: 7/7 match oracle '131434424'

gate: BIG WARN (fix this): compute-single-int: cp3 340 ms is 1.84x cpp (184 ms), tripwire 1.20x
gate: BIG WARN (fix this): compute-single-int: cp3 340 ms is 2.57x rust (132 ms), tripwire 1.20x
gate: BIG WARN (fix this): compute-single-int: cp3 340 ms is 1.81x go (188 ms), tripwire 1.00x
gate: BIG WARN (fix this): compute-single-int: cp3 340 ms is 1.33x java (256 ms), tripwire 1.00x
```
<!-- test:compute-single-int:end -->

<!-- test:dag-scheduler:start -->
### dag-scheduler
_Updated 2026-12-10T09:34:25 by `python benchmarks/runner/run_benchmark.py --only sse-stream-parser,json-stream-incremental,http-client-concurrent,prompt-context-builder,tokenizer-bpe,json-schema-validation,tool-dispatch,context-deduplication,embedding-cosine-search,binary-serialization,async-task-density,async-task-churn,state-hibernate-resume,actor-mailbox,actor-ping-pong,actor-broadcast,recursive-task-spawn,dag-scheduler,worker-transfer,durable-checkpoint,subprocess-streaming,runtime-soak,promise-chain,async-frame-capture,refcount-churn,cyclic-object-graph,zero-copy-buffer-slice,bounded-async-queue,async-cancellation,timer-density --reps 1`._

```text
  * dag-scheduler  expected = 884640088
276470458 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms  CV%         vs cp3  RSS MiB  bin KiB
  ------------------------------------------------------------------------
  js          377.9    377.9   377.9    -   1.44x faster    278.0        -
  go          517.0    517.0   517.0    -   1.06x faster     55.7     1761
  cp3         545.5    545.5   545.5    -       baseline    123.6      592
  java       1377.7   1377.7  1377.7    -   2.53x slower    245.0        3
  python     7214.0   7214.0  7214.0    -  13.22x slower    110.1        -
    +  output verified: 5/5 match oracle '884640088\n276470458'

gate: BIG WARN (fix this): dag-scheduler: cp3 545 ms is 1.06x go (517 ms), tripwire 1.00x
gate: BIG WARN (fix this): dag-scheduler: cp3 545 ms is 1.44x js (378 ms), tripwire 1.00x
```
<!-- test:dag-scheduler:end -->

<!-- test:deep-recursion:start -->
### deep-recursion
_Updated 2026-12-03T23:48:18 by `python benchmarks/runner/run_benchmark.py --reps 10 --seconds 10`._

```text
  ◆ deep-recursion  expected = 292249866 | 5,000-deep recursion, 200 rounds | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%         vs cp3  RSS MiB  bin KiB
  ──────────────────────────────────────────────────────────────────────────
  rust         8.88     8.19   182.6  201.5   1.69x faster      4.7      839
  go           9.86     9.39   359.7  241.4   1.52x faster      5.5     1750
  cpp         14.34    13.10   58.10   72.9   1.05x faster      2.3       22
  cp3         14.99    12.67   236.7  155.6       baseline      6.2      512
  js          64.65    60.04   91.36   14.5   4.31x slower     38.4        -
  java        65.26    63.10   115.4   22.6   4.35x slower     39.1        1
  python      156.6    145.3   178.3    8.0  10.45x slower     11.8        -
    ✓  output verified: 7/7 match oracle '292249866'

gate: note: deep-recursion: cp3 15.0 ms vs rust 8.9 ms is noise-scale, ratio not gated
gate: note: deep-recursion: cp3 15.0 ms vs go 9.9 ms is noise-scale, ratio not gated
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
_Updated 2026-12-09T14:38:25 by `python benchmarks/runner/run_benchmark.py --only dp-algorithms --reps 3`._

```text
  * dp-algorithms  expected = 4
22759 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%        vs cp3  RSS MiB  bin KiB
  -------------------------------------------------------------------------
  rust        17.02    16.56   307.2  147.6  8.32x faster      7.2      843
  cpp         18.04    17.94   89.62   98.8  7.85x faster      8.4       22
  go          22.47    22.14   629.6  156.0  6.30x faster     17.2     1752
  goose       28.89    23.08   170.1  112.5  4.90x faster     11.2       59
  js          86.94    85.67   89.36    2.2  1.63x faster     51.8        -
  java        110.2    103.9   125.2    9.7  1.29x faster     51.9        3
  cp3         141.7    26.27   144.6   64.8      baseline     21.5      540
  python      517.9    499.8   525.6    2.6  3.66x slower     41.3        -
    +  output verified: 8/8 match oracle '4\n22759'

gate: BIG WARN (fix this): dp-algorithms: cp3 142 ms is 7.85x cpp (18 ms), tripwire 1.20x
gate: BIG WARN (fix this): dp-algorithms: cp3 142 ms is 8.32x rust (17 ms), tripwire 1.20x
gate: BIG WARN (fix this): dp-algorithms: cp3 142 ms is 6.30x go (22 ms), tripwire 1.00x
gate: BIG WARN (fix this): dp-algorithms: cp3 142 ms is 1.63x js (87 ms), tripwire 1.00x
gate: BIG WARN (fix this): dp-algorithms: cp3 142 ms is 1.29x java (110 ms), tripwire 1.00x
```
<!-- test:dp-algorithms:end -->

<!-- test:embedding-cosine-search:start -->
### embedding-cosine-search
_Updated 2026-12-10T09:22:12 by `python benchmarks/runner/run_benchmark.py --only sse-stream-parser,json-stream-incremental,http-client-concurrent,prompt-context-builder,tokenizer-bpe,json-schema-validation,tool-dispatch,context-deduplication,embedding-cosine-search,binary-serialization,async-task-density,async-task-churn,state-hibernate-resume,actor-mailbox,actor-ping-pong,actor-broadcast,recursive-task-spawn,dag-scheduler,worker-transfer,durable-checkpoint,subprocess-streaming,runtime-soak,promise-chain,async-frame-capture,refcount-churn,cyclic-object-graph,zero-copy-buffer-slice,bounded-async-queue,async-cancellation,timer-density --reps 1`._

```text
  * embedding-cosine-search  expected = 479892159 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms  CV%        vs cp3  RSS MiB  bin KiB
  -----------------------------------------------------------------------
  cpp         94.39    94.39   94.39    -  3.89x faster     12.6       21
  rust        148.5    148.5   148.5    -  2.47x faster     12.5      841
  goose       298.9    298.9   298.9    -  1.23x faster     12.6       58
  js          326.2    326.2   326.2    -  1.13x faster     55.9        -
  cp3         367.3    367.3   367.3    -      baseline     23.3      536
  go          379.5    379.5   379.5    -  1.03x slower     14.7     1751
  java        487.6    487.6   487.6    -  1.33x slower     49.0        2
  python     1402.1   1402.1  1402.1    -  3.82x slower     50.6        -
    +  output verified: 8/8 match oracle '479892159'

gate: BIG WARN (fix this): embedding-cosine-search: cp3 367 ms is 3.89x cpp (94 ms), tripwire 1.20x
gate: BIG WARN (fix this): embedding-cosine-search: cp3 367 ms is 2.47x rust (148 ms), tripwire 1.20x
gate: BIG WARN (fix this): embedding-cosine-search: cp3 367 ms is 1.13x js (326 ms), tripwire 1.00x
```
<!-- test:embedding-cosine-search:end -->

<!-- test:exception-cost:start -->
### exception-cost
_Updated 2026-12-03T23:49:06 by `python benchmarks/runner/run_benchmark.py --reps 10 --seconds 10`._

```text
  ◆ exception-cost  expected = 446742259 446742259 | 1,000,000 throw/catch vs sentinel-return iterations | median/best/p95 ms; C…
  lang    median ms  best ms  p95 ms   CV%        vs cp3  RSS MiB  bin KiB
  ────────────────────────────────────────────────────────────────────────
  java        265.6    246.2   286.9   5.1  4.46x faster    189.3        1
  python      395.0    390.2   545.6  11.4  3.00x faster     11.1        -
  cpp         592.5    584.3   648.7   3.2  2.00x faster      4.9       23
  cp3        1184.7   1161.2  1466.7   8.3      baseline      6.4      523
  js         1741.6   1532.6  1994.6   7.5  1.47x slower     40.6        -
    ✓  output verified: 5/5 match oracle '446742259 446742259'

gate: BIG WARN (fix this): exception-cost: cp3 1185 ms is 2.00x cpp (592 ms), tripwire 1.20x
gate: BIG WARN (fix this): exception-cost: cp3 1185 ms is 3.00x python (395 ms), tripwire 1.00x
gate: BIG WARN (fix this): exception-cost: cp3 1185 ms is 4.46x java (266 ms), tripwire 1.00x
```
<!-- test:exception-cost:end -->

<!-- test:fannkuch-redux:start -->
### fannkuch-redux
_Updated 2026-12-09T15:25:36 by `python benchmarks/runner/run_benchmark.py --only fannkuch-redux --reps 3`._

```text
  * fannkuch-redux  expected = 51
1648 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms   best ms    p95 ms   CV%         vs cp3  RSS MiB  bin KiB
  ----------------------------------------------------------------------------
  goose      2321.6    2313.5    2466.5   3.6   1.17x faster      4.4       58
  cpp        2449.1    2404.9    2563.2   3.3   1.11x faster      5.1       21
  rust       2548.2    2544.9    2879.6   7.2   1.07x faster      6.8      840
  java       2613.9    2587.2    2860.3   5.6   1.04x faster     39.7        1
  go         2620.9    2608.0    3214.7  12.3   1.04x faster      7.9     1750
  cp3        2720.5    2548.0    2737.9   3.9       baseline      6.3      546
  js         4641.7    4478.2    4878.4   4.3   1.71x slower     38.4        -
  python   160031.7  139469.7  192849.5  16.4  58.82x slower     11.1        -
    +  output verified: 8/8 match oracle '51\n1648'

gate: WARN fannkuch-redux: cp3 2721 ms is 1.11x cpp (2449 ms), watch 1.05x
gate: WARN fannkuch-redux: cp3 2721 ms is 1.07x rust (2548 ms), watch 1.05x
gate: BIG WARN (fix this): fannkuch-redux: cp3 2721 ms is 1.04x go (2621 ms), tripwire 1.00x
gate: BIG WARN (fix this): fannkuch-redux: cp3 2721 ms is 1.04x java (2614 ms), tripwire 1.00x
```
<!-- test:fannkuch-redux:end -->

<!-- test:fasta:start -->
### fasta
_Updated 2026-12-09T15:26:50 by `python benchmarks/runner/run_benchmark.py --only fasta --reps 3`._

```text
  * fasta  expected = 750000
1919 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%        vs cp3  RSS MiB  bin KiB
  -------------------------------------------------------------------------
  rust        17.05    15.66   275.5  145.6  9.89x faster      5.8      840
  goose       17.26    16.38   113.9  114.0  9.77x faster      6.3       57
  go          20.24    18.84   683.7  159.2  8.33x faster      8.8     1752
  cpp         22.49    22.40   188.4  123.2  7.50x faster      6.3       21
  java        94.08    76.25   102.2   14.6  1.79x faster     41.3        1
  js          159.8    158.3   168.7    3.5  1.05x faster     61.1        -
  cp3         168.6    28.54   384.4   92.5      baseline     14.3      528
  python      321.2    309.7   346.8    5.8  1.91x slower     20.8        -
    +  output verified: 8/8 match oracle '750000\n1919'

gate: BIG WARN (fix this): fasta: cp3 169 ms is 7.50x cpp (22 ms), tripwire 1.20x
gate: BIG WARN (fix this): fasta: cp3 169 ms is 9.89x rust (17 ms), tripwire 1.20x
gate: BIG WARN (fix this): fasta: cp3 169 ms is 8.33x go (20 ms), tripwire 1.00x
gate: BIG WARN (fix this): fasta: cp3 169 ms is 1.05x js (160 ms), tripwire 1.00x
gate: BIG WARN (fix this): fasta: cp3 169 ms is 1.79x java (94 ms), tripwire 1.00x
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
_Updated 2026-12-09T17:04:49 by `python benchmarks/runner/run_benchmark.py --only compute-single,hello-world,string-churn,dev-reload,array-parallel-sort,health-server,json-post-route --reps 1 --hello-reps 2 --seconds 2 --latency 20 --warmup 10`._

```text
  * hello-world  expected = Hello, world! | spawn -> exit wall time; 2 runs | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%        vs cp3  RSS MiB  bin KiB
  -------------------------------------------------------------------------
  python      67.89    61.49   74.30   13.3  3.07x faster     11.0        -
  js          107.8    103.8   111.8    5.2  1.93x faster     35.2        -
  java        121.4    116.5   126.2    5.6  1.71x faster     39.0        0
  rust        145.6    14.69   276.6  127.2  1.43x faster      4.5      838
  cpp         157.6    108.2   207.0   44.3  1.32x faster      4.2       19
  cp3         208.1    105.2   311.0   69.9      baseline      5.5      508
  go          216.8    17.53   416.1  130.0  1.04x slower      5.9     1750
    +  output verified: 7/7 match oracle 'Hello, world!'

gate: BIG WARN (fix this): hello-world: cp3 208 ms is 1.32x cpp (158 ms), tripwire 1.20x
gate: BIG WARN (fix this): hello-world: cp3 208 ms is 1.43x rust (146 ms), tripwire 1.20x
gate: BIG WARN (fix this): hello-world: cp3 208 ms is 1.93x js (108 ms), tripwire 1.00x
gate: BIG WARN (fix this): hello-world: cp3 208 ms is 3.07x python (68 ms), tripwire 1.00x
gate: BIG WARN (fix this): hello-world: cp3 208 ms is 1.71x java (121 ms), tripwire 1.00x
```
<!-- test:hello-world:end -->

<!-- test:interface-dispatch:start -->
### interface-dispatch
_Updated 2026-12-03T23:43:09 by `python benchmarks/runner/run_benchmark.py --reps 10 --seconds 10`._

```text
  ◆ interface-dispatch  expected = 37999986 66000000 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%        vs cp3  RSS MiB  bin KiB
  ─────────────────────────────────────────────────────────────────────────
  go          49.66    44.86   426.0  130.4  9.99x faster     63.7     1754
  cpp         119.0    111.3   169.6   15.8  4.17x faster    111.6       25
  rust        131.6    127.0   333.7   41.8  3.77x faster     91.2      841
  java        190.3    170.3   206.5    7.1  2.61x faster    154.6        2
  cp3         496.1    483.9   733.8   15.9      baseline    277.7      530
  js          633.8    577.2   735.2    8.9  1.28x slower    389.2        -
  python     1633.9   1536.3  1672.2    2.9  3.29x slower    236.8        -
    ✓  output verified: 7/7 match oracle '37999986 66000000'

gate: BIG WARN (fix this): interface-dispatch: cp3 496 ms is 4.17x cpp (119 ms), tripwire 1.20x
gate: BIG WARN (fix this): interface-dispatch: cp3 496 ms is 3.77x rust (132 ms), tripwire 1.20x
gate: BIG WARN (fix this): interface-dispatch: cp3 496 ms is 9.99x go (50 ms), tripwire 1.00x
gate: BIG WARN (fix this): interface-dispatch: cp3 496 ms is 2.61x java (190 ms), tripwire 1.00x
```
<!-- test:interface-dispatch:end -->

<!-- test:iterators-generators:start -->
### iterators-generators
_Updated 2026-12-09T15:02:59 by `python benchmarks/runner/run_benchmark.py --only iterators-generators --reps 3`._

```text
  * iterators-generators  expected = 742858
28501 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%        vs cp3  RSS MiB  bin KiB
  -------------------------------------------------------------------------
  goose       22.42    21.41   160.0  117.3  7.91x faster      8.2       57
  cpp         33.53    23.84   174.4  109.1  5.29x faster      8.5       20
  rust        34.00    32.44   312.0  127.6  5.22x faster      8.1      839
  go          41.00    28.83   779.7  151.9  4.33x faster     11.1     1752
  java        103.0    76.36   105.9   17.1  1.72x faster     41.8        1
  js          157.1    155.8   180.1    8.3  1.13x faster     63.1        -
  cp3         177.4    25.17   188.2   70.0      baseline     14.4      528
  python      410.9    379.1   428.0    6.1  2.32x slower     32.5        -
    +  output verified: 8/8 match oracle '742858\n28501'

gate: BIG WARN (fix this): iterators-generators: cp3 177 ms is 5.29x cpp (34 ms), tripwire 1.20x
gate: BIG WARN (fix this): iterators-generators: cp3 177 ms is 5.22x rust (34 ms), tripwire 1.20x
gate: BIG WARN (fix this): iterators-generators: cp3 177 ms is 4.33x go (41 ms), tripwire 1.00x
gate: BIG WARN (fix this): iterators-generators: cp3 177 ms is 1.13x js (157 ms), tripwire 1.00x
gate: BIG WARN (fix this): iterators-generators: cp3 177 ms is 1.72x java (103 ms), tripwire 1.00x
```
<!-- test:iterators-generators:end -->

<!-- test:k-nucleotide:start -->
### k-nucleotide
_Updated 2026-12-09T15:27:29 by `python benchmarks/runner/run_benchmark.py --only k-nucleotide --reps 3`._

```text
  * k-nucleotide  expected = 200000
32755 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%         vs cp3  RSS MiB  bin KiB
  --------------------------------------------------------------------------
  rust        10.73    10.60   261.2  153.6  13.56x faster      5.8      840
  cpp         13.08    11.99   165.3  139.0  11.13x faster      6.2       20
  go          13.09    11.86   454.0  159.7  11.11x faster      3.4     1751
  goose       17.26    12.37   164.0  133.5   8.43x faster      5.9       57
  java        93.14    90.41   110.6   11.2   1.56x faster     39.8        1
  js          109.3    103.4   118.0    6.7   1.33x faster     44.2        -
  cp3         145.5    15.30   165.0   74.9       baseline     10.0      526
  python      273.1    264.4   290.5    4.8   1.88x slower     12.6        -
    +  output verified: 8/8 match oracle '200000\n32755'

gate: BIG WARN (fix this): k-nucleotide: cp3 145 ms is 11.13x cpp (13 ms), tripwire 1.20x
gate: BIG WARN (fix this): k-nucleotide: cp3 145 ms is 13.56x rust (11 ms), tripwire 1.20x
gate: BIG WARN (fix this): k-nucleotide: cp3 145 ms is 11.11x go (13 ms), tripwire 1.00x
gate: BIG WARN (fix this): k-nucleotide: cp3 145 ms is 1.33x js (109 ms), tripwire 1.00x
gate: BIG WARN (fix this): k-nucleotide: cp3 145 ms is 1.56x java (93 ms), tripwire 1.00x
```
<!-- test:k-nucleotide:end -->

<!-- test:mandelbrot:start -->
### mandelbrot
_Updated 2026-12-09T15:26:14 by `python benchmarks/runner/run_benchmark.py --only mandelbrot --reps 3`._

```text
  * mandelbrot  expected = 600
3284 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%        vs cp3  RSS MiB  bin KiB
  -------------------------------------------------------------------------
  goose       38.20    37.83   201.9  102.1  4.57x faster      4.3       57
  rust        38.34    36.61   382.8  130.7  4.55x faster      4.7      838
  cpp         40.03    37.60   195.7   99.4  4.36x faster      4.7       19
  go          55.87    34.66   697.3  143.4  3.12x faster      6.0     1750
  js          114.3    106.6   119.0    5.5  1.53x faster     40.1        -
  java        121.1    110.6   136.9   10.8  1.44x faster     39.2        1
  cp3         174.5    37.53   219.5   65.9      baseline      6.3      522
  python     1126.6   1115.9  1150.2    1.6  6.46x slower     11.0        -
    +  output verified: 8/8 match oracle '600\n3284'

gate: BIG WARN (fix this): mandelbrot: cp3 174 ms is 4.36x cpp (40 ms), tripwire 1.20x
gate: BIG WARN (fix this): mandelbrot: cp3 174 ms is 4.55x rust (38 ms), tripwire 1.20x
gate: BIG WARN (fix this): mandelbrot: cp3 174 ms is 3.12x go (56 ms), tripwire 1.00x
gate: BIG WARN (fix this): mandelbrot: cp3 174 ms is 1.53x js (114 ms), tripwire 1.00x
gate: BIG WARN (fix this): mandelbrot: cp3 174 ms is 1.44x java (121 ms), tripwire 1.00x
```
<!-- test:mandelbrot:end -->

<!-- test:map-filter-reduce:start -->
### map-filter-reduce
_Updated 2026-12-09T15:01:21 by `python benchmarks/runner/run_benchmark.py --only map-filter-reduce --reps 3`._

```text
  * map-filter-reduce  expected = 1000000
39277 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%        vs cp3  RSS MiB  bin KiB
  -------------------------------------------------------------------------
  goose       60.27    57.95   232.5   85.6  3.84x faster     23.0       57
  cpp         75.35    65.46   226.9   73.8  3.07x faster     24.7       21
  rust        76.67    71.79   371.0   99.0  3.02x faster     24.0      839
  go          83.93    77.30   748.4  127.2  2.76x faster     67.0     1751
  java        176.3    172.5   179.9    2.1  1.31x faster    122.5        2
  cp3         231.3    77.91   240.2   49.8      baseline     30.0      527
  js          339.0    338.8   349.2    1.7  1.47x slower    153.1        -
  python     1299.4   1238.1  1362.9    4.8  5.62x slower    123.6        -
    +  output verified: 8/8 match oracle '1000000\n39277'

gate: BIG WARN (fix this): map-filter-reduce: cp3 231 ms is 3.07x cpp (75 ms), tripwire 1.20x
gate: BIG WARN (fix this): map-filter-reduce: cp3 231 ms is 3.02x rust (77 ms), tripwire 1.20x
gate: BIG WARN (fix this): map-filter-reduce: cp3 231 ms is 2.76x go (84 ms), tripwire 1.00x
gate: BIG WARN (fix this): map-filter-reduce: cp3 231 ms is 1.31x java (176 ms), tripwire 1.00x
```
<!-- test:map-filter-reduce:end -->

<!-- test:matrix:start -->
### matrix
_Updated 2026-12-09T14:36:41 by `python benchmarks/runner/run_benchmark.py --only matrix --reps 3`._

```text
  * matrix  expected = 128
12922 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%        vs cp3  RSS MiB  bin KiB
  -------------------------------------------------------------------------
  rust        14.63    10.47   294.9  152.8  8.33x faster      4.9      839
  goose       14.98    14.68   141.7  128.2  8.14x faster      3.5       58
  cpp         16.73    16.60   129.1  119.9  7.28x faster      4.1       21
  go          20.21    19.83   464.8  152.6  6.03x faster      6.0     1750
  js          105.6    89.17   108.3   10.3  1.15x faster     41.0        -
  java        113.1    110.7   127.7    7.9  1.08x faster     39.2        1
  cp3         121.9    21.86   172.5   72.7      baseline      7.6      528
  python      737.7    605.5   779.0   12.8  6.05x slower     12.0        -
    +  output verified: 8/8 match oracle '128\n12922'

gate: BIG WARN (fix this): matrix: cp3 122 ms is 7.28x cpp (17 ms), tripwire 1.20x
gate: BIG WARN (fix this): matrix: cp3 122 ms is 8.33x rust (15 ms), tripwire 1.20x
gate: BIG WARN (fix this): matrix: cp3 122 ms is 6.03x go (20 ms), tripwire 1.00x
gate: BIG WARN (fix this): matrix: cp3 122 ms is 1.15x js (106 ms), tripwire 1.00x
gate: BIG WARN (fix this): matrix: cp3 122 ms is 1.08x java (113 ms), tripwire 1.00x
```
<!-- test:matrix:end -->

<!-- test:megamorphic-calls:start -->
### megamorphic-calls
_Updated 2026-12-09T14:37:42 by `python benchmarks/runner/run_benchmark.py --only megamorphic-calls --reps 3`._

```text
  * megamorphic-calls  expected = 200000
6693 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%        vs cp3  RSS MiB  bin KiB
  -------------------------------------------------------------------------
  goose       20.18    17.82   113.6  108.1  8.79x faster     10.2       58
  go          26.20    23.85   444.9  146.9  6.77x faster     13.4     1756
  rust        38.11    35.55   292.6  121.0  4.65x faster     18.2      841
  cpp         40.24    37.99   166.0   90.0  4.41x faster     19.6       23
  java        93.26    92.17   93.86    0.9  1.90x faster     48.4        1
  js          138.8    128.8   150.2    7.7  1.28x faster     69.8        -
  cp3         177.3    95.31   193.8   33.9      baseline     35.8      532
  python      299.1    244.4   319.5   13.5  1.69x slower     48.1        -
    +  output verified: 8/8 match oracle '200000\n6693'

gate: BIG WARN (fix this): megamorphic-calls: cp3 177 ms is 4.41x cpp (40 ms), tripwire 1.20x
gate: BIG WARN (fix this): megamorphic-calls: cp3 177 ms is 4.65x rust (38 ms), tripwire 1.20x
gate: BIG WARN (fix this): megamorphic-calls: cp3 177 ms is 6.77x go (26 ms), tripwire 1.00x
gate: BIG WARN (fix this): megamorphic-calls: cp3 177 ms is 1.28x js (139 ms), tripwire 1.00x
gate: BIG WARN (fix this): megamorphic-calls: cp3 177 ms is 1.90x java (93 ms), tripwire 1.00x
```
<!-- test:megamorphic-calls:end -->

<!-- test:nbody:start -->
### nbody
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
<!-- test:nbody:end -->

<!-- test:promise-chain:start -->
### promise-chain
_Updated 2026-12-10T09:42:44 by `python benchmarks/runner/run_benchmark.py --only sse-stream-parser,json-stream-incremental,http-client-concurrent,prompt-context-builder,tokenizer-bpe,json-schema-validation,tool-dispatch,context-deduplication,embedding-cosine-search,binary-serialization,async-task-density,async-task-churn,state-hibernate-resume,actor-mailbox,actor-ping-pong,actor-broadcast,recursive-task-spawn,dag-scheduler,worker-transfer,durable-checkpoint,subprocess-streaming,runtime-soak,promise-chain,async-frame-capture,refcount-churn,cyclic-object-graph,zero-copy-buffer-slice,bounded-async-queue,async-cancellation,timer-density --reps 1`._

```text
  * promise-chain  expected = final=2000000
side=2000000 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms  CV%  vs cp3  RSS MiB  bin KiB
  -----------------------------------------------------------------
  java        363.7    363.7   363.7    -       -    102.2        2
  js          848.5    848.5   848.5    -       -    432.7        -
  rust        862.9    862.9   862.9    -       -    372.3      844
  go          993.2    993.2   993.2    -       -    221.1     1762
  cpp        1027.3   1027.3  1027.3    -       -    254.4       47
  python     2858.6   2858.6  2858.6    -       -    501.7        -
  cp3             -        -       -    -       -        -        -
    ! cp3  not runnable yet: src/index.cp3:27:1: error: CP3401: type mismatch: cannot assign 'Promise<number>' to 'Promise<i64>'
    +  output verified: 6/6 match oracle 'final=2000000\nside=2000000'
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
_Updated 2026-12-09T15:35:11 by `python benchmarks/runner/run_benchmark.py --only reverse-complement,regex-redux,strings-ops,string-builder,parse-numbers,char-iteration,kmp-search,base64-hex,unicode-upper,template-format --reps 3`._

```text
  * regex-redux  expected = 200000
12364 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%        vs cp3  RSS MiB  bin KiB
  -------------------------------------------------------------------------
  rust        17.63    17.42   322.5  147.7  9.29x faster      8.8      840
  goose       17.70    16.80   121.3  115.7  9.25x faster      7.5       57
  go          22.26    20.46   484.4  152.1  7.35x faster     10.4     1752
  cpp         38.91    37.43   128.7   76.5  4.21x faster      5.7       22
  cp3         163.7    33.40   446.4   98.4      baseline     11.6      530
  js          245.7    232.3   274.2    8.5  1.50x slower     46.5        -
  python      284.2    282.4   297.8    2.9  1.74x slower     17.7        -
  java        558.2    93.29  1511.7  100.3  3.41x slower     42.7        1
    +  output verified: 8/8 match oracle '200000\n12364'

gate: BIG WARN (fix this): regex-redux: cp3 164 ms is 4.21x cpp (39 ms), tripwire 1.20x
gate: BIG WARN (fix this): regex-redux: cp3 164 ms is 9.29x rust (18 ms), tripwire 1.20x
gate: BIG WARN (fix this): regex-redux: cp3 164 ms is 7.35x go (22 ms), tripwire 1.00x
```
<!-- test:regex-redux:end -->

<!-- test:reverse-complement:start -->
### reverse-complement
_Updated 2026-12-09T15:34:54 by `python benchmarks/runner/run_benchmark.py --only reverse-complement,regex-redux,strings-ops,string-builder,parse-numbers,char-iteration,kmp-search,base64-hex,unicode-upper,template-format --reps 3`._

```text
  * reverse-complement  expected = 200000
41347 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%        vs cp3  RSS MiB  bin KiB
  -------------------------------------------------------------------------
  rust        21.49    18.93   274.6  139.9  7.58x faster      5.8      839
  goose       21.49    14.48   179.1  129.8  7.58x faster      3.5       57
  go          21.87    20.50   480.6  152.2  7.44x faster      6.3     1751
  cpp         49.86    36.45   167.7   85.3  3.26x faster      3.7       21
  java        118.2    108.3   125.2    7.2  1.38x faster     39.3        1
  js          162.4    157.3   164.2    2.2  1.00x faster     41.3        -
  cp3         162.8    16.54   165.7   74.2      baseline     10.2      526
  python      201.3    201.3   223.0    6.0  1.24x slower     13.9        -
    +  output verified: 8/8 match oracle '200000\n41347'

gate: BIG WARN (fix this): reverse-complement: cp3 163 ms is 3.26x cpp (50 ms), tripwire 1.20x
gate: BIG WARN (fix this): reverse-complement: cp3 163 ms is 7.58x rust (21 ms), tripwire 1.20x
gate: BIG WARN (fix this): reverse-complement: cp3 163 ms is 7.44x go (22 ms), tripwire 1.00x
gate: BIG WARN (fix this): reverse-complement: cp3 163 ms is 1.00x js (162 ms), tripwire 1.00x
gate: BIG WARN (fix this): reverse-complement: cp3 163 ms is 1.38x java (118 ms), tripwire 1.00x
```
<!-- test:reverse-complement:end -->

<!-- test:sieve:start -->
### sieve
_Updated 2026-12-09T14:34:54 by `python benchmarks/runner/run_benchmark.py --only sieve --reps 3`._

```text
  * sieve  expected = 348513
58728 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%        vs cp3  RSS MiB  bin KiB
  -------------------------------------------------------------------------
  go          71.14    66.43   565.0  122.3  2.98x faster     45.3     1750
  cpp         109.3    96.82   183.5   36.1  1.94x faster     42.9       20
  js          133.2    115.8   182.5   24.0  1.59x faster     57.5        -
  goose       134.0    120.4   193.3   26.0  1.58x faster     42.5       57
  java        184.6    139.4   204.0   18.8  1.15x faster     77.5        1
  rust        199.3    146.6   415.0   56.1  1.06x faster     42.8      839
  cp3         211.7    109.7   243.2   37.1      baseline     44.2      542
  python      583.1    529.1   696.9   14.2  2.75x slower     49.3        -
    +  output verified: 8/8 match oracle '348513\n58728'

gate: BIG WARN (fix this): sieve: cp3 212 ms is 1.94x cpp (109 ms), tripwire 1.20x
gate: WARN sieve: cp3 212 ms is 1.06x rust (199 ms), watch 1.05x
gate: BIG WARN (fix this): sieve: cp3 212 ms is 2.98x go (71 ms), tripwire 1.00x
gate: BIG WARN (fix this): sieve: cp3 212 ms is 1.59x js (133 ms), tripwire 1.00x
gate: BIG WARN (fix this): sieve: cp3 212 ms is 1.15x java (185 ms), tripwire 1.00x
```
<!-- test:sieve:end -->

<!-- test:sort-comparator:start -->
### sort-comparator
_Updated 2026-12-09T14:39:56 by `python benchmarks/runner/run_benchmark.py --only sort-comparator --reps 3`._

```text
  * sort-comparator  expected = 200000
54705 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%        vs cp3  RSS MiB  bin KiB
  -------------------------------------------------------------------------
  rust        57.06    54.80   401.5  116.6  5.43x faster      6.2      841
  cpp         61.03    56.51   223.7   83.7  5.08x faster      6.2       23
  goose       64.77    63.41   183.6   66.4  4.79x faster      6.0       58
  go          93.35    72.76   776.7  127.5  3.32x faster      8.9     1752
  java        218.1    213.2   268.9   13.2  1.42x faster     46.6        2
  js          238.8    219.7   256.0    7.6  1.30x faster     42.4        -
  cp3         310.0    147.6   336.1   38.6      baseline      9.0      529
  python     1475.6   1450.6  1544.3    3.3  4.76x slower     26.5        -
    +  output verified: 8/8 match oracle '200000\n54705'

gate: BIG WARN (fix this): sort-comparator: cp3 310 ms is 5.08x cpp (61 ms), tripwire 1.20x
gate: BIG WARN (fix this): sort-comparator: cp3 310 ms is 5.43x rust (57 ms), tripwire 1.20x
gate: BIG WARN (fix this): sort-comparator: cp3 310 ms is 3.32x go (93 ms), tripwire 1.00x
gate: BIG WARN (fix this): sort-comparator: cp3 310 ms is 1.30x js (239 ms), tripwire 1.00x
gate: BIG WARN (fix this): sort-comparator: cp3 310 ms is 1.42x java (218 ms), tripwire 1.00x
```
<!-- test:sort-comparator:end -->

<!-- test:spectral-norm:start -->
### spectral-norm
_Updated 2026-12-09T15:15:50 by `python benchmarks/runner/run_benchmark.py --only spectral-norm --reps 3`._

```text
  * spectral-norm  expected = 400
31062 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%        vs cp3  RSS MiB  bin KiB
  -------------------------------------------------------------------------
  goose       19.55    17.37   157.9  124.0  8.54x faster      4.3       58
  rust        19.85    17.64   305.2  144.8  8.41x faster      4.7      839
  cpp         24.52    23.31   124.3  101.0  6.81x faster      4.4       20
  go          28.45    20.06   664.7  155.5  5.87x faster      6.0     1751
  js          83.49    82.05   93.56    7.3  2.00x faster     40.5        -
  java        124.1    92.03   140.6   20.8  1.34x faster     39.8        1
  cp3         167.0    27.90   198.7   69.3      baseline      6.4      545
  python      652.8    644.7   662.9    1.4  3.91x slower     11.6        -
    +  output verified: 8/8 match oracle '400\n31062'

gate: BIG WARN (fix this): spectral-norm: cp3 167 ms is 6.81x cpp (25 ms), tripwire 1.20x
gate: BIG WARN (fix this): spectral-norm: cp3 167 ms is 8.41x rust (20 ms), tripwire 1.20x
gate: BIG WARN (fix this): spectral-norm: cp3 167 ms is 5.87x go (28 ms), tripwire 1.00x
gate: BIG WARN (fix this): spectral-norm: cp3 167 ms is 2.00x js (83 ms), tripwire 1.00x
gate: BIG WARN (fix this): spectral-norm: cp3 167 ms is 1.34x java (124 ms), tripwire 1.00x
```
<!-- test:spectral-norm:end -->

<!-- test:timer-density:start -->
### timer-density
_Updated 2026-12-10T09:45:51 by `python benchmarks/runner/run_benchmark.py --only sse-stream-parser,json-stream-incremental,http-client-concurrent,prompt-context-builder,tokenizer-bpe,json-schema-validation,tool-dispatch,context-deduplication,embedding-cosine-search,binary-serialization,async-task-density,async-task-churn,state-hibernate-resume,actor-mailbox,actor-ping-pong,actor-broadcast,recursive-task-spawn,dag-scheduler,worker-transfer,durable-checkpoint,subprocess-streaming,runtime-soak,promise-chain,async-frame-capture,refcount-churn,cyclic-object-graph,zero-copy-buffer-slice,bounded-async-queue,async-cancellation,timer-density --reps 1`._

```text
  * timer-density  expected = fired=133333 sum=13333266667 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms  CV%        vs cp3  RSS MiB  bin KiB
  -----------------------------------------------------------------------
  js          769.0    769.0   769.0    -  1.02x faster     99.2        -
  cp3         786.1    786.1   786.1    -      baseline     27.6      560
  go          887.9    887.9   887.9    -  1.13x slower     46.2     1770
  java        935.4    935.4   935.4    -  1.19x slower     93.6        3
  python     1780.9   1780.9  1780.9    -  2.27x slower     79.3        -
    +  output verified: 5/5 match oracle 'fired=133333 sum=13333266667'

gate: BIG WARN (fix this): timer-density: cp3 786 ms is 1.02x js (769 ms), tripwire 1.00x
```
<!-- test:timer-density:end -->

<!-- test:tool-dispatch:start -->
### tool-dispatch
_Updated 2026-12-10T09:20:57 by `python benchmarks/runner/run_benchmark.py --only sse-stream-parser,json-stream-incremental,http-client-concurrent,prompt-context-builder,tokenizer-bpe,json-schema-validation,tool-dispatch,context-deduplication,embedding-cosine-search,binary-serialization,async-task-density,async-task-churn,state-hibernate-resume,actor-mailbox,actor-ping-pong,actor-broadcast,recursive-task-spawn,dag-scheduler,worker-transfer,durable-checkpoint,subprocess-streaming,runtime-soak,promise-chain,async-frame-capture,refcount-churn,cyclic-object-graph,zero-copy-buffer-slice,bounded-async-queue,async-cancellation,timer-density --reps 1`._

```text
  * tool-dispatch  expected = 569382
30618
891420 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms  CV%        vs cp3  RSS MiB  bin KiB
  -----------------------------------------------------------------------
  cpp         289.0    289.0   289.0    -  4.64x faster      4.6       30
  goose       306.3    306.3   306.3    -  4.37x faster      3.8       58
  rust        388.5    388.5   388.5    -  3.45x faster      4.3      847
  go          605.1    605.1   605.1    -  2.21x faster     10.8     1754
  js          766.1    766.1   766.1    -  1.75x faster     62.7        -
  java        781.2    781.2   781.2    -  1.72x faster     75.4        3
  cp3        1340.0   1340.0  1340.0    -      baseline      7.0      826
  python     2768.0   2768.0  2768.0    -  2.07x slower     11.3        -
    +  output verified: 8/8 match oracle '569382\n30618\n891420'

gate: BIG WARN (fix this): tool-dispatch: cp3 1340 ms is 4.64x cpp (289 ms), tripwire 1.20x
gate: BIG WARN (fix this): tool-dispatch: cp3 1340 ms is 3.45x rust (389 ms), tripwire 1.20x
gate: BIG WARN (fix this): tool-dispatch: cp3 1340 ms is 2.21x go (605 ms), tripwire 1.00x
gate: BIG WARN (fix this): tool-dispatch: cp3 1340 ms is 1.75x js (766 ms), tripwire 1.00x
gate: BIG WARN (fix this): tool-dispatch: cp3 1340 ms is 1.72x java (781 ms), tripwire 1.00x
```
<!-- test:tool-dispatch:end -->

<!-- test:worker-transfer:start -->
### worker-transfer
_Updated 2026-12-10T09:35:14 by `python benchmarks/runner/run_benchmark.py --only sse-stream-parser,json-stream-incremental,http-client-concurrent,prompt-context-builder,tokenizer-bpe,json-schema-validation,tool-dispatch,context-deduplication,embedding-cosine-search,binary-serialization,async-task-density,async-task-churn,state-hibernate-resume,actor-mailbox,actor-ping-pong,actor-broadcast,recursive-task-spawn,dag-scheduler,worker-transfer,durable-checkpoint,subprocess-streaming,runtime-soak,promise-chain,async-frame-capture,refcount-churn,cyclic-object-graph,zero-copy-buffer-slice,bounded-async-queue,async-cancellation,timer-density --reps 1`._

```text
  * worker-transfer  expected = 3200
117037 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms  CV%        vs cp3  RSS MiB  bin KiB
  -----------------------------------------------------------------------
  cpp         375.8    375.8   375.8    -  4.12x faster      5.4       34
  rust        461.8    461.8   461.8    -  3.35x faster      5.1      891
  goose       745.2    745.2   745.2    -  2.08x faster     14.9       61
  java        768.3    768.3   768.3    -  2.01x faster    177.0        3
  go          806.9    806.9   806.9    -  1.92x faster     12.4     1766
  cp3        1547.0   1547.0  1547.0    -      baseline      9.0      612
  python     1802.6   1802.6  1802.6    -  1.17x slower     20.6        -
  js         2294.9   2294.9  2294.9    -  1.48x slower    157.3        -
    +  output verified: 8/8 match oracle '3200\n117037'

gate: BIG WARN (fix this): worker-transfer: cp3 1547 ms is 4.12x cpp (376 ms), tripwire 1.20x
gate: BIG WARN (fix this): worker-transfer: cp3 1547 ms is 3.35x rust (462 ms), tripwire 1.20x
gate: BIG WARN (fix this): worker-transfer: cp3 1547 ms is 1.92x go (807 ms), tripwire 1.00x
gate: BIG WARN (fix this): worker-transfer: cp3 1547 ms is 2.01x java (768 ms), tripwire 1.00x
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
_Updated 2026-12-09T17:17:18 by `python benchmarks/runner/run_benchmark.py --only array-parallel-sort --reps 1`._

```text
  * array-parallel-sort  expected = 240000
25016 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms  CV%        vs cp3  RSS MiB  bin KiB
  -----------------------------------------------------------------------
  goose       19.84    19.84   19.84    -  9.95x faster      8.7       62
  rust        34.60    34.60   34.60    -  5.70x faster      6.9      860
  go          41.21    41.21   41.21    -  4.79x faster      9.0     1784
  cpp         114.6    114.6   114.6    -  1.72x faster      6.5       44
  cp3         197.4    197.4   197.4    -      baseline      9.9      868
  js          301.0    301.0   301.0    -  1.52x slower     60.8        -
  java        362.5    362.5   362.5    -  1.84x slower     49.4        2
  python     1355.2   1355.2  1355.2    -  6.86x slower     27.2        -
    +  output verified: 8/8 match oracle '240000\n25016'

gate: BIG WARN (fix this): array-parallel-sort: cp3 197 ms is 1.72x cpp (115 ms), tripwire 1.20x
gate: BIG WARN (fix this): array-parallel-sort: cp3 197 ms is 5.70x rust (35 ms), tripwire 1.20x
gate: BIG WARN (fix this): array-parallel-sort: cp3 197 ms is 4.79x go (41 ms), tripwire 1.00x
```
<!-- test:array-parallel-sort:end -->

<!-- test:array-sort:start -->
### array-sort
_Updated 2026-12-03T23:53:46 by `python benchmarks/runner/run_benchmark.py --reps 10 --seconds 10`._

```text
  ◆ array-sort  expected = 240000
25016 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%        vs cp3  RSS MiB  bin KiB
  ─────────────────────────────────────────────────────────────────────────
  rust        14.05    11.82   16.38   11.5  2.03x faster      7.8      861
  goose       19.42    17.22   25.19   12.9  1.47x faster      6.6       62
  go          20.52    18.54   35.13   22.3  1.39x faster      9.9     1784
  cpp         22.74    21.62   30.30   10.5  1.25x faster      6.2       44
  cp3         28.53    26.58   202.5  117.5      baseline      9.9      552
  js          86.46    77.79   102.9   10.3  3.03x slower     45.6        -
  java        124.7    122.6   140.0    4.0  4.37x slower     48.4        3
  python      193.2    172.3   270.9   13.5  6.77x slower     24.6        -
    ✓  output verified: 8/8 match oracle '240000\n25016'

gate: BIG WARN (fix this): array-sort: cp3 29 ms is 1.25x cpp (23 ms), tripwire 1.20x
gate: BIG WARN (fix this): array-sort: cp3 29 ms is 2.03x rust (14 ms), tripwire 1.20x
gate: BIG WARN (fix this): array-sort: cp3 29 ms is 1.39x go (21 ms), tripwire 1.00x
```
<!-- test:array-sort:end -->

<!-- test:blur:start -->
### blur
_Updated 2026-12-03T23:51:00 by `python benchmarks/runner/run_benchmark.py --reps 10 --seconds 10`._

```text
  ◆ blur  expected = 256
7734030 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%         vs cp3  RSS MiB  bin KiB
  ──────────────────────────────────────────────────────────────────────────
  rust        12.83    11.90   188.1  176.7   1.68x faster      4.7      843
  cpp         19.29    14.83   100.6   99.7   1.12x faster      4.4       53
  go          21.48    13.47   377.0  200.7   1.00x faster      6.0     1750
  cp3         21.52    18.67   207.2  129.3       baseline      8.6      525
  js          92.31    82.02   149.7   20.5   4.29x slower     41.0        -
  java        115.4    106.3   156.3   13.7   5.36x slower     38.8        1
  python      512.2    500.8   533.1    1.8  23.81x slower     12.2        -
    ✓  output verified: 7/7 match oracle '256\n7734030'

gate: WARN blur: cp3 22 ms is 1.12x cpp (19 ms), watch 1.05x
gate: BIG WARN (fix this): blur: cp3 22 ms is 1.68x rust (13 ms), tripwire 1.20x
gate: BIG WARN (fix this): blur: cp3 22 ms is 1.00x go (21 ms), tripwire 1.00x
```
<!-- test:blur:end -->

<!-- test:buffer-copy:start -->
### buffer-copy
_Updated 2026-12-03T23:38:54 by `python benchmarks/runner/run_benchmark.py --reps 10 --seconds 10`._

```text
  ◆ buffer-copy  expected = 688024 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%        vs cp3  RSS MiB  bin KiB
  ─────────────────────────────────────────────────────────────────────────
  rust        20.97    18.99   224.5  153.2  1.46x faster      4.5      841
  cp3         30.54    26.79   217.7  116.0      baseline      6.4      520
  go          67.17    54.22   603.8  145.3  2.20x slower     59.9     1752
  python      96.69    69.65   157.6   28.7  3.17x slower     11.7        -
  cpp         102.6    23.18   175.1   55.9  3.36x slower      4.5       24
  java        163.2    150.7   172.2    4.3  5.34x slower    264.5        1
  js          266.6    240.1   340.7   11.6  8.73x slower    115.8        -
    ✓  output verified: 7/7 match oracle '688024'

gate: BIG WARN (fix this): buffer-copy: cp3 31 ms is 1.46x rust (21 ms), tripwire 1.20x
```
<!-- test:buffer-copy:end -->

<!-- test:file-big:start -->
### file-big
_Updated 2026-12-03T23:49:42 by `python benchmarks/runner/run_benchmark.py --reps 10 --seconds 10`._

```text
  ◆ file-big  expected = 779913 | 8 MiB file, 8 write/read rounds | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms   CV%        vs cp3  RSS MiB  bin KiB
  ────────────────────────────────────────────────────────────────────────
  js          208.1    200.8   243.1   6.4  2.38x faster    111.4        -
  java        282.6    275.6   313.5   4.1  1.76x faster    131.7        2
  rust        345.7    264.1   530.0  18.8  1.43x faster     20.3      842
  cpp         357.0    315.2   491.9  13.7  1.39x faster     20.8       33
  go          365.1    327.9   701.0  27.4  1.36x faster     47.4     1891
  cp3         496.1    440.1   879.5  27.0      baseline     34.0     1380
  python      624.0    587.3   695.5   4.9  1.26x slower     37.8        -
    ✓  output verified: 7/7 match oracle '779913'

gate: BIG WARN (fix this): file-big: cp3 496 ms is 1.39x cpp (357 ms), tripwire 1.20x
gate: BIG WARN (fix this): file-big: cp3 496 ms is 1.43x rust (346 ms), tripwire 1.20x
gate: BIG WARN (fix this): file-big: cp3 496 ms is 1.36x go (365 ms), tripwire 1.00x
gate: BIG WARN (fix this): file-big: cp3 496 ms is 2.38x js (208 ms), tripwire 1.00x
gate: BIG WARN (fix this): file-big: cp3 496 ms is 1.76x java (283 ms), tripwire 1.00x
```
<!-- test:file-big:end -->

<!-- test:small-array-churn:start -->
### small-array-churn
_Updated 2026-12-03T23:41:58 by `python benchmarks/runner/run_benchmark.py --reps 10 --seconds 10`._

```text
  ◆ small-array-churn  expected = 13500004500000 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%         vs cp3  RSS MiB  bin KiB
  ──────────────────────────────────────────────────────────────────────────
  goose        8.20     7.79   68.19  134.1   3.06x faster      3.9       56
  go           9.53     8.92   376.1  250.9   2.63x faster      5.7     1750
  rust         9.64     8.34   239.7  215.9   2.60x faster      4.4      838
  cp3         25.09    24.50   255.1  132.3       baseline      6.3      512
  java        65.34    64.68   71.92    3.3   2.60x slower     46.1        1
  js          67.54    66.65   72.40    2.5   2.69x slower     40.7        -
  cpp         117.5    116.1   212.8   23.5   4.68x slower      4.7       20
  python      456.6    449.5   674.9   14.3  18.20x slower     11.0        -
    ✓  output verified: 8/8 match oracle '13500004500000'

gate: note: small-array-churn: cp3 25.1 ms vs rust 9.6 ms is noise-scale, ratio not gated
gate: note: small-array-churn: cp3 25.1 ms vs go 9.5 ms is noise-scale, ratio not gated
```
<!-- test:small-array-churn:end -->

<!-- test:sort-big:start -->
### sort-big
_Updated 2026-12-09T15:12:36 by `python benchmarks/runner/run_benchmark.py --only sort-big --reps 3`._

```text
  * sort-big  expected = 1000000
22110 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms   CV%         vs cp3  RSS MiB  bin KiB
  -------------------------------------------------------------------------
  goose       188.5    187.0   346.0  38.0   4.33x faster     22.2       60
  cpp         202.2    189.5   373.2  40.2   4.04x faster     24.5       26
  go          237.8    228.6   894.7  84.2   3.44x faster     18.8     1754
  rust        345.9    333.6   672.3  42.6   2.36x faster     20.0      846
  java        431.8    411.8   462.2   5.8   1.89x faster     73.9        3
  js          696.6    682.2   698.2   1.3   1.17x faster     75.9        -
  cp3         816.9    697.2   864.2  10.9       baseline     51.4      562
  python     9740.0   9385.2  9797.9   2.3  11.92x slower    109.7        -
    +  output verified: 8/8 match oracle '1000000\n22110'

gate: BIG WARN (fix this): sort-big: cp3 817 ms is 4.04x cpp (202 ms), tripwire 1.20x
gate: BIG WARN (fix this): sort-big: cp3 817 ms is 2.36x rust (346 ms), tripwire 1.20x
gate: BIG WARN (fix this): sort-big: cp3 817 ms is 3.44x go (238 ms), tripwire 1.00x
gate: BIG WARN (fix this): sort-big: cp3 817 ms is 1.17x js (697 ms), tripwire 1.00x
gate: BIG WARN (fix this): sort-big: cp3 817 ms is 1.89x java (432 ms), tripwire 1.00x
```
<!-- test:sort-big:end -->

<!-- test:sum-array:start -->
### sum-array
_Updated 2026-12-03T23:53:31 by `python benchmarks/runner/run_benchmark.py --reps 10 --seconds 10`._

```text
  ◆ sum-array  expected = 4000000
15987891712 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%         vs cp3  RSS MiB  bin KiB
  ──────────────────────────────────────────────────────────────────────────
  rust        31.97    29.33   207.5  110.5   1.87x faster     19.5      841
  cpp         35.81    31.48   133.1   66.6   1.67x faster     19.5       49
  go          38.78    33.21   386.3  148.6   1.55x faster     22.2     1750
  cp3         59.94    57.07   251.4   75.3       baseline     69.3      524
  java        117.4    112.9   129.6    4.3   1.96x slower     55.0        1
  js          641.1    615.3   694.9    3.4  10.70x slower     56.2        -
  python     3068.5   3013.9  3182.3    1.7  51.20x slower    159.4        -
    ✓  output verified: 7/7 match oracle '4000000\n15987891712'

gate: BIG WARN (fix this): sum-array: cp3 60 ms is 1.67x cpp (36 ms), tripwire 1.20x
gate: BIG WARN (fix this): sum-array: cp3 60 ms is 1.87x rust (32 ms), tripwire 1.20x
gate: BIG WARN (fix this): sum-array: cp3 60 ms is 1.55x go (39 ms), tripwire 1.00x
```
<!-- test:sum-array:end -->

<!-- test:typed-array-sum:start -->
### typed-array-sum
_Updated 2026-12-03T23:39:20 by `python benchmarks/runner/run_benchmark.py --reps 10 --seconds 10`._

```text
  ◆ typed-array-sum  expected = 135618465 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%         vs cp3  RSS MiB  bin KiB
  ──────────────────────────────────────────────────────────────────────────
  cpp         28.94    27.43   97.58   59.8   1.43x faster     12.9       24
  rust        37.63    32.89   292.0  126.5   1.10x faster     12.9      843
  cp3         41.41    39.41   247.0   97.2       baseline     14.8      562
  go          57.73    37.72   484.5  123.2   1.39x slower     15.6     1750
  js          101.6    94.31   125.2    9.1   2.45x slower     49.0        -
  java        163.1    106.6   199.7   24.5   3.94x slower     48.5        1
  python     1492.0   1446.6  1698.3    5.9  36.03x slower     20.2        -
    ✓  output verified: 7/7 match oracle '135618465'

gate: BIG WARN (fix this): typed-array-sum: cp3 41 ms is 1.43x cpp (29 ms), tripwire 1.20x
gate: WARN typed-array-sum: cp3 41 ms is 1.10x rust (38 ms), watch 1.05x
```
<!-- test:typed-array-sum:end -->

<!-- test:graph-adj-list:start -->
### graph-adj-list
_Updated 2026-12-09T14:17:52 by `python benchmarks/runner/run_benchmark.py --only graph-adj-list --reps 3`._

```text
  * graph-adj-list  expected = 50000
57288 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%         vs cp3  RSS MiB  bin KiB
  --------------------------------------------------------------------------
  goose       23.39    21.91   222.0  129.2  14.42x faster      8.2       58
  go          31.50    31.36   695.4  151.7  10.71x faster     19.0     1752
  cpp         34.94    34.05   201.1  106.8   9.65x faster     11.7       22
  rust        45.36    43.88   461.9  131.1   7.44x faster     14.1      845
  js          105.6    104.7   107.8    1.5   3.19x faster     75.9        -
  java        117.0    103.9   137.0   14.0   2.88x faster     52.1        2
  python      148.2    146.8   151.5    1.6   2.27x faster     25.8        -
  cp3         337.2    119.0   356.3   48.7       baseline     22.4      538
    +  output verified: 8/8 match oracle '50000\n57288'

gate: BIG WARN (fix this): graph-adj-list: cp3 337 ms is 9.65x cpp (35 ms), tripwire 1.20x
gate: BIG WARN (fix this): graph-adj-list: cp3 337 ms is 7.44x rust (45 ms), tripwire 1.20x
gate: BIG WARN (fix this): graph-adj-list: cp3 337 ms is 10.71x go (31 ms), tripwire 1.00x
gate: BIG WARN (fix this): graph-adj-list: cp3 337 ms is 3.19x js (106 ms), tripwire 1.00x
gate: BIG WARN (fix this): graph-adj-list: cp3 337 ms is 2.27x python (148 ms), tripwire 1.00x
gate: BIG WARN (fix this): graph-adj-list: cp3 337 ms is 2.88x java (117 ms), tripwire 1.00x
```
<!-- test:graph-adj-list:end -->

<!-- test:graph-bfs:start -->
### graph-bfs
_Updated 2026-12-03T23:50:13 by `python benchmarks/runner/run_benchmark.py --reps 10 --seconds 10`._

```text
  ◆ graph-bfs  cross-check only (no oracle yet) | graph-bfs | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%         vs cp3  RSS MiB  bin KiB
  ──────────────────────────────────────────────────────────────────────────
  go          32.46    26.05   388.9  166.4   1.97x faster     12.6     1751
  rust        35.63    33.76   233.3  112.7   1.79x faster     10.5      841
  cpp         45.10    40.54   130.2   51.0   1.41x faster      9.8       51
  cp3         63.79    51.37   333.5   89.6       baseline     17.9      529
  java        161.4    155.2   182.8    4.6   2.53x slower     73.2        1
  js          267.7    251.4   280.8    3.5   4.20x slower     85.9        -
  python      770.4    725.6   861.4    5.1  12.08x slower     32.9        -
    ✓  output verified: 7/7 match across languages

gate: BIG WARN (fix this): graph-bfs: cp3 64 ms is 1.41x cpp (45 ms), tripwire 1.20x
gate: BIG WARN (fix this): graph-bfs: cp3 64 ms is 1.79x rust (36 ms), tripwire 1.20x
gate: BIG WARN (fix this): graph-bfs: cp3 64 ms is 1.97x go (32 ms), tripwire 1.00x
```
<!-- test:graph-bfs:end -->

<!-- test:graph-big-traversal:start -->
### graph-big-traversal
_Updated 2026-12-09T14:35:55 by `python benchmarks/runner/run_benchmark.py --only graph-big-traversal --reps 3`._

```text
  * graph-big-traversal  expected = 200000
38831 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms   CV%        vs cp3  RSS MiB  bin KiB
  ------------------------------------------------------------------------
  goose       107.0    89.97   277.1  65.5  4.72x faster     30.8       58
  go          159.7    155.4   607.8  84.5  3.16x faster     72.2     1752
  cpp         165.4    162.8   341.9  46.0  3.06x faster     29.4       22
  rust        189.9    172.6   427.0  54.0  2.66x faster     46.0      842
  js          468.6    439.5   520.0   8.6  1.08x faster    136.7        -
  java        480.3    454.4   648.6  20.0  1.05x faster    140.8        2
  cp3         505.3    482.4   539.7   5.7      baseline     60.7      556
  python     1126.4   1124.3  1174.8   2.5  2.23x slower     92.4        -
    +  output verified: 8/8 match oracle '200000\n38831'

gate: BIG WARN (fix this): graph-big-traversal: cp3 505 ms is 3.06x cpp (165 ms), tripwire 1.20x
gate: BIG WARN (fix this): graph-big-traversal: cp3 505 ms is 2.66x rust (190 ms), tripwire 1.20x
gate: BIG WARN (fix this): graph-big-traversal: cp3 505 ms is 3.16x go (160 ms), tripwire 1.00x
gate: BIG WARN (fix this): graph-big-traversal: cp3 505 ms is 1.08x js (469 ms), tripwire 1.00x
gate: BIG WARN (fix this): graph-big-traversal: cp3 505 ms is 1.05x java (480 ms), tripwire 1.00x
```
<!-- test:graph-big-traversal:end -->

<!-- test:hash-string-int:start -->
### hash-string-int
_Updated 2026-12-09T15:14:09 by `python benchmarks/runner/run_benchmark.py --only hash-string-int --reps 3`._

```text
  * hash-string-int  expected = 181169
34992 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%        vs cp3  RSS MiB  bin KiB
  -------------------------------------------------------------------------
  goose       46.54    42.45   226.8  100.0  5.70x faster     20.9       60
  cpp         56.39    54.28   210.7   83.7  4.71x faster     33.2       22
  go          67.03    58.54   727.2  135.0  3.96x faster     27.2     1754
  rust        85.88    78.87   381.6   94.9  3.09x faster     30.8      842
  java        147.7    137.7   159.4    7.3  1.80x faster     75.7        3
  cp3         265.4    105.3   267.9   43.8      baseline     47.0      554
  js          594.3    590.8   615.5    2.2  2.24x slower     63.1        -
  python     1814.7   1811.6  1837.9    0.8  6.84x slower     61.4        -
    +  output verified: 8/8 match oracle '181169\n34992'

gate: BIG WARN (fix this): hash-string-int: cp3 265 ms is 4.71x cpp (56 ms), tripwire 1.20x
gate: BIG WARN (fix this): hash-string-int: cp3 265 ms is 3.09x rust (86 ms), tripwire 1.20x
gate: BIG WARN (fix this): hash-string-int: cp3 265 ms is 3.96x go (67 ms), tripwire 1.00x
gate: BIG WARN (fix this): hash-string-int: cp3 265 ms is 1.80x java (148 ms), tripwire 1.00x
```
<!-- test:hash-string-int:end -->

<!-- test:map-churn:start -->
### map-churn
_Updated 2026-12-03T23:47:05 by `python benchmarks/runner/run_benchmark.py --reps 10 --seconds 10`._

```text
  ◆ map-churn  expected = 942471769 | 100,000-key hash map, delete/reinsert/update churn | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%        vs cp3  RSS MiB  bin KiB
  ─────────────────────────────────────────────────────────────────────────
  rust        14.42    13.63   210.4  183.0  1.55x faster      6.4      847
  go          16.03    15.34   389.2  221.5  1.40x faster      8.1     1756
  cpp         21.14    19.49   99.25   82.6  1.06x faster      9.1       24
  cp3         22.38    19.28   205.1  127.8      baseline     15.0      796
  python      69.45    66.31   91.77   10.5  3.10x slower     24.0        -
  js          80.22    74.80   108.5   12.1  3.58x slower     47.2        -
  java        110.1    95.76   126.2    8.0  4.92x slower     72.8        1
    ✓  output verified: 7/7 match oracle '942471769'

gate: WARN map-churn: cp3 22 ms is 1.06x cpp (21 ms), watch 1.05x
gate: BIG WARN (fix this): map-churn: cp3 22 ms is 1.55x rust (14 ms), tripwire 1.20x
gate: BIG WARN (fix this): map-churn: cp3 22 ms is 1.40x go (16 ms), tripwire 1.00x
```
<!-- test:map-churn:end -->

<!-- test:push:start -->
### push
_Updated 2026-12-03T23:51:45 by `python benchmarks/runner/run_benchmark.py --reps 10 --seconds 10`._

```text
  ◆ push  expected = 1000000
15625
499758894813
750050 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%         vs cp3  RSS MiB  bin KiB
  ──────────────────────────────────────────────────────────────────────────
  cpp         20.09    19.23   104.5   92.9   1.34x faster     12.3       49
  rust        22.41    18.17   234.7  154.3   1.20x faster     21.2      840
  go          26.70    16.48   378.7  181.9   1.01x faster     22.7     1752
  cp3         26.97    25.70   261.6  127.9       baseline     33.5      543
  java        105.0    102.5   120.2    5.9   3.89x slower     80.7        1
  js          396.4    352.2   431.6    5.7  14.70x slower    301.3        -
  python      729.6    710.1   760.0    2.0  27.05x slower    112.9        -
    ✓  output verified: 7/7 match oracle '1000000\n15625\n499758894813\n750050'

gate: BIG WARN (fix this): push: cp3 27 ms is 1.34x cpp (20 ms), tripwire 1.20x
gate: BIG WARN (fix this): push: cp3 27 ms is 1.20x rust (22 ms), tripwire 1.20x
gate: BIG WARN (fix this): push: cp3 27 ms is 1.01x go (27 ms), tripwire 1.00x
```
<!-- test:push:end -->

<!-- test:skip-list:start -->
### skip-list
_Updated 2026-12-09T14:29:36 by `python benchmarks/runner/run_benchmark.py --only skip-list --reps 3`._

```text
  * skip-list  expected = 50000
18096 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%         vs cp3  RSS MiB  bin KiB
  --------------------------------------------------------------------------
  goose       61.10    59.96   238.2   85.6  32.24x faster     14.4       58
  cpp         64.55    64.37   192.7   69.1  30.51x faster     12.0       23
  go          68.99    65.67   756.7  134.0  28.55x faster     12.3     1754
  rust        78.42    76.12   390.4   99.5  25.12x faster     13.7      843
  java        133.6    132.4   134.1    0.7  14.75x faster     53.2        2
  js          173.4    167.5   179.8    3.5  11.36x faster     66.1        -
  python     1093.9   1091.4  1099.7    0.4   1.80x faster     31.7        -
  cp3        1969.9   1761.6  1974.3    6.4       baseline     22.2      541
    +  output verified: 8/8 match oracle '50000\n18096'

gate: BIG WARN (fix this): skip-list: cp3 1970 ms is 30.51x cpp (65 ms), tripwire 1.20x
gate: BIG WARN (fix this): skip-list: cp3 1970 ms is 25.12x rust (78 ms), tripwire 1.20x
gate: BIG WARN (fix this): skip-list: cp3 1970 ms is 28.55x go (69 ms), tripwire 1.00x
gate: BIG WARN (fix this): skip-list: cp3 1970 ms is 11.36x js (173 ms), tripwire 1.00x
gate: BIG WARN (fix this): skip-list: cp3 1970 ms is 1.80x python (1094 ms), tripwire 1.00x
gate: BIG WARN (fix this): skip-list: cp3 1970 ms is 14.75x java (134 ms), tripwire 1.00x
```
<!-- test:skip-list:end -->

<!-- test:union-find-objects:start -->
### union-find-objects
_Updated 2026-12-09T14:17:20 by `python benchmarks/runner/run_benchmark.py --only union-find-objects --reps 3`._

```text
  * union-find-objects  expected = 10779
856 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%         vs cp3  RSS MiB  bin KiB
  --------------------------------------------------------------------------
  goose       24.43    23.68   209.3  124.7  12.21x faster      8.5       57
  go          30.39    30.08   790.7  154.7   9.81x faster     13.5     1752
  cpp         48.76    27.54   156.0   88.9   6.12x faster     11.9       21
  rust        64.19    64.01   427.8  113.3   4.65x faster     18.7      842
  java        141.5    140.9   158.8    6.9   2.11x faster     45.7        2
  js          247.6    238.7   272.6    6.9   1.20x faster     86.3        -
  cp3         298.3    85.81   321.7   55.2       baseline     33.5      533
  python      555.7    541.8   574.9    3.0   1.86x slower     39.9        -
    +  output verified: 8/8 match oracle '10779\n856'

gate: BIG WARN (fix this): union-find-objects: cp3 298 ms is 6.12x cpp (49 ms), tripwire 1.20x
gate: BIG WARN (fix this): union-find-objects: cp3 298 ms is 4.65x rust (64 ms), tripwire 1.20x
gate: BIG WARN (fix this): union-find-objects: cp3 298 ms is 9.81x go (30 ms), tripwire 1.00x
gate: BIG WARN (fix this): union-find-objects: cp3 298 ms is 1.20x js (248 ms), tripwire 1.00x
gate: BIG WARN (fix this): union-find-objects: cp3 298 ms is 2.11x java (141 ms), tripwire 1.00x
```
<!-- test:union-find-objects:end -->

<!-- test:ast-interp:start -->
### ast-interp
_Updated 2026-12-09T15:02:10 by `python benchmarks/runner/run_benchmark.py --only ast-interp --reps 3`._

```text
  * ast-interp  expected = 742
35079 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%        vs cp3  RSS MiB  bin KiB
  -------------------------------------------------------------------------
  rust        28.05    26.16   307.6  134.3  6.25x faster      4.2      840
  cpp         33.27    21.45   154.3  105.5  5.27x faster      4.7       23
  goose       34.20    27.42   195.5  111.0  5.13x faster      4.4       58
  go          41.75    36.99   647.1  145.0  4.20x faster      5.7     1754
  java        87.45    72.36   103.1   17.5  2.01x faster     39.1        2
  js          117.3    90.37   150.7   25.3  1.50x faster     40.3        -
  cp3         175.4    29.62   204.7   68.7      baseline      6.1      518
  python      267.2    256.6   267.7    2.4  1.52x slower     11.2        -
    +  output verified: 8/8 match oracle '742\n35079'

gate: BIG WARN (fix this): ast-interp: cp3 175 ms is 5.27x cpp (33 ms), tripwire 1.20x
gate: BIG WARN (fix this): ast-interp: cp3 175 ms is 6.25x rust (28 ms), tripwire 1.20x
gate: BIG WARN (fix this): ast-interp: cp3 175 ms is 4.20x go (42 ms), tripwire 1.00x
gate: BIG WARN (fix this): ast-interp: cp3 175 ms is 1.50x js (117 ms), tripwire 1.00x
gate: BIG WARN (fix this): ast-interp: cp3 175 ms is 2.01x java (87 ms), tripwire 1.00x
```
<!-- test:ast-interp:end -->

<!-- test:avl-tree:start -->
### avl-tree
_Updated 2026-12-09T14:16:38 by `python benchmarks/runner/run_benchmark.py --only avl-tree --reps 3`._

```text
  * avl-tree  expected = 50000
33029 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%        vs cp3  RSS MiB  bin KiB
  -------------------------------------------------------------------------
  cpp         32.58    32.35   191.8  107.5  8.52x faster      9.3       25
  go          41.45    41.36   794.0  148.7  6.70x faster      9.2     1756
  rust        53.98    51.99   381.2  116.7  5.14x faster      9.3      842
  goose       60.56    57.20   182.5   71.3  4.58x faster      7.3       59
  js          126.2    110.6   138.6   11.2  2.20x faster     47.0        -
  java        145.5    132.3   146.9    5.7  1.91x faster     43.3        3
  cp3         277.6    176.6   450.9   46.0      baseline     21.5      526
  python     1119.6   1110.2  1127.3    0.8  4.03x slower     25.3        -
    +  output verified: 8/8 match oracle '50000\n33029'

gate: BIG WARN (fix this): avl-tree: cp3 278 ms is 8.52x cpp (33 ms), tripwire 1.20x
gate: BIG WARN (fix this): avl-tree: cp3 278 ms is 5.14x rust (54 ms), tripwire 1.20x
gate: BIG WARN (fix this): avl-tree: cp3 278 ms is 6.70x go (41 ms), tripwire 1.00x
gate: BIG WARN (fix this): avl-tree: cp3 278 ms is 2.20x js (126 ms), tripwire 1.00x
gate: BIG WARN (fix this): avl-tree: cp3 278 ms is 1.91x java (146 ms), tripwire 1.00x
```
<!-- test:avl-tree:end -->

<!-- test:binary-trees:start -->
### binary-trees
_Updated 2026-12-03T23:46:55 by `python benchmarks/runner/run_benchmark.py --reps 10 --seconds 10`._

```text
  ◆ binary-trees  expected = 1348958 | full binary trees to depth 13, recursive build and check | median/best/p95 ms; CV = varia…
  lang    median ms  best ms  p95 ms    CV%        vs cp3  RSS MiB  bin KiB
  ─────────────────────────────────────────────────────────────────────────
  rust        36.79    35.46   188.3   92.9  8.76x faster      4.8      841
  go          39.91    38.81   423.3  155.5  8.07x faster     11.9     1751
  cpp         65.17    64.12   161.9   39.4  4.94x faster      5.3       36
  java        75.66    73.36   81.01    3.3  4.26x faster     60.4        1
  js          78.94    76.07   108.8   13.8  4.08x faster     45.7        -
  python      277.1    275.8   307.4    3.8  1.16x faster     12.7        -
  cp3         322.2    317.4   555.7   23.5      baseline      9.7      526
    ✓  output verified: 7/7 match oracle '1348958'

gate: BIG WARN (fix this): binary-trees: cp3 322 ms is 4.94x cpp (65 ms), tripwire 1.20x
gate: BIG WARN (fix this): binary-trees: cp3 322 ms is 8.76x rust (37 ms), tripwire 1.20x
gate: BIG WARN (fix this): binary-trees: cp3 322 ms is 8.07x go (40 ms), tripwire 1.00x
gate: BIG WARN (fix this): binary-trees: cp3 322 ms is 4.08x js (79 ms), tripwire 1.00x
gate: BIG WARN (fix this): binary-trees: cp3 322 ms is 1.16x python (277 ms), tripwire 1.00x
gate: BIG WARN (fix this): binary-trees: cp3 322 ms is 4.26x java (76 ms), tripwire 1.00x
```
<!-- test:binary-trees:end -->

<!-- test:bst-ops:start -->
### bst-ops
_Updated 2026-12-09T14:18:29 by `python benchmarks/runner/run_benchmark.py --only bst-ops --reps 3`._

```text
  * bst-ops  expected = 46406
45716 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%        vs cp3  RSS MiB  bin KiB
  -------------------------------------------------------------------------
  goose       85.87    84.15   312.4   81.6  5.23x faster      6.5       58
  go          86.32    84.46   665.9  120.2  5.20x faster      8.3     1754
  cpp         94.66    79.09   262.3   69.9  4.75x faster      7.7       24
  rust        106.1    87.62   550.6  105.6  4.23x faster      7.7      840
  java        148.9    148.0   151.7    1.3  3.02x faster     42.8        2
  js          251.3    250.5   252.2    0.3  1.79x faster     61.0        -
  cp3         449.3    235.6   467.7   33.6      baseline     19.4      522
  python     1007.5   1007.0  1019.6    0.7  2.24x slower     22.9        -
    +  output verified: 8/8 match oracle '46406\n45716'

gate: BIG WARN (fix this): bst-ops: cp3 449 ms is 4.75x cpp (95 ms), tripwire 1.20x
gate: BIG WARN (fix this): bst-ops: cp3 449 ms is 4.23x rust (106 ms), tripwire 1.20x
gate: BIG WARN (fix this): bst-ops: cp3 449 ms is 5.20x go (86 ms), tripwire 1.00x
gate: BIG WARN (fix this): bst-ops: cp3 449 ms is 1.79x js (251 ms), tripwire 1.00x
gate: BIG WARN (fix this): bst-ops: cp3 449 ms is 3.02x java (149 ms), tripwire 1.00x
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
_Updated 2026-12-07T08:51:45 by `python benchmarks/runner/run_benchmark.py --only linked-list --reps 3`._

```text
  * linked-list  expected = 500000
922 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms   CV%        vs cp3  RSS MiB  bin KiB
  ------------------------------------------------------------------------
  goose       63.85    63.22   105.0  31.0  6.07x faster      9.6       57
  go          95.99    75.12   115.4  21.1  4.04x faster     14.8     1751
  cpp         103.5    90.42   105.5   8.2  3.74x faster     19.6       20
  rust        104.7    102.8   136.5  16.5  3.70x faster     19.7      839
  java        174.1    151.3   187.1  10.6  2.23x faster     50.7        1
  js          203.1    192.5   329.7  31.6  1.91x faster     70.9        -
  cp3         387.6    155.6   438.8  46.1      baseline     60.4      518
  python      679.2    659.0   727.9   5.1  1.75x slower     74.7        -
    +  output verified: 8/8 match oracle '500000\n922'

gate: BIG WARN (fix this): linked-list: cp3 388 ms is 3.74x cpp (104 ms), tripwire 1.20x
gate: BIG WARN (fix this): linked-list: cp3 388 ms is 3.70x rust (105 ms), tripwire 1.20x
gate: BIG WARN (fix this): linked-list: cp3 388 ms is 4.04x go (96 ms), tripwire 1.00x
gate: BIG WARN (fix this): linked-list: cp3 388 ms is 1.91x js (203 ms), tripwire 1.00x
gate: BIG WARN (fix this): linked-list: cp3 388 ms is 2.23x java (174 ms), tripwire 1.00x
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
_Updated 2026-12-09T14:20:05 by `python benchmarks/runner/run_benchmark.py --only parent-tree --reps 3`._

```text
  * parent-tree  expected = 32767
44205 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%        vs cp3  RSS MiB  bin KiB
  -------------------------------------------------------------------------
  goose       20.32    18.85   163.3  123.0  9.54x faster      4.8       57
  go          25.52    24.53   696.0  155.8  7.59x faster      7.1     1752
  rust        31.58    23.03   363.4  139.3  6.13x faster      6.4      840
  java        104.3    76.73   106.8   17.4  1.86x faster     40.5        1
  js          115.3    112.6   124.6    5.3  1.68x faster     45.0        -
  cpp         159.9    148.3   213.0   19.9  1.21x faster      7.4       72
  cp3         193.7    28.41   200.1   69.2      baseline     12.2      518
  python      217.5    216.2   269.5   13.0  1.12x slower     17.1        -
    +  output verified: 8/8 match oracle '32767\n44205'

gate: BIG WARN (fix this): parent-tree: cp3 194 ms is 1.21x cpp (160 ms), tripwire 1.20x
gate: BIG WARN (fix this): parent-tree: cp3 194 ms is 6.13x rust (32 ms), tripwire 1.20x
gate: BIG WARN (fix this): parent-tree: cp3 194 ms is 7.59x go (26 ms), tripwire 1.00x
gate: BIG WARN (fix this): parent-tree: cp3 194 ms is 1.68x js (115 ms), tripwire 1.00x
gate: BIG WARN (fix this): parent-tree: cp3 194 ms is 1.86x java (104 ms), tripwire 1.00x
```
<!-- test:parent-tree:end -->

<!-- test:records:start -->
### records
_Updated 2026-12-03T23:51:58 by `python benchmarks/runner/run_benchmark.py --reps 10 --seconds 10`._

```text
  ◆ records  expected = 100000
17463411840 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%        vs cp3  RSS MiB  bin KiB
  ─────────────────────────────────────────────────────────────────────────
  goose       17.22    16.57   106.1  106.1  2.63x faster      7.4       61
  rust        17.75    14.00   262.0  179.1  2.55x faster     11.8      841
  cpp         18.59    16.34   101.0   96.0  2.44x faster      8.8       51
  go          21.91    14.86   328.1  179.5  2.07x faster     11.5     1752
  cp3         45.33    43.28   251.1   94.9      baseline     17.2      542
  java        89.99    82.07   100.4    6.3  1.99x slower     45.2        2
  js          137.3    116.3   149.2    9.3  3.03x slower     69.2        -
  python      242.5    229.0   317.9   10.9  5.35x slower     27.0        -
    ✓  output verified: 8/8 match oracle '100000\n17463411840'

gate: BIG WARN (fix this): records: cp3 45 ms is 2.44x cpp (19 ms), tripwire 1.20x
gate: BIG WARN (fix this): records: cp3 45 ms is 2.55x rust (18 ms), tripwire 1.20x
gate: BIG WARN (fix this): records: cp3 45 ms is 2.07x go (22 ms), tripwire 1.00x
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

<!-- test:tree-walk:start -->
### tree-walk
_Updated 2026-12-03T23:49:52 by `python benchmarks/runner/run_benchmark.py --reps 10 --seconds 10`._

```text
  ◆ tree-walk  expected = 16383
66134180 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%        vs cp3  RSS MiB  bin KiB
  ─────────────────────────────────────────────────────────────────────────
  go          10.39     9.02   376.2  245.0  2.24x faster      6.1     1752
  rust        13.93    11.83   231.9  191.9  1.67x faster      4.8      841
  cpp         18.01    12.29   118.4  114.1  1.29x faster      4.7       71
  cp3         23.31    21.90   223.2  129.0      baseline      7.6      516
  python      71.40    67.17   105.9   15.6  3.06x slower     12.6        -
  js          76.54    70.45   129.4   22.0  3.28x slower     43.8        -
  java        93.26    76.82   98.01    7.8  4.00x slower     39.1        1
    ✓  output verified: 7/7 match oracle '16383\n66134180'

gate: BIG WARN (fix this): tree-walk: cp3 23 ms is 1.29x cpp (18 ms), tripwire 1.20x
gate: BIG WARN (fix this): tree-walk: cp3 23 ms is 1.67x rust (14 ms), tripwire 1.20x
gate: BIG WARN (fix this): tree-walk: cp3 23 ms is 2.24x go (10 ms), tripwire 1.00x
```
<!-- test:tree-walk:end -->

<!-- test:base64-hex:start -->
### base64-hex
_Updated 2026-12-09T15:36:46 by `python benchmarks/runner/run_benchmark.py --only reverse-complement,regex-redux,strings-ops,string-builder,parse-numbers,char-iteration,kmp-search,base64-hex,unicode-upper,template-format --reps 3`._

```text
  * base64-hex  expected = 300003
29759 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%        vs cp3  RSS MiB  bin KiB
  -------------------------------------------------------------------------
  go          21.13    19.97   539.1  154.8  7.96x faster      4.9     1752
  rust        23.00    21.61   200.9  126.0  7.31x faster      7.0      840
  cpp         26.59    20.61   136.4  106.5  6.33x faster      6.5       21
  goose       33.20    30.59   143.5   93.3  5.07x faster      6.7       59
  java        102.5    85.15   109.4   12.6  1.64x faster     41.6        2
  js          124.0    122.3   134.3    5.1  1.36x faster     45.3        -
  cp3         168.2    27.12   186.8   68.6      baseline     12.8      540
  python      326.7    309.0   361.8    8.1  1.94x slower     18.0        -
    +  output verified: 8/8 match oracle '300003\n29759'

gate: BIG WARN (fix this): base64-hex: cp3 168 ms is 6.33x cpp (27 ms), tripwire 1.20x
gate: BIG WARN (fix this): base64-hex: cp3 168 ms is 7.31x rust (23 ms), tripwire 1.20x
gate: BIG WARN (fix this): base64-hex: cp3 168 ms is 7.96x go (21 ms), tripwire 1.00x
gate: BIG WARN (fix this): base64-hex: cp3 168 ms is 1.36x js (124 ms), tripwire 1.00x
gate: BIG WARN (fix this): base64-hex: cp3 168 ms is 1.64x java (102 ms), tripwire 1.00x
```
<!-- test:base64-hex:end -->

<!-- test:char-iteration:start -->
### char-iteration
_Updated 2026-12-09T15:36:19 by `python benchmarks/runner/run_benchmark.py --only reverse-complement,regex-redux,strings-ops,string-builder,parse-numbers,char-iteration,kmp-search,base64-hex,unicode-upper,template-format --reps 3`._

```text
  * char-iteration  expected = 1000000
40484 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%        vs cp3  RSS MiB  bin KiB
  -------------------------------------------------------------------------
  go          32.55    31.65   494.3  143.3  5.02x faster     14.7     1752
  cpp         32.80    32.31   111.0   77.1  4.98x faster     12.3       21
  goose       34.76    32.49   178.2  102.0  4.70x faster     11.5       57
  rust        37.58    36.10   291.8  120.8  4.35x faster     12.3      839
  java        102.1    100.4   113.7    6.9  1.60x faster     45.7        1
  cp3         163.5    47.04   191.7   57.2      baseline     22.3      526
  js          252.0    244.4   260.3    3.1  1.54x slower     95.9        -
  python      977.9    974.7  1002.8    1.6  5.98x slower     27.0        -
    +  output verified: 8/8 match oracle '1000000\n40484'

gate: BIG WARN (fix this): char-iteration: cp3 163 ms is 4.98x cpp (33 ms), tripwire 1.20x
gate: BIG WARN (fix this): char-iteration: cp3 163 ms is 4.35x rust (38 ms), tripwire 1.20x
gate: BIG WARN (fix this): char-iteration: cp3 163 ms is 5.02x go (33 ms), tripwire 1.00x
gate: BIG WARN (fix this): char-iteration: cp3 163 ms is 1.60x java (102 ms), tripwire 1.00x
```
<!-- test:char-iteration:end -->

<!-- test:kmp-search:start -->
### kmp-search
_Updated 2026-12-09T15:36:32 by `python benchmarks/runner/run_benchmark.py --only reverse-complement,regex-redux,strings-ops,string-builder,parse-numbers,char-iteration,kmp-search,base64-hex,unicode-upper,template-format --reps 3`._

```text
  * kmp-search  expected = 4
48080 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%        vs cp3  RSS MiB  bin KiB
  -------------------------------------------------------------------------
  goose       17.61    16.29   166.7  129.3  6.56x faster      3.6       58
  cpp         19.05    17.33   146.3  121.5  6.07x faster      6.1       22
  go          20.53    15.69   642.6  159.3  5.63x faster      3.4     1752
  rust        20.54    18.07   245.3  137.9  5.63x faster      3.5      841
  java        103.6    87.72   109.1   11.1  1.12x faster     41.4        1
  cp3         115.6    22.94   153.4   69.0      baseline     14.4      532
  js          149.7    140.6   157.3    5.6  1.30x slower     41.3        -
  python      267.9    266.0   311.8    9.2  2.32x slower     20.5        -
    +  output verified: 8/8 match oracle '4\n48080'

gate: BIG WARN (fix this): kmp-search: cp3 116 ms is 6.07x cpp (19 ms), tripwire 1.20x
gate: BIG WARN (fix this): kmp-search: cp3 116 ms is 5.63x rust (21 ms), tripwire 1.20x
gate: BIG WARN (fix this): kmp-search: cp3 116 ms is 5.63x go (21 ms), tripwire 1.00x
gate: BIG WARN (fix this): kmp-search: cp3 116 ms is 1.12x java (104 ms), tripwire 1.00x
```
<!-- test:kmp-search:end -->

<!-- test:parse-numbers:start -->
### parse-numbers
_Updated 2026-12-09T15:36:02 by `python benchmarks/runner/run_benchmark.py --only reverse-complement,regex-redux,strings-ops,string-builder,parse-numbers,char-iteration,kmp-search,base64-hex,unicode-upper,template-format --reps 3`._

```text
  * parse-numbers  expected = 200000
61894 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%        vs cp3  RSS MiB  bin KiB
  -------------------------------------------------------------------------
  rust        45.51    41.30   334.8  119.7  5.22x faster     18.0      843
  goose       57.20    56.13   153.2   62.8  4.15x faster     21.9       59
  cpp         104.0    85.10   198.7   47.1  2.28x faster     18.5       25
  java        140.3    139.0   176.7   14.0  1.69x faster     72.4        2
  go          145.7    63.95   695.9  113.9  1.63x faster     21.4     1754
  cp3         237.5    101.5   280.9   45.3      baseline     51.5      530
  js          303.0    301.2   331.2    5.4  1.28x slower    146.8        -
  python     1142.4   1135.8  1266.0    6.2  4.81x slower     48.8        -
    +  output verified: 8/8 match oracle '200000\n61894'

gate: BIG WARN (fix this): parse-numbers: cp3 238 ms is 2.28x cpp (104 ms), tripwire 1.20x
gate: BIG WARN (fix this): parse-numbers: cp3 238 ms is 5.22x rust (46 ms), tripwire 1.20x
gate: BIG WARN (fix this): parse-numbers: cp3 238 ms is 1.63x go (146 ms), tripwire 1.00x
gate: BIG WARN (fix this): parse-numbers: cp3 238 ms is 1.69x java (140 ms), tripwire 1.00x
```
<!-- test:parse-numbers:end -->

<!-- test:regex-scan:start -->
### regex-scan
_Updated 2026-12-03T23:47:50 by `python benchmarks/runner/run_benchmark.py --reps 10 --seconds 10`._

```text
  ◆ regex-scan  expected = 735703090 | 240,000-byte text, global [0-9]+ scan, 8 rounds | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%        vs cp3  RSS MiB  bin KiB
  ─────────────────────────────────────────────────────────────────────────
  cp3         33.93    33.47   301.2  122.3      baseline      9.0     1233
  cpp         58.45    57.01   92.42   20.2  1.72x slower      5.0      124
  js          73.06    70.56   79.69    4.1  2.15x slower     44.3        -
  go          89.50    87.33   503.7   98.0  2.64x slower     12.0     2074
  python      92.53    89.38   132.7   16.4  2.73x slower     15.5        -
  java        127.4    102.5   158.7   14.4  3.76x slower     55.0        1
    ✓  output verified: 6/6 match oracle '735703090'
```
<!-- test:regex-scan:end -->

<!-- test:sexp:start -->
### sexp
_Updated 2026-12-03T23:52:19 by `python benchmarks/runner/run_benchmark.py --reps 10 --seconds 10`._

```text
  ◆ sexp  cross-check only (no oracle yet) | sexp | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%        vs cp3  RSS MiB  bin KiB
  ─────────────────────────────────────────────────────────────────────────
  go          11.89    11.03   283.2  217.3  6.09x faster      6.2     1754
  cpp         13.18    10.40   75.45  101.0  5.50x faster      4.7       56
  rust        15.28    11.03   224.2  180.0  4.74x faster      4.7      841
  cp3         72.43    70.88   276.2   70.6      baseline      7.1      532
  java        79.18    71.64   125.7   19.9  1.09x slower     39.8        1
  js          79.97    73.15   115.1   14.6  1.10x slower     44.1        -
  python      110.5    101.4   137.6   11.2  1.53x slower     11.8        -
    ✗  rust output '122590\n6764934848165057546'; expected '56938\n13287444230854067034'

gate: BIG WARN (fix this): sexp: cp3 72 ms is 5.50x cpp (13 ms), tripwire 1.20x
gate: BIG WARN (fix this): sexp: cp3 72 ms is 4.74x rust (15 ms), tripwire 1.20x
gate: BIG WARN (fix this): sexp: cp3 72 ms is 6.09x go (12 ms), tripwire 1.00x
```
<!-- test:sexp:end -->

<!-- test:string-builder:start -->
### string-builder
_Updated 2026-12-09T15:35:43 by `python benchmarks/runner/run_benchmark.py --only reverse-complement,regex-redux,strings-ops,string-builder,parse-numbers,char-iteration,kmp-search,base64-hex,unicode-upper,template-format --reps 3`._

```text
  * string-builder  expected = 600000
26015 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%        vs cp3  RSS MiB  bin KiB
  -------------------------------------------------------------------------
  rust        34.59    30.51   294.1  126.1  4.91x faster     13.3      843
  goose       35.38    33.49   184.6  102.6  4.80x faster      9.0       58
  go          47.81    47.05   571.5  136.2  3.55x faster     23.4     1754
  cpp         96.19    94.09   151.3   28.5  1.76x faster     13.7       24
  cp3         169.7    32.35   172.3   64.2      baseline     19.3      536
  java        176.1    159.5   176.8    5.7  1.04x slower     86.8        2
  js          194.9    187.3   216.9    7.7  1.15x slower     86.3        -
  python      450.7    424.9   452.4    3.5  2.66x slower     21.2        -
    +  output verified: 8/8 match oracle '600000\n26015'

gate: BIG WARN (fix this): string-builder: cp3 170 ms is 1.76x cpp (96 ms), tripwire 1.20x
gate: BIG WARN (fix this): string-builder: cp3 170 ms is 4.91x rust (35 ms), tripwire 1.20x
gate: BIG WARN (fix this): string-builder: cp3 170 ms is 3.55x go (48 ms), tripwire 1.00x
```
<!-- test:string-builder:end -->

<!-- test:string-churn:start -->
### string-churn
_Updated 2026-12-09T17:05:53 by `python benchmarks/runner/run_benchmark.py --only compute-single,hello-world,string-churn,dev-reload,array-parallel-sort,health-server,json-post-route --reps 1 --hello-reps 2 --seconds 2 --latency 20 --warmup 10`._

```text
  * string-churn  expected = 852167 | scale: default (50000 iterations) | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms  CV%         vs cp3  RSS MiB  bin KiB
  ------------------------------------------------------------------------
  cp3         818.7    818.7   818.7    -       baseline      7.0      532
  rust        883.9    883.9   883.9    -   1.08x slower      6.7      841
  cpp        3903.0   3903.0  3903.0    -   4.77x slower      5.1       23
  python     4036.1   4036.1  4036.1    -   4.93x slower     11.1        -
  js         5910.8   5910.8  5910.8    -   7.22x slower     46.4        -
  java       7023.1   7023.1  7023.1    -   8.58x slower    391.7        2
  go         8834.1   8834.1  8834.1    -  10.79x slower     51.7     1765
    +  output verified: 7/7 match oracle '852167'
```
<!-- test:string-churn:end -->

<!-- test:strings-ops:start -->
### strings-ops
_Updated 2026-12-09T15:35:26 by `python benchmarks/runner/run_benchmark.py --only reverse-complement,regex-redux,strings-ops,string-builder,parse-numbers,char-iteration,kmp-search,base64-hex,unicode-upper,template-format --reps 3`._

```text
  * strings-ops  expected = 20000
29925 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%         vs cp3  RSS MiB  bin KiB
  --------------------------------------------------------------------------
  goose       14.61    14.38   100.3  114.9  10.05x faster      6.6       58
  rust        18.76    16.56   303.9  146.2   7.83x faster      3.5      842
  go          25.24    22.59   351.8  142.1   5.82x faster     14.5     1752
  cpp         74.72    71.71   179.1   56.4   1.97x faster      9.2       23
  js          120.9    119.4   135.1    6.9   1.21x faster     53.5        -
  java        129.4    107.8   140.7   13.2   1.13x faster     45.0        2
  python      143.9    143.8   176.0   12.0   1.02x faster     16.6        -
  cp3         146.8    25.25   192.8   71.2       baseline     12.3      529
    +  output verified: 8/8 match oracle '20000\n29925'

gate: BIG WARN (fix this): strings-ops: cp3 147 ms is 1.97x cpp (75 ms), tripwire 1.20x
gate: BIG WARN (fix this): strings-ops: cp3 147 ms is 7.83x rust (19 ms), tripwire 1.20x
gate: BIG WARN (fix this): strings-ops: cp3 147 ms is 5.82x go (25 ms), tripwire 1.00x
gate: BIG WARN (fix this): strings-ops: cp3 147 ms is 1.21x js (121 ms), tripwire 1.00x
gate: BIG WARN (fix this): strings-ops: cp3 147 ms is 1.02x python (144 ms), tripwire 1.00x
gate: BIG WARN (fix this): strings-ops: cp3 147 ms is 1.13x java (129 ms), tripwire 1.00x
```
<!-- test:strings-ops:end -->

<!-- test:strlist:start -->
### strlist
_Updated 2026-12-03T23:50:35 by `python benchmarks/runner/run_benchmark.py --reps 10 --seconds 10`._

```text
  ◆ strlist  expected = 100000
92177148 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%         vs cp3  RSS MiB  bin KiB
  ──────────────────────────────────────────────────────────────────────────
  cpp         22.97    20.38   81.22   61.8   3.06x faster      9.2       50
  rust        25.99    23.56   237.7  142.8   2.70x faster      9.6      841
  go          30.06    22.92   416.0  182.6   2.34x faster     15.7     1751
  cp3         70.19    69.26   266.3   72.4       baseline     14.4      544
  java        123.9    104.0   131.2    6.0   1.77x slower     53.4        1
  js          292.3    280.5   312.6    4.0   4.16x slower     84.0        -
  python      833.0    815.1   903.5    3.3  11.87x slower     19.0        -
    ✓  output verified: 7/7 match oracle '100000\n92177148'

gate: BIG WARN (fix this): strlist: cp3 70 ms is 3.06x cpp (23 ms), tripwire 1.20x
gate: BIG WARN (fix this): strlist: cp3 70 ms is 2.70x rust (26 ms), tripwire 1.20x
gate: BIG WARN (fix this): strlist: cp3 70 ms is 2.34x go (30 ms), tripwire 1.00x
```
<!-- test:strlist:end -->

<!-- test:template-format:start -->
### template-format
_Updated 2026-12-09T15:37:13 by `python benchmarks/runner/run_benchmark.py --only reverse-complement,regex-redux,strings-ops,string-builder,parse-numbers,char-iteration,kmp-search,base64-hex,unicode-upper,template-format --reps 3`._

```text
  * template-format  expected = 20000
28308 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%        vs cp3  RSS MiB  bin KiB
  -------------------------------------------------------------------------
  cpp         21.90    20.91   135.6  110.9  7.16x faster      4.7       24
  goose       22.64    22.28   163.3  117.1  6.93x faster      3.8       61
  go          24.75    23.48   619.8  154.4  6.34x faster      6.0     1756
  rust        24.97    22.89   304.0  137.9  6.28x faster      4.8      844
  java        127.3    126.6   185.7   23.2  1.23x faster     55.8        3
  js          132.8    126.4   134.7    3.3  1.18x faster     43.3        -
  cp3         156.8    53.41   201.4   55.3      baseline      6.1      536
  python      431.8    428.3   456.3    3.5  2.75x slower     11.7        -
    +  output verified: 8/8 match oracle '20000\n28308'

gate: BIG WARN (fix this): template-format: cp3 157 ms is 7.16x cpp (22 ms), tripwire 1.20x
gate: BIG WARN (fix this): template-format: cp3 157 ms is 6.28x rust (25 ms), tripwire 1.20x
gate: BIG WARN (fix this): template-format: cp3 157 ms is 6.34x go (25 ms), tripwire 1.00x
gate: BIG WARN (fix this): template-format: cp3 157 ms is 1.18x js (133 ms), tripwire 1.00x
gate: BIG WARN (fix this): template-format: cp3 157 ms is 1.23x java (127 ms), tripwire 1.00x
```
<!-- test:template-format:end -->

<!-- test:tokenizer-bpe:start -->
### tokenizer-bpe
_Updated 2026-12-10T09:19:48 by `python benchmarks/runner/run_benchmark.py --only sse-stream-parser,json-stream-incremental,http-client-concurrent,prompt-context-builder,tokenizer-bpe,json-schema-validation,tool-dispatch,context-deduplication,embedding-cosine-search,binary-serialization,async-task-density,async-task-churn,state-hibernate-resume,actor-mailbox,actor-ping-pong,actor-broadcast,recursive-task-spawn,dag-scheduler,worker-transfer,durable-checkpoint,subprocess-streaming,runtime-soak,promise-chain,async-frame-capture,refcount-churn,cyclic-object-graph,zero-copy-buffer-slice,bounded-async-queue,async-cancellation,timer-density --reps 1`._

```text
  * tokenizer-bpe  expected = 233339
6459
66666
1 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms  CV%         vs cp3  RSS MiB  bin KiB
  ------------------------------------------------------------------------
  cpp         112.5    112.5   112.5    -   3.85x faster      8.1       25
  rust        202.6    202.6   202.6    -   2.14x faster     11.5      844
  go          299.8    299.8   299.8    -   1.45x faster     27.9     1756
  cp3         433.2    433.2   433.2    -       baseline     22.1      564
  goose       434.1    434.1   434.1    -   1.00x slower     15.2       64
  js          531.2    531.2   531.2    -   1.23x slower    160.6        -
  java        728.1    728.1   728.1    -   1.68x slower     67.3        3
  python     9161.2   9161.2  9161.2    -  21.15x slower     25.3        -
    +  output verified: 8/8 match oracle '233339\n6459\n66666\n1'

gate: BIG WARN (fix this): tokenizer-bpe: cp3 433 ms is 3.85x cpp (112 ms), tripwire 1.20x
gate: BIG WARN (fix this): tokenizer-bpe: cp3 433 ms is 2.14x rust (203 ms), tripwire 1.20x
gate: BIG WARN (fix this): tokenizer-bpe: cp3 433 ms is 1.45x go (300 ms), tripwire 1.00x
```
<!-- test:tokenizer-bpe:end -->

<!-- test:trie:start -->
### trie
_Updated 2026-12-09T14:15:39 by `python benchmarks/runner/run_benchmark.py --only trie --reps 3`._

```text
  * trie  expected = 264534
25805 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%        vs cp3  RSS MiB  bin KiB
  -------------------------------------------------------------------------
  goose       70.35    69.70   235.3   76.3  5.73x faster     10.6       58
  go          72.20    69.51   851.0  136.1  5.58x faster     16.0     1752
  cpp         91.29    85.98   270.2   70.3  4.41x faster     16.8       21
  rust        120.3    119.1   575.8   96.9  3.35x faster     21.0      843
  java        124.0    122.3   128.5    2.6  3.25x faster     46.4        2
  js          353.4    349.4   388.2    5.9  1.14x faster     86.9        -
  cp3         403.0    181.1   423.1   40.0      baseline     55.8      535
  python      987.6    979.8  1012.4    1.7  2.45x slower     40.0        -
    +  output verified: 8/8 match oracle '264534\n25805'

gate: BIG WARN (fix this): trie: cp3 403 ms is 4.41x cpp (91 ms), tripwire 1.20x
gate: BIG WARN (fix this): trie: cp3 403 ms is 3.35x rust (120 ms), tripwire 1.20x
gate: BIG WARN (fix this): trie: cp3 403 ms is 5.58x go (72 ms), tripwire 1.00x
gate: BIG WARN (fix this): trie: cp3 403 ms is 1.14x js (353 ms), tripwire 1.00x
gate: BIG WARN (fix this): trie: cp3 403 ms is 3.25x java (124 ms), tripwire 1.00x
```
<!-- test:trie:end -->

<!-- test:unicode-upper:start -->
### unicode-upper
_Updated 2026-12-09T15:36:59 by `python benchmarks/runner/run_benchmark.py --only reverse-complement,regex-redux,strings-ops,string-builder,parse-numbers,char-iteration,kmp-search,base64-hex,unicode-upper,template-format --reps 3`._

```text
  * unicode-upper  expected = 200000
60754 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%        vs cp3  RSS MiB  bin KiB
  -------------------------------------------------------------------------
  rust        18.72    17.18   251.6  140.8  7.94x faster      5.8      839
  goose       19.22    18.02   176.6  128.0  7.74x faster      3.6       57
  cpp         20.02    19.17   136.9  115.4  7.43x faster      6.2       21
  go          20.61    17.53   506.3  155.0  7.22x faster      7.2     1751
  java        91.85    91.11   117.2   14.9  1.62x faster     40.9        1
  js          134.1    131.2   135.1    1.5  1.11x faster     43.4        -
  cp3         148.7    23.50   388.7   99.3      baseline     10.0      524
  python      237.0    234.2   282.6   10.8  1.59x slower     12.6        -
    +  output verified: 8/8 match oracle '200000\n60754'

gate: BIG WARN (fix this): unicode-upper: cp3 149 ms is 7.43x cpp (20 ms), tripwire 1.20x
gate: BIG WARN (fix this): unicode-upper: cp3 149 ms is 7.94x rust (19 ms), tripwire 1.20x
gate: BIG WARN (fix this): unicode-upper: cp3 149 ms is 7.22x go (21 ms), tripwire 1.00x
gate: BIG WARN (fix this): unicode-upper: cp3 149 ms is 1.11x js (134 ms), tripwire 1.00x
gate: BIG WARN (fix this): unicode-upper: cp3 149 ms is 1.62x java (92 ms), tripwire 1.00x
```
<!-- test:unicode-upper:end -->

<!-- test:utf8-text:start -->
### utf8-text
_Updated 2026-12-03T23:47:39 by `python benchmarks/runner/run_benchmark.py --reps 10 --seconds 10`._

```text
  ◆ utf8-text  expected = 78156718 | 417,792-byte UTF-8 text, 32 manual decode rounds | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%         vs cp3  RSS MiB  bin KiB
  ──────────────────────────────────────────────────────────────────────────
  rust        48.12    47.59   281.3  102.0   1.78x faster      4.6      841
  go          51.83    48.20   405.9  126.0   1.65x faster      6.2     1756
  cpp         53.40    52.82   136.2   42.0   1.61x faster      4.9       24
  cp3         85.73    84.78   288.7   63.3       baseline      6.8      534
  java        114.1    112.2   117.8    1.3   1.33x slower     42.3        2
  js          204.1    182.9   228.8    6.2   2.38x slower     41.0        -
  python     2218.1   2176.4  2346.1    2.4  25.87x slower     12.7        -
    ✓  output verified: 7/7 match oracle '78156718'

gate: BIG WARN (fix this): utf8-text: cp3 86 ms is 1.61x cpp (53 ms), tripwire 1.20x
gate: BIG WARN (fix this): utf8-text: cp3 86 ms is 1.78x rust (48 ms), tripwire 1.20x
gate: BIG WARN (fix this): utf8-text: cp3 86 ms is 1.65x go (52 ms), tripwire 1.00x
```
<!-- test:utf8-text:end -->

<!-- test:word-frequency:start -->
### word-frequency
_Updated 2026-12-03T23:40:29 by `python benchmarks/runner/run_benchmark.py --reps 10 --seconds 10`._

```text
  ◆ word-frequency  expected = 37425343 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%        vs cp3  RSS MiB  bin KiB
  ─────────────────────────────────────────────────────────────────────────
  go          52.57    45.69   390.6  125.6  1.95x faster      5.8     1762
  rust        68.24    63.83   265.3   70.4  1.50x faster      4.3      847
  cpp         70.41    64.15   165.4   37.8  1.46x faster      4.8       26
  cp3         102.5    99.20   345.0   67.6      baseline      6.5      824
  java        156.2    146.6   287.1   24.6  1.52x slower     70.9        1
  js          258.3    221.6   272.0    7.5  2.52x slower     39.2        -
  python      685.2    664.0   720.1    3.0  6.69x slower     11.1        -
    ✓  output verified: 7/7 match oracle '37425343'

gate: BIG WARN (fix this): word-frequency: cp3 102 ms is 1.46x cpp (70 ms), tripwire 1.20x
gate: BIG WARN (fix this): word-frequency: cp3 102 ms is 1.50x rust (68 ms), tripwire 1.20x
gate: BIG WARN (fix this): word-frequency: cp3 102 ms is 1.95x go (53 ms), tripwire 1.00x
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
_Updated 2026-12-10T09:21:28 by `python benchmarks/runner/run_benchmark.py --only sse-stream-parser,json-stream-incremental,http-client-concurrent,prompt-context-builder,tokenizer-bpe,json-schema-validation,tool-dispatch,context-deduplication,embedding-cosine-search,binary-serialization,async-task-density,async-task-churn,state-hibernate-resume,actor-mailbox,actor-ping-pong,actor-broadcast,recursive-task-spawn,dag-scheduler,worker-transfer,durable-checkpoint,subprocess-streaming,runtime-soak,promise-chain,async-frame-capture,refcount-churn,cyclic-object-graph,zero-copy-buffer-slice,bounded-async-queue,async-cancellation,timer-density --reps 1`._

```text
  * context-deduplication  expected = 40
696265 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms  CV%        vs cp3  RSS MiB  bin KiB
  -----------------------------------------------------------------------
  goose       236.4    236.4   236.4    -  2.15x faster      7.4       58
  cpp         313.4    313.4   313.4    -  1.62x faster    259.2       24
  go          417.5    417.5   417.5    -  1.22x faster      9.2     1752
  js          433.3    433.3   433.3    -  1.17x faster     50.5        -
  java        442.1    442.1   442.1    -  1.15x faster     41.0        2
  rust        505.3    505.3   505.3    -  1.01x faster    257.9      840
  cp3         508.2    508.2   508.2    -      baseline    289.9      548
  python      556.0    556.0   556.0    -  1.09x slower     14.1        -
    +  output verified: 8/8 match oracle '40\n696265'

gate: BIG WARN (fix this): context-deduplication: cp3 508 ms is 1.62x cpp (313 ms), tripwire 1.20x
gate: BIG WARN (fix this): context-deduplication: cp3 508 ms is 1.22x go (417 ms), tripwire 1.00x
gate: BIG WARN (fix this): context-deduplication: cp3 508 ms is 1.17x js (433 ms), tripwire 1.00x
gate: BIG WARN (fix this): context-deduplication: cp3 508 ms is 1.15x java (442 ms), tripwire 1.00x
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
_Updated 2026-12-10T09:43:34 by `python benchmarks/runner/run_benchmark.py --only sse-stream-parser,json-stream-incremental,http-client-concurrent,prompt-context-builder,tokenizer-bpe,json-schema-validation,tool-dispatch,context-deduplication,embedding-cosine-search,binary-serialization,async-task-density,async-task-churn,state-hibernate-resume,actor-mailbox,actor-ping-pong,actor-broadcast,recursive-task-spawn,dag-scheduler,worker-transfer,durable-checkpoint,subprocess-streaming,runtime-soak,promise-chain,async-frame-capture,refcount-churn,cyclic-object-graph,zero-copy-buffer-slice,bounded-async-queue,async-cancellation,timer-density --reps 1`._

```text
  * refcount-churn  expected = 772673190 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms   p95 ms  CV%         vs cp3  RSS MiB  bin KiB
  -------------------------------------------------------------------------
  java        118.5    118.5    118.5    -  15.66x faster     38.1        1
  rust        176.4    176.4    176.4    -  10.53x faster      4.8      840
  js          264.4    264.4    264.4    -   7.02x faster     42.9        -
  go          286.7    286.7    286.7    -   6.48x faster      6.1     1751
  cpp         767.4    767.4    767.4    -   2.42x faster      4.8       23
  cp3        1856.3   1856.3   1856.3    -       baseline      7.2      527
  python    11669.1  11669.1  11669.1    -   6.29x slower     11.2        -
    +  output verified: 7/7 match oracle '772673190'

gate: BIG WARN (fix this): refcount-churn: cp3 1856 ms is 2.42x cpp (767 ms), tripwire 1.20x
gate: BIG WARN (fix this): refcount-churn: cp3 1856 ms is 10.53x rust (176 ms), tripwire 1.20x
gate: BIG WARN (fix this): refcount-churn: cp3 1856 ms is 6.48x go (287 ms), tripwire 1.00x
gate: BIG WARN (fix this): refcount-churn: cp3 1856 ms is 7.02x js (264 ms), tripwire 1.00x
gate: BIG WARN (fix this): refcount-churn: cp3 1856 ms is 15.66x java (119 ms), tripwire 1.00x
```
<!-- test:refcount-churn:end -->

<!-- test:runtime-soak:start -->
### runtime-soak
_Updated 2026-12-10T09:42:24 by `python benchmarks/runner/run_benchmark.py --only sse-stream-parser,json-stream-incremental,http-client-concurrent,prompt-context-builder,tokenizer-bpe,json-schema-validation,tool-dispatch,context-deduplication,embedding-cosine-search,binary-serialization,async-task-density,async-task-churn,state-hibernate-resume,actor-mailbox,actor-ping-pong,actor-broadcast,recursive-task-spawn,dag-scheduler,worker-transfer,durable-checkpoint,subprocess-streaming,runtime-soak,promise-chain,async-frame-capture,refcount-churn,cyclic-object-graph,zero-copy-buffer-slice,bounded-async-queue,async-cancellation,timer-density --reps 1`._

```text
  * runtime-soak  expected = 417395
1 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms  CV%        vs cp3  RSS MiB  bin KiB
  -----------------------------------------------------------------------
  cpp         142.7    142.7   142.7    -  4.73x faster      5.2       30
  goose       190.0    190.0   190.0    -  3.55x faster      4.6       58
  js          291.0    291.0   291.0    -  2.32x faster     44.8        -
  rust        294.7    294.7   294.7    -  2.29x faster      4.9      846
  go          371.9    371.9   371.9    -  1.81x faster      7.1     1922
  java        535.1    535.1   535.1    -  1.26x faster     43.3        3
  cp3         674.5    674.5   674.5    -      baseline     10.9     1715
  python     1968.8   1968.8  1968.8    -  2.92x slower     23.6        -
    +  output verified: 8/8 match oracle '417395\n1'

gate: BIG WARN (fix this): runtime-soak: cp3 674 ms is 4.73x cpp (143 ms), tripwire 1.20x
gate: BIG WARN (fix this): runtime-soak: cp3 674 ms is 2.29x rust (295 ms), tripwire 1.20x
gate: BIG WARN (fix this): runtime-soak: cp3 674 ms is 1.81x go (372 ms), tripwire 1.00x
gate: BIG WARN (fix this): runtime-soak: cp3 674 ms is 2.32x js (291 ms), tripwire 1.00x
gate: BIG WARN (fix this): runtime-soak: cp3 674 ms is 1.26x java (535 ms), tripwire 1.00x
```
<!-- test:runtime-soak:end -->

<!-- test:zero-copy-buffer-slice:start -->
### zero-copy-buffer-slice
_Updated 2026-12-10T09:44:40 by `python benchmarks/runner/run_benchmark.py --only sse-stream-parser,json-stream-incremental,http-client-concurrent,prompt-context-builder,tokenizer-bpe,json-schema-validation,tool-dispatch,context-deduplication,embedding-cosine-search,binary-serialization,async-task-density,async-task-churn,state-hibernate-resume,actor-mailbox,actor-ping-pong,actor-broadcast,recursive-task-spawn,dag-scheduler,worker-transfer,durable-checkpoint,subprocess-streaming,runtime-soak,promise-chain,async-frame-capture,refcount-churn,cyclic-object-graph,zero-copy-buffer-slice,bounded-async-queue,async-cancellation,timer-density --reps 1`._

```text
  * zero-copy-buffer-slice  expected = 5000000
184935811 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms  CV%        vs cp3  RSS MiB  bin KiB
  -----------------------------------------------------------------------
  cpp         181.9    181.9   181.9    -  7.21x faster     12.7       20
  goose       197.2    197.2   197.2    -  6.66x faster     12.3       57
  rust        215.0    215.0   215.0    -  6.10x faster     12.8      839
  go          359.4    359.4   359.4    -  3.65x faster     15.1     1750
  java        432.0    432.0   432.0    -  3.04x faster     54.2        1
  js          960.2    960.2   960.2    -  1.37x faster     51.0        -
  cp3        1312.6   1312.6  1312.6    -      baseline     22.9      538
  python     5561.2   5561.2  5561.2    -  4.24x slower     18.9        -
    +  output verified: 8/8 match oracle '5000000\n184935811'

gate: BIG WARN (fix this): zero-copy-buffer-slice: cp3 1313 ms is 7.21x cpp (182 ms), tripwire 1.20x
gate: BIG WARN (fix this): zero-copy-buffer-slice: cp3 1313 ms is 6.10x rust (215 ms), tripwire 1.20x
gate: BIG WARN (fix this): zero-copy-buffer-slice: cp3 1313 ms is 3.65x go (359 ms), tripwire 1.00x
gate: BIG WARN (fix this): zero-copy-buffer-slice: cp3 1313 ms is 1.37x js (960 ms), tripwire 1.00x
gate: BIG WARN (fix this): zero-copy-buffer-slice: cp3 1313 ms is 3.04x java (432 ms), tripwire 1.00x
```
<!-- test:zero-copy-buffer-slice:end -->

<!-- test:binary-serialization:start -->
### binary-serialization
_Updated 2026-12-10T09:22:49 by `python benchmarks/runner/run_benchmark.py --only sse-stream-parser,json-stream-incremental,http-client-concurrent,prompt-context-builder,tokenizer-bpe,json-schema-validation,tool-dispatch,context-deduplication,embedding-cosine-search,binary-serialization,async-task-density,async-task-churn,state-hibernate-resume,actor-mailbox,actor-ping-pong,actor-broadcast,recursive-task-spawn,dag-scheduler,worker-transfer,durable-checkpoint,subprocess-streaming,runtime-soak,promise-chain,async-frame-capture,refcount-churn,cyclic-object-graph,zero-copy-buffer-slice,bounded-async-queue,async-cancellation,timer-density --reps 1`._

```text
  * binary-serialization  expected = 2762230
199959979
555859615
305707 | cross-language checksum | median/best/p95 ms; CV = va..
  lang    median ms  best ms  p95 ms  CV%        vs cp3  RSS MiB  bin KiB
  -----------------------------------------------------------------------
  cpp         105.0    105.0   105.0    -  7.09x faster     20.8       27
  rust        193.4    193.4   193.4    -  3.85x faster     22.3      846
  go          271.6    271.6   271.6    -  2.74x faster     24.6     1768
  goose       316.1    316.1   316.1    -  2.35x faster     11.3       60
  js          534.7    534.7   534.7    -  1.39x faster    258.1        -
  python      611.7    611.7   611.7    -  1.22x faster     45.5        -
  java        730.2    730.2   730.2    -  1.02x faster     74.9        4
  cp3         744.2    744.2   744.2    -      baseline     30.0      586
    +  output verified: 8/8 match oracle '2762230\n199959979\n555859615\n305707'

gate: BIG WARN (fix this): binary-serialization: cp3 744 ms is 7.09x cpp (105 ms), tripwire 1.20x
gate: BIG WARN (fix this): binary-serialization: cp3 744 ms is 3.85x rust (193 ms), tripwire 1.20x
gate: BIG WARN (fix this): binary-serialization: cp3 744 ms is 2.74x go (272 ms), tripwire 1.00x
gate: BIG WARN (fix this): binary-serialization: cp3 744 ms is 1.39x js (535 ms), tripwire 1.00x
gate: BIG WARN (fix this): binary-serialization: cp3 744 ms is 1.22x python (612 ms), tripwire 1.00x
gate: BIG WARN (fix this): binary-serialization: cp3 744 ms is 1.02x java (730 ms), tripwire 1.00x
```
<!-- test:binary-serialization:end -->

<!-- test:calc:start -->
### calc
_Updated 2026-12-03T23:51:11 by `python benchmarks/runner/run_benchmark.py --reps 10 --seconds 10`._

```text
  ◆ calc  expected = 3750
1250
580458 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%        vs cp3  RSS MiB  bin KiB
  ─────────────────────────────────────────────────────────────────────────
  goose       11.74    10.90   103.5  138.7  1.19x faster      3.1       61
  cpp         12.35    11.53   103.3  133.0  1.13x faster      4.7       63
  rust        12.77     8.90   218.0  198.8  1.09x faster      4.8      843
  cp3         13.98    12.67   224.9  155.5      baseline      6.3      522
  go          15.42    11.60   332.5  213.6  1.10x slower      4.3     1754
  python      78.74    76.70   115.9   15.2  5.63x slower     11.6        -
  js          85.41    73.76   104.4   11.9  6.11x slower     44.4        -
  java        101.7    93.63   143.3   16.0  7.28x slower     41.8        2
    ✓  output verified: 8/8 match oracle '3750\n1250\n580458'

gate: WARN calc: cp3 14 ms is 1.13x cpp (12 ms), watch 1.05x
gate: WARN calc: cp3 14 ms is 1.09x rust (13 ms), watch 1.05x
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
_Updated 2026-12-10T09:40:09 by `python benchmarks/runner/run_benchmark.py --only sse-stream-parser,json-stream-incremental,http-client-concurrent,prompt-context-builder,tokenizer-bpe,json-schema-validation,tool-dispatch,context-deduplication,embedding-cosine-search,binary-serialization,async-task-density,async-task-churn,state-hibernate-resume,actor-mailbox,actor-ping-pong,actor-broadcast,recursive-task-spawn,dag-scheduler,worker-transfer,durable-checkpoint,subprocess-streaming,runtime-soak,promise-chain,async-frame-capture,refcount-churn,cyclic-object-graph,zero-copy-buffer-slice,bounded-async-queue,async-cancellation,timer-density --reps 1`._

```text
  * durable-checkpoint  expected = 20000
993378 | kill-and-recover checkpoint: 10000 fsync commits, hard-kill, recover to 20000..
  lang    median ms  best ms   p95 ms  CV%  vs cp3  RSS MiB  bin KiB
  ------------------------------------------------------------------
  goose      6720.6   6720.6   6720.6    -       -        -       59
  rust       7949.0   7949.0   7949.0    -       -        -      849
  cpp        8081.8   8081.8   8081.8    -       -        -       42
  js         8744.1   8744.1   8744.1    -       -        -        -
  python    10369.5  10369.5  10369.5    -       -        -        -
  java      10507.9  10507.9  10507.9    -       -        -        5
  go        17036.4  17036.4  17036.4    -       -        -     1915
  cp3             -        -        -    -       -        -     1682
    x cp3  run failed: write child never printed 'READY 10000': failed
    +  output verified: 7/7 match oracle '20000\n993378'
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

<!-- test:json-parse-large:start -->
### json-parse-large
_Updated 2026-12-03T23:48:09 by `python benchmarks/runner/run_benchmark.py --reps 10 --seconds 10`._

```text
  ◆ json-parse-large  expected = 613781 | 204,472-byte JSON record, 20 parse rounds | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms   CV%        vs cp3  RSS MiB  bin KiB
  ────────────────────────────────────────────────────────────────────────
  cp3         57.53    48.85   306.8  97.4      baseline     14.0      880
  js          84.59    83.00   91.30   2.9  1.47x slower     52.1        -
  go          121.8    118.9   552.7  81.5  2.12x slower     17.0     2154
  python      130.4    125.1   167.9  10.8  2.27x slower     16.8        -
  java        180.3    168.1   223.0   9.6  3.13x slower    132.0        3
    ✓  output verified: 5/5 match oracle '613781'
```
<!-- test:json-parse-large:end -->

<!-- test:json-roundtrip:start -->
### json-roundtrip
_Updated 2026-12-03T23:43:49 by `python benchmarks/runner/run_benchmark.py --reps 10 --seconds 10`._

```text
  ◆ json-roundtrip  expected = 664346 | 20,000 parse+stringify round trips of one 310-byte record | median/best/p95 ms; CV = var…
  lang    median ms  best ms  p95 ms   CV%        vs cp3  RSS MiB  bin KiB
  ────────────────────────────────────────────────────────────────────────
  cp3         78.38    75.50   345.6  77.4      baseline      6.3      902
  js          105.9    101.9   125.3   7.0  1.35x slower     40.8        -
  go          145.7    140.0   515.7  64.3  1.86x slower     13.1     2154
  java        226.7    205.2   270.4   8.2  2.89x slower    155.7        4
  python      276.5    273.6   311.8   4.5  3.53x slower     12.7        -
    ✓  output verified: 5/5 match oracle '664346'
```
<!-- test:json-roundtrip:end -->

<!-- test:json-schema-validation:start -->
### json-schema-validation
_Updated 2026-12-10T09:20:10 by `python benchmarks/runner/run_benchmark.py --only sse-stream-parser,json-stream-incremental,http-client-concurrent,prompt-context-builder,tokenizer-bpe,json-schema-validation,tool-dispatch,context-deduplication,embedding-cosine-search,binary-serialization,async-task-density,async-task-churn,state-hibernate-resume,actor-mailbox,actor-ping-pong,actor-broadcast,recursive-task-spawn,dag-scheduler,worker-transfer,durable-checkpoint,subprocess-streaming,runtime-soak,promise-chain,async-frame-capture,refcount-churn,cyclic-object-graph,zero-copy-buffer-slice,bounded-async-queue,async-cancellation,timer-density --reps 1`._

```text
  * json-schema-validation  expected = 35232,937,923,994,966,948 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms  CV%  vs cp3  RSS MiB  bin KiB
  -----------------------------------------------------------------
  goose       434.1    434.1   434.1    -       -      4.8      103
  rust        465.0    465.0   465.0    -       -      5.2      861
  cpp         570.1    570.1   570.1    -       -      4.7      107
  js          635.4    635.4   635.4    -       -     55.3        -
  python      921.7    921.7   921.7    -       -     13.0        -
  java       1138.1   1138.1  1138.1    -       -    151.4        7
  go         3341.7   3341.7  3341.7    -       -     17.5     2168
  cp3             -        -       -    -       -        -        -
    ! cp3  not runnable yet: src/index.cp3:114:3: error: CP3208: syntax error: JSON.parse requires a type argument; use
           JSON.parse<T>(x)
    +  output verified: 7/7 match oracle '35232,937,923,994,966,948'
```
<!-- test:json-schema-validation:end -->

<!-- test:json-stream-incremental:start -->
### json-stream-incremental
_Updated 2026-12-10T09:17:45 by `python benchmarks/runner/run_benchmark.py --only sse-stream-parser,json-stream-incremental,http-client-concurrent,prompt-context-builder,tokenizer-bpe,json-schema-validation,tool-dispatch,context-deduplication,embedding-cosine-search,binary-serialization,async-task-density,async-task-churn,state-hibernate-resume,actor-mailbox,actor-ping-pong,actor-broadcast,recursive-task-spawn,dag-scheduler,worker-transfer,durable-checkpoint,subprocess-streaming,runtime-soak,promise-chain,async-frame-capture,refcount-churn,cyclic-object-graph,zero-copy-buffer-slice,bounded-async-queue,async-cancellation,timer-density --reps 1`._

```text
  * json-stream-incremental  expected = 647211,120000 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms  CV%        vs cp3  RSS MiB  bin KiB
  -----------------------------------------------------------------------
  goose       102.5    102.5   102.5    -  3.61x faster     11.8       59
  cpp         119.2    119.2   119.2    -  3.10x faster     12.1       52
  rust        142.2    142.2   142.2    -  2.60x faster     12.1      842
  java        226.2    226.2   226.2    -  1.63x faster     70.1        3
  js          302.5    302.5   302.5    -  1.22x faster    150.1        -
  cp3         369.6    369.6   369.6    -      baseline     48.0      882
  go          415.7    415.7   415.7    -  1.12x slower     26.1     2154
  python     1078.8   1078.8  1078.8    -  2.92x slower     41.6        -
    +  output verified: 8/8 match oracle '647211,120000'

gate: BIG WARN (fix this): json-stream-incremental: cp3 370 ms is 3.10x cpp (119 ms), tripwire 1.20x
gate: BIG WARN (fix this): json-stream-incremental: cp3 370 ms is 2.60x rust (142 ms), tripwire 1.20x
gate: BIG WARN (fix this): json-stream-incremental: cp3 370 ms is 1.22x js (302 ms), tripwire 1.00x
gate: BIG WARN (fix this): json-stream-incremental: cp3 370 ms is 1.63x java (226 ms), tripwire 1.00x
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
_Updated 2026-12-03T23:46:40 by `python benchmarks/runner/run_benchmark.py --reps 10 --seconds 10`._

```text
  ◆ os-probe  expected = 208981 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms   CV%        vs cp3  RSS MiB  bin KiB
  ────────────────────────────────────────────────────────────────────────
  java        188.3    183.0   211.0   4.4  1.27x faster     43.4        2
  cp3         239.8    233.6   403.7  23.4      baseline      9.0      740
  cpp         241.3    238.8   313.1   9.1  1.01x slower      4.3       24
  go          495.2    489.8   901.4  23.8  2.07x slower     11.9     1758
  python      680.1    658.3   722.4   3.0  2.84x slower     14.2        -
  js         2019.4   1976.8  2107.7   2.4  8.42x slower     42.3        -
    ✓  output verified: 6/6 match oracle '208981'

gate: BIG WARN (fix this): os-probe: cp3 240 ms is 1.27x java (188 ms), tripwire 1.00x
```
<!-- test:os-probe:end -->

<!-- test:particles:start -->
### particles
_Updated 2026-12-03T23:51:25 by `python benchmarks/runner/run_benchmark.py --reps 10 --seconds 10`._

```text
  ◆ particles  expected = 5000
28315536 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%         vs cp3  RSS MiB  bin KiB
  ──────────────────────────────────────────────────────────────────────────
  rust        12.84    11.48   237.8  188.4   1.17x faster      4.6      840
  goose       13.14    10.52   103.9  129.7   1.14x faster      4.4       61
  cpp         14.78    12.19   94.10  107.2   1.01x faster      3.6       49
  cp3         14.98    14.05   232.2  152.2       baseline      5.4      562
  go          17.54    10.54   368.8  208.6   1.17x slower      6.0     1751
  js          88.49    75.50   112.2   13.5   5.91x slower     41.0        -
  java        107.3    97.40   129.5    9.8   7.17x slower     38.3        1
  python      461.9    438.4   488.4    4.1  30.84x slower     12.1        -
    ✓  output verified: 8/8 match oracle '5000\n28315536'

gate: WARN particles: cp3 15 ms is 1.17x rust (13 ms), watch 1.05x
```
<!-- test:particles:end -->

<!-- test:path-join:start -->
### path-join
_Updated 2026-12-03T23:45:44 by `python benchmarks/runner/run_benchmark.py --reps 10 --seconds 10`._

```text
  ◆ path-join  expected = 425577 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%        vs cp3  RSS MiB  bin KiB
  ─────────────────────────────────────────────────────────────────────────
  go          74.81    70.85   442.0  103.6  1.90x faster     12.1     1768
  cp3         142.4    141.3   371.5   44.0      baseline      6.1      562
  rust        205.4    202.8   372.9   24.0  1.44x slower      4.3      841
  java        321.2    306.9   386.9    7.0  2.26x slower    149.2        1
  js          426.3    403.0   485.9    5.6  2.99x slower     42.3        -
  cpp         505.0    498.9   609.0    6.4  3.55x slower      4.5       33
  python      821.3    784.4   949.5    6.1  5.77x slower     11.2        -
    ✓  output verified: 7/7 match oracle '425577'

gate: BIG WARN (fix this): path-join: cp3 142 ms is 1.90x go (75 ms), tripwire 1.00x
```
<!-- test:path-join:end -->

<!-- test:prompt-context-builder:start -->
### prompt-context-builder
_Updated 2026-12-10T09:18:47 by `python benchmarks/runner/run_benchmark.py --only sse-stream-parser,json-stream-incremental,http-client-concurrent,prompt-context-builder,tokenizer-bpe,json-schema-validation,tool-dispatch,context-deduplication,embedding-cosine-search,binary-serialization,async-task-density,async-task-churn,state-hibernate-resume,actor-mailbox,actor-ping-pong,actor-broadcast,recursive-task-spawn,dag-scheduler,worker-transfer,durable-checkpoint,subprocess-streaming,runtime-soak,promise-chain,async-frame-capture,refcount-churn,cyclic-object-graph,zero-copy-buffer-slice,bounded-async-queue,async-cancellation,timer-density --reps 1`._

```text
  * prompt-context-builder  expected = 992524290 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms  CV%        vs cp3  RSS MiB  bin KiB
  -----------------------------------------------------------------------
  goose       428.5    428.5   428.5    -  1.99x faster      4.9       58
  cp3         854.8    854.8   854.8    -      baseline     11.2      554
  cpp        1018.8   1018.8  1018.8    -  1.19x slower      6.1       29
  java       1168.2   1168.2  1168.2    -  1.37x slower    660.8        3
  go         1198.7   1198.7  1198.7    -  1.40x slower     20.9     1770
  js         1223.6   1223.6  1223.6    -  1.43x slower    122.9        -
  python     1479.5   1479.5  1479.5    -  1.73x slower     14.0        -
  rust       1907.5   1907.5  1907.5    -  2.23x slower      6.8      846
    +  output verified: 8/8 match oracle '992524290'
```
<!-- test:prompt-context-builder:end -->

<!-- test:respond:start -->
### respond
_Updated 2026-12-03T23:52:44 by `python benchmarks/runner/run_benchmark.py --reps 10 --seconds 10`._

```text
  ◆ respond  expected = 578079
3348416444655930007 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%         vs cp3  RSS MiB  bin KiB
  ──────────────────────────────────────────────────────────────────────────
  goose       13.22    12.06   95.57  118.5   7.23x faster      4.4       60
  cpp         14.36    12.02   94.02  113.5   6.66x faster      5.9       53
  go          17.38    12.84   356.7  200.9   5.50x faster     10.3     1756
  rust        17.58    12.96   242.1  179.1   5.44x faster      5.9      842
  java        94.27    90.78   109.7    8.1   1.01x faster     43.8        2
  cp3         95.58    86.45   306.9   61.9       baseline      8.8      546
  js          130.1    120.3   166.1   10.9   1.36x slower     60.1        -
  python     1060.1   1006.7  2093.7   36.8  11.09x slower     13.5        -
    ✓  output verified: 8/8 match oracle '578079\n3348416444655930007'

gate: BIG WARN (fix this): respond: cp3 96 ms is 6.66x cpp (14 ms), tripwire 1.20x
gate: BIG WARN (fix this): respond: cp3 96 ms is 5.44x rust (18 ms), tripwire 1.20x
gate: BIG WARN (fix this): respond: cp3 96 ms is 5.50x go (17 ms), tripwire 1.00x
gate: BIG WARN (fix this): respond: cp3 96 ms is 1.01x java (94 ms), tripwire 1.00x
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
_Updated 2026-12-10T09:17:23 by `python benchmarks/runner/run_benchmark.py --only sse-stream-parser,json-stream-incremental,http-client-concurrent,prompt-context-builder,tokenizer-bpe,json-schema-validation,tool-dispatch,context-deduplication,embedding-cosine-search,binary-serialization,async-task-density,async-task-churn,state-hibernate-resume,actor-mailbox,actor-ping-pong,actor-broadcast,recursive-task-spawn,dag-scheduler,worker-transfer,durable-checkpoint,subprocess-streaming,runtime-soak,promise-chain,async-frame-capture,refcount-churn,cyclic-object-graph,zero-copy-buffer-slice,bounded-async-queue,async-cancellation,timer-density --reps 1`._

```text
  * sse-stream-parser  expected = 300000
150657 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms  CV%        vs cp3  RSS MiB  bin KiB
  -----------------------------------------------------------------------
  goose       193.2    193.2   193.2    -  4.67x faster     20.5       60
  rust        209.2    209.2   209.2    -  4.31x faster     20.8      844
  java        250.8    250.8   250.8    -  3.60x faster    109.3        2
  cpp         258.5    258.5   258.5    -  3.49x faster     20.8       29
  go          578.3    578.3   578.3    -  1.56x faster     49.3     2160
  cp3         901.7    901.7   901.7    -      baseline     78.3      876
  python     1040.7   1040.7  1040.7    -  1.15x slower     61.7        -
  js         1139.4   1139.4  1139.4    -  1.26x slower    292.1        -
    +  output verified: 8/8 match oracle '300000\n150657'

gate: BIG WARN (fix this): sse-stream-parser: cp3 902 ms is 3.49x cpp (259 ms), tripwire 1.20x
gate: BIG WARN (fix this): sse-stream-parser: cp3 902 ms is 4.31x rust (209 ms), tripwire 1.20x
gate: BIG WARN (fix this): sse-stream-parser: cp3 902 ms is 1.56x go (578 ms), tripwire 1.00x
gate: BIG WARN (fix this): sse-stream-parser: cp3 902 ms is 3.60x java (251 ms), tripwire 1.00x
```
<!-- test:sse-stream-parser:end -->

<!-- test:state-hibernate-resume:start -->
### state-hibernate-resume
_Updated 2026-12-10T09:32:23 by `python benchmarks/runner/run_benchmark.py --only sse-stream-parser,json-stream-incremental,http-client-concurrent,prompt-context-builder,tokenizer-bpe,json-schema-validation,tool-dispatch,context-deduplication,embedding-cosine-search,binary-serialization,async-task-density,async-task-churn,state-hibernate-resume,actor-mailbox,actor-ping-pong,actor-broadcast,recursive-task-spawn,dag-scheduler,worker-transfer,durable-checkpoint,subprocess-streaming,runtime-soak,promise-chain,async-frame-capture,refcount-churn,cyclic-object-graph,zero-copy-buffer-slice,bounded-async-queue,async-cancellation,timer-density --reps 1`._

```text
  * state-hibernate-resume  expected = 91568022 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms  CV%        vs cp3  RSS MiB  bin KiB
  -----------------------------------------------------------------------
  goose       160.3    160.3   160.3    -  6.02x faster     34.7       60
  cpp         352.4    352.4   352.4    -  2.74x faster     35.5       41
  java        385.6    385.6   385.6    -  2.50x faster    154.4        4
  rust        396.6    396.6   396.6    -  2.43x faster     34.7      849
  js          420.6    420.6   420.6    -  2.30x faster    189.2        -
  cp3         965.4    965.4   965.4    -      baseline    125.7     1740
  go         1047.8   1047.8  1047.8    -  1.09x slower     67.6     2322
  python     2156.1   2156.1  2156.1    -  2.23x slower     70.3        -
    +  output verified: 8/8 match oracle '91568022'

gate: BIG WARN (fix this): state-hibernate-resume: cp3 965 ms is 2.74x cpp (352 ms), tripwire 1.20x
gate: BIG WARN (fix this): state-hibernate-resume: cp3 965 ms is 2.43x rust (397 ms), tripwire 1.20x
gate: BIG WARN (fix this): state-hibernate-resume: cp3 965 ms is 2.30x js (421 ms), tripwire 1.00x
gate: BIG WARN (fix this): state-hibernate-resume: cp3 965 ms is 2.50x java (386 ms), tripwire 1.00x
```
<!-- test:state-hibernate-resume:end -->

<!-- test:subprocess-streaming:start -->
### subprocess-streaming
_Updated 2026-12-10T09:41:32 by `python benchmarks/runner/run_benchmark.py --only sse-stream-parser,json-stream-incremental,http-client-concurrent,prompt-context-builder,tokenizer-bpe,json-schema-validation,tool-dispatch,context-deduplication,embedding-cosine-search,binary-serialization,async-task-density,async-task-churn,state-hibernate-resume,actor-mailbox,actor-ping-pong,actor-broadcast,recursive-task-spawn,dag-scheduler,worker-transfer,durable-checkpoint,subprocess-streaming,runtime-soak,promise-chain,async-frame-capture,refcount-churn,cyclic-object-graph,zero-copy-buffer-slice,bounded-async-queue,async-cancellation,timer-density --reps 1`._

```text
  * subprocess-streaming  expected = stdout_bytes=331 stderr_bytes=331 byte_fold=41634 exit3_count=48 killed_nonzero=1 | cross-..
  lang    median ms  best ms   p95 ms  CV%        vs cp3  RSS MiB  bin KiB
  ------------------------------------------------------------------------
  js         1680.1   1680.1   1680.1    -  2.35x faster     45.7        -
  cpp        1864.2   1864.2   1864.2    -  2.11x faster      5.6       28
  rust       2552.8   2552.8   2552.8    -  1.54x faster      6.2      861
  java       2807.4   2807.4   2807.4    -  1.40x faster     47.8        4
  python     2922.8   2922.8   2922.8    -  1.35x faster     14.3        -
  cp3        3940.1   3940.1   3940.1    -      baseline     14.5     1603
  go        18664.6  18664.6  18664.6    -  4.74x slower     14.1     2140
    +  output verified: 7/7 match oracle 'stdout_bytes=331 stderr_bytes=331 byte_fold=41634 exit3_count=48 killed_nonzero=1'

gate: BIG WARN (fix this): subprocess-streaming: cp3 3940 ms is 2.11x cpp (1864 ms), tripwire 1.20x
gate: BIG WARN (fix this): subprocess-streaming: cp3 3940 ms is 1.54x rust (2553 ms), tripwire 1.20x
gate: BIG WARN (fix this): subprocess-streaming: cp3 3940 ms is 2.35x js (1680 ms), tripwire 1.00x
gate: BIG WARN (fix this): subprocess-streaming: cp3 3940 ms is 1.35x python (2923 ms), tripwire 1.00x
gate: BIG WARN (fix this): subprocess-streaming: cp3 3940 ms is 1.40x java (2807 ms), tripwire 1.00x
```
<!-- test:subprocess-streaming:end -->
<!-- latest-by-test:end -->

## Latest full run

<!-- latest-full-run:start -->
_Generated by `python benchmarks/runner/run_suite.py --reps 10 --seconds 10` on 2026-12-03T23:54:07._

```text
BENCHMARK SUITE  2026-12-03T23:16:15 · 10 runs/test
  machine  Intel64 Family 6 Model 154 Stepping 3, Genui… · 20 logical CPUs
  os      Windows-11-10.0.26300-SP0 · Python 3.14.5
  ✓g++ g++ (MinGW-W64 x86_64-ucrt-… | ✓rustc rustc 1.95.0 (59807616e 202… | ✓cargo cargo 1.95.0 (f2d3ce0bd 202…
  ✓go go version go1.26.4 windows… | ✓node v24.15.0 | ✓python Python 3.14.5
  ✓java openjdk version "21.0.11" 2… | ✓javac javac 21.0.11 | ✓cmake cmake version 4.3.2
  ✓cp3c cp3c 0.3.0 | ✓dotnet 8.0.427 | ✓goose usage: goose <command> file…
  method  median headline; best/p95/CV retained; HTTP uses keep-alive

  ◆ health-server  median boot/req/s; pooled latency p50/p95; CV = run-to-run variation %
  lang        ok/run  boot ms  p50 ms  p95 ms   req/s  RPS CV%  errors        vs cp3  RSS MiB  bin KiB
  ────────────────────────────────────────────────────────────────────────────────────────────────────
  rust           1/1    518.9    0.15    0.21  20,038        -       0  1.68x faster      8.4     2154
  go             1/1    515.6    0.10    0.13  17,401        -       0  1.46x faster     69.6    15630
  cpp            1/1    531.8    0.22    0.29  16,478        -       0  1.38x faster      5.9       65
  js             1/1   2072.6    0.19    0.27  13,566        -       0  1.14x faster     63.4        -
  cp3            1/1    510.0    0.17    0.26  11,927        -       0      baseline     17.3     7611
  dotnet         1/1    550.4    0.16    0.25  11,756        -       0  1.01x slower    323.4        8
  java           1/1   2120.6    0.68    1.13  10,397        -       0  1.15x slower    273.6    19584
  js-fastify     1/1   1560.7    0.22    0.33   7,707        -       0  1.55x slower     68.3        -
  python         1/1    514.7    0.15    0.24   6,829        -       0  1.75x slower     23.9        -

  ◆ health-server-multi  median boot/req/s; pooled latency p50/p95; CV = run-to-run variation %
  lang        ok/run  boot ms  p50 ms  p95 ms   req/s  RPS CV%  errors        vs cp3  RSS MiB  bin KiB
  ────────────────────────────────────────────────────────────────────────────────────────────────────
  cp3            1/1    520.6    0.16    0.32  69,962        -       0      baseline     30.7     7612
  cpp            1/1    520.1    0.13    0.15  69,646        -      12  1.00x slower      6.0       66
  rust           1/1    508.5    0.14    0.19  59,953        -       0  1.17x slower     10.0     2154
  go             1/1    514.2    0.14    0.19  53,039        -       0  1.32x slower     72.0    15630
  python         1/1    510.9    0.20    0.30  39,846        -       0  1.76x slower     22.4        -
  js-fastify     1/1   1552.9    0.32    0.40  37,153        -       0  1.88x slower     54.5        -
  dotnet         1/1    544.4    0.23    0.32  34,020        -       0  2.06x slower    363.5        9
  js             1/1   1545.9    0.31    0.41  30,963        -       0  2.26x slower     50.9        -
  java           1/1   2171.8    0.56    0.87  28,846        -       0  2.43x slower    381.6    19584
  · omit  compute-single: goose: goose entry not authored for this task yet

  ◆ compute-single  expected = 131434424 (total Collatz steps for 1..1,000,000) | median/best/p95 ms; CV = variation %
  lang    median ms  best ms   p95 ms   CV%         vs cp3  RSS MiB  bin KiB
  ──────────────────────────────────────────────────────────────────────────
  cp3         600.9    581.0    716.6   7.0       baseline      6.3      520
  java        918.1    910.6    981.0   2.3   1.53x slower     39.1        1
  js         1063.7   1053.5   1157.9   4.0   1.77x slower     38.5        -
  cpp        1167.9   1122.1   1266.5   4.0   1.94x slower      4.2       19
  rust       1328.1   1295.2   1427.6   3.6   2.21x slower      5.9      838
  go         8311.4   7719.6  11173.1  14.0  13.83x slower      7.5     1754
  python    21620.4  19600.4  22359.1   4.7  35.98x slower     11.0        -
    ✓  output verified: 7/7 match oracle '131434424'
  · omit  compute-single-int: goose: goose entry not authored for this task yet

  ◆ compute-single-int  expected = 131434424 (total Collatz steps for 1..1,000,000) | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms   CV%         vs cp3  RSS MiB  bin KiB
  ─────────────────────────────────────────────────────────────────────────
  rust        132.3    125.4   197.4  15.4   2.57x faster      4.6      839
  cpp         184.2    176.2   212.1   6.2   1.84x faster      4.2       22
  go          188.1    186.5   306.5  18.5   1.81x faster      5.7     1750
  java        255.5    250.6   287.9   4.5   1.33x faster     39.0        1
  cp3         339.7    321.7   404.6   7.0       baseline      6.0      512
  js         1061.0   1043.7  1140.6   3.5   3.12x slower     38.6        -
  python     6283.6   6242.5  6366.7   0.6  18.50x slower     11.0        -
    ✓  output verified: 7/7 match oracle '131434424'
  · omit  compute-multi: goose: goose entry not authored for this task yet

  ◆ compute-multi  expected = 131434424 (same total split across all cores) | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms   CV%         vs cp3  RSS MiB  bin KiB
  ─────────────────────────────────────────────────────────────────────────
  rust        19.57    17.03   98.22  90.1   1.63x faster      4.7      849
  go          27.53    24.93   140.8  89.6   1.16x faster      6.9     1759
  cpp         31.20    27.66   66.50  33.2   1.02x faster      5.1       24
  cp3         31.93    31.05   128.1  74.3       baseline      7.6      816
  java        102.5    96.76   126.2  10.2   3.21x slower     40.3        1
  js          272.9    256.2   325.4   7.6   8.55x slower    282.4        -
  python     1260.1   1232.0  1341.9   2.6  39.46x slower     19.8        -
    ✓  output verified: 7/7 match oracle '131434424'
  · omit  hello-world: goose: goose entry not authored for this task yet

  ◆ hello-world  expected = Hello, world! | spawn -> exit wall time; 10 runs | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%        vs cp3  RSS MiB  bin KiB
  ─────────────────────────────────────────────────────────────────────────
  rust         6.83     6.55   83.55  167.6  1.32x faster      4.7      839
  go           7.68     7.42   136.0  191.2  1.17x faster      2.1     1750
  cp3          9.02     8.53   91.48  134.8      baseline      6.3      508
  cpp          9.29     8.72   40.34   78.6  1.03x slower      3.8       22
  python      28.15    26.35   45.79   19.3  3.12x slower     10.9        -
  js          49.66    47.56   59.62    6.7  5.51x slower     35.3        -
  java        59.08    56.27   79.66   11.7  6.55x slower     39.1        0
    ✓  output verified: 7/7 match oracle 'Hello, world!'
  · omit  dev-reload: goose: goose entry not authored for this task yet

  ◆ dev-reload  expected = Hello, world! | one edit -> build -> rerun cycle; median/best/p95 across 10 alternating edits | media…
  lang    median ms  best ms  p95 ms   CV%         vs cp3  RSS MiB  bin KiB
  ─────────────────────────────────────────────────────────────────────────
  python      29.29    26.95   50.32  22.3  94.10x faster        -        -
  js          47.71    45.44   54.99   7.2  57.76x faster        -        -
  rust        360.8    313.4   399.0   6.2   7.64x faster        -        -
  java        446.0    436.1   472.8   2.9   6.18x faster        -        -
  cpp         528.4    504.7   627.4   7.2   5.21x faster        -        -
  go          788.9    747.7   981.2   8.6   3.49x faster        -        -
  cp3        2755.7   2563.0  4837.4  22.2       baseline        -        -
    ✗  cpp output 'Hi, world!'; expected 'Hello, world!'
    ✗  rust output 'Hi, world!'; expected 'Hello, world!'
    ✗  go output 'Hi, world!'; expected 'Hello, world!'
    ✗  js output 'Hi, world!'; expected 'Hello, world!'
    ✗  python output 'Hi, world!'; expected 'Hello, world!'
    ✗  java output 'Hi, world!'; expected 'Hello, world!'
    ✗  cp3 output 'Hi, world!'; expected 'Hello, world!'
  · omit  giant-repo-dev-reload: goose: goose entry not authored for this task yet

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
  · omit  string-churn: goose: goose entry not authored for this task yet

  ◆ string-churn  expected = 852167 | scale: default (50000 iterations) | median/best/p95 ms; CV = variation %
  lang    median ms  best ms    p95 ms    CV%         vs cp3  RSS MiB  bin KiB
  ────────────────────────────────────────────────────────────────────────────
  cp3         260.6    255.2     428.6   21.8       baseline      6.6      546
  rust        365.4    359.1     572.8   17.0   1.40x slower      4.6      842
  cpp        1678.1   1653.4    1851.5    3.3   6.44x slower      4.6       26
  python     1993.8   1942.1    2592.0   10.6   7.65x slower     11.2        -
  js         2516.2   2507.5    2569.1    0.8   9.65x slower     46.5        -
  java       2690.8   2550.4  221291.0  281.3  10.32x slower    806.1        2
  go         3372.1   3225.1    3931.5    5.7  12.94x slower     81.6     1765
    ✓  output verified: 7/7 match oracle '852167'
  · omit  sha256-churn: cpp: no SHA-256 in the C++ standard library; vendoring a hash implementation compares dependencies
  · omit  sha256-churn: rust: no SHA-256 in Rust std without a crate; adding sha2 compares dependencies
  · omit  sha256-churn: goose: goose entry not authored for this task yet

  ◆ sha256-churn  expected = 218229 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%        vs cp3  RSS MiB  bin KiB
  ─────────────────────────────────────────────────────────────────────────
  cp3         25.96    21.57   272.6  140.1      baseline      6.4      779
  go          58.43    56.56   373.8  109.7  2.25x slower      5.9     1922
  python      141.1    134.8   252.7   23.3  5.43x slower     13.4        -
  js          153.0    138.9   267.7   25.4  5.89x slower     42.0        -
  java        173.9    167.8   189.3    4.4  6.70x slower     50.1        1
    ✓  output verified: 5/5 match oracle '218229'
  · omit  buffer-copy: goose: goose entry not authored for this task yet

  ◆ buffer-copy  expected = 688024 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%        vs cp3  RSS MiB  bin KiB
  ─────────────────────────────────────────────────────────────────────────
  rust        20.97    18.99   224.5  153.2  1.46x faster      4.5      841
  cp3         30.54    26.79   217.7  116.0      baseline      6.4      520
  go          67.17    54.22   603.8  145.3  2.20x slower     59.9     1752
  python      96.69    69.65   157.6   28.7  3.17x slower     11.7        -
  cpp         102.6    23.18   175.1   55.9  3.36x slower      4.5       24
  java        163.2    150.7   172.2    4.3  5.34x slower    264.5        1
  js          266.6    240.1   340.7   11.6  8.73x slower    115.8        -
    ✓  output verified: 7/7 match oracle '688024'
  · omit  typed-array-sum: goose: goose entry not authored for this task yet

  ◆ typed-array-sum  expected = 135618465 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%         vs cp3  RSS MiB  bin KiB
  ──────────────────────────────────────────────────────────────────────────
  cpp         28.94    27.43   97.58   59.8   1.43x faster     12.9       24
  rust        37.63    32.89   292.0  126.5   1.10x faster     12.9      843
  cp3         41.41    39.41   247.0   97.2       baseline     14.8      562
  go          57.73    37.72   484.5  123.2   1.39x slower     15.6     1750
  js          101.6    94.31   125.2    9.1   2.45x slower     49.0        -
  java        163.1    106.6   199.7   24.5   3.94x slower     48.5        1
  python     1492.0   1446.6  1698.3    5.9  36.03x slower     20.2        -
    ✓  output verified: 7/7 match oracle '135618465'
  · omit  math-kernel: goose: goose entry not authored for this task yet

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
  · omit  word-frequency: goose: goose entry not authored for this task yet

  ◆ word-frequency  expected = 37425343 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%        vs cp3  RSS MiB  bin KiB
  ─────────────────────────────────────────────────────────────────────────
  go          52.57    45.69   390.6  125.6  1.95x faster      5.8     1762
  rust        68.24    63.83   265.3   70.4  1.50x faster      4.3      847
  cpp         70.41    64.15   165.4   37.8  1.46x faster      4.8       26
  cp3         102.5    99.20   345.0   67.6      baseline      6.5      824
  java        156.2    146.6   287.1   24.6  1.52x slower     70.9        1
  js          258.3    221.6   272.0    7.5  2.52x slower     39.2        -
  python      685.2    664.0   720.1    3.0  6.69x slower     11.1        -
    ✓  output verified: 7/7 match oracle '37425343'
  · omit  object-churn: goose: goose entry not authored for this task yet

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
  · omit  array-growth: goose: goose entry not authored for this task yet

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

  ◆ small-array-churn  expected = 13500004500000 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%         vs cp3  RSS MiB  bin KiB
  ──────────────────────────────────────────────────────────────────────────
  goose        8.20     7.79   68.19  134.1   3.06x faster      3.9       56
  go           9.53     8.92   376.1  250.9   2.63x faster      5.7     1750
  rust         9.64     8.34   239.7  215.9   2.60x faster      4.4      838
  cp3         25.09    24.50   255.1  132.3       baseline      6.3      512
  java        65.34    64.68   71.92    3.3   2.60x slower     46.1        1
  js          67.54    66.65   72.40    2.5   2.69x slower     40.7        -
  cpp         117.5    116.1   212.8   23.5   4.68x slower      4.7       20
  python      456.6    449.5   674.9   14.3  18.20x slower     11.0        -
    ✓  output verified: 8/8 match oracle '13500004500000'
  · omit  closure-capture: goose: goose entry not authored for this task yet

  ◆ closure-capture  expected = 16666688333331 998521500000 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%         vs cp3  RSS MiB  bin KiB
  ──────────────────────────────────────────────────────────────────────────
  go          19.74    18.43   394.3  197.9   2.27x faster      5.8     1752
  rust        20.21    18.34   188.5  142.5   2.22x faster      4.5      840
  cp3         44.77    39.76   110.8   48.9       baseline     82.6      526
  cpp         86.97    83.71   165.8   26.4   1.94x slower    182.4       24
  java        143.7    132.4   162.2    6.7   3.21x slower     78.7        2
  js          779.7    767.4   794.6    1.0  17.41x slower    293.3        -
  python     1481.1   1454.7  1843.5    7.7  33.08x slower     11.5        -
    ✓  output verified: 7/7 match oracle '16666688333331 998521500000'
  · omit  interface-dispatch: goose: goose entry not authored for this task yet

  ◆ interface-dispatch  expected = 37999986 66000000 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%        vs cp3  RSS MiB  bin KiB
  ─────────────────────────────────────────────────────────────────────────
  go          49.66    44.86   426.0  130.4  9.99x faster     63.7     1754
  cpp         119.0    111.3   169.6   15.8  4.17x faster    111.6       25
  rust        131.6    127.0   333.7   41.8  3.77x faster     91.2      841
  java        190.3    170.3   206.5    7.1  2.61x faster    154.6        2
  cp3         496.1    483.9   733.8   15.9      baseline    277.7      530
  js          633.8    577.2   735.2    8.9  1.28x slower    389.2        -
  python     1633.9   1536.3  1672.2    2.9  3.29x slower    236.8        -
    ✓  output verified: 7/7 match oracle '37999986 66000000'
  · omit  generics-mono: goose: goose entry not authored for this task yet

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
  · omit  json-roundtrip: cpp: no JSON in the C++ standard library; a dependency-free file would vendor a parser
  · omit  json-roundtrip: rust: no JSON in Rust std without a crate; adding serde_json compares dependencies
  · omit  json-roundtrip: goose: goose entry not authored for this task yet

  ◆ json-roundtrip  expected = 664346 | 20,000 parse+stringify round trips of one 310-byte record | median/best/p95 ms; CV = var…
  lang    median ms  best ms  p95 ms   CV%        vs cp3  RSS MiB  bin KiB
  ────────────────────────────────────────────────────────────────────────
  cp3         78.38    75.50   345.6  77.4      baseline      6.3      902
  js          105.9    101.9   125.3   7.0  1.35x slower     40.8        -
  go          145.7    140.0   515.7  64.3  1.86x slower     13.1     2154
  java        226.7    205.2   270.4   8.2  2.89x slower    155.7        4
  python      276.5    273.6   311.8   4.5  3.53x slower     12.7        -
    ✓  output verified: 5/5 match oracle '664346'
  · omit  async-fanout: cpp: no timers or event loop in the C++ standard library; a file would hand-roll both
  · omit  async-fanout: rust: no timers or executor in Rust std; adding tokio/async-std compares dependencies
  · omit  async-fanout: goose: goose entry not authored for this task yet

  ◆ async-fanout  expected = 99898 | 10,000-timer fan-out joined at once, then 10,000 chained awaits | median/best/p95 ms; CV = …
  lang    median ms  best ms  p95 ms    CV%         vs cp3  RSS MiB  bin KiB
  ──────────────────────────────────────────────────────────────────────────
  go          14.98    14.33   330.4  211.1   1.04x faster     12.0     1760
  cp3         15.54    15.11   240.4  152.6       baseline     10.2      913
  js          80.22    72.01   120.8   17.1   5.16x slower     51.2        -
  java        197.4    174.8   219.2    6.8  12.70x slower     96.8        3
  python      258.8    241.3   411.9   18.5  16.65x slower     35.2        -
    ✓  output verified: 5/5 match oracle '99898'
  · omit  env-injection: goose: goose entry not authored for this task yet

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
  · omit  file-roundtrip: goose: goose entry not authored for this task yet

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
  · omit  path-join: goose: goose entry not authored for this task yet

  ◆ path-join  expected = 425577 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%        vs cp3  RSS MiB  bin KiB
  ─────────────────────────────────────────────────────────────────────────
  go          74.81    70.85   442.0  103.6  1.90x faster     12.1     1768
  cp3         142.4    141.3   371.5   44.0      baseline      6.1      562
  rust        205.4    202.8   372.9   24.0  1.44x slower      4.3      841
  java        321.2    306.9   386.9    7.0  2.26x slower    149.2        1
  js          426.3    403.0   485.9    5.6  2.99x slower     42.3        -
  cpp         505.0    498.9   609.0    6.4  3.55x slower      4.5       33
  python      821.3    784.4   949.5    6.1  5.77x slower     11.2        -
    ✓  output verified: 7/7 match oracle '425577'
  · omit  date-format: rust: no timezone-aware date formatting in Rust std without a crate; adding chrono compares dependencies
  · omit  date-format: goose: goose entry not authored for this task yet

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
  · omit  os-probe: rust: no hostname/platform probe in Rust std without libc or a crate; hand-rolling it compares bindings
  · omit  os-probe: goose: goose entry not authored for this task yet

  ◆ os-probe  expected = 208981 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms   CV%        vs cp3  RSS MiB  bin KiB
  ────────────────────────────────────────────────────────────────────────
  java        188.3    183.0   211.0   4.4  1.27x faster     43.4        2
  cp3         239.8    233.6   403.7  23.4      baseline      9.0      740
  cpp         241.3    238.8   313.1   9.1  1.01x slower      4.3       24
  go          495.2    489.8   901.4  23.8  2.07x slower     11.9     1758
  python      680.1    658.3   722.4   3.0  2.84x slower     14.2        -
  js         2019.4   1976.8  2107.7   2.4  8.42x slower     42.3        -
    ✓  output verified: 6/6 match oracle '208981'
  · omit  binary-trees: goose: goose entry not authored for this task yet

  ◆ binary-trees  expected = 1348958 | full binary trees to depth 13, recursive build and check | median/best/p95 ms; CV = varia…
  lang    median ms  best ms  p95 ms    CV%        vs cp3  RSS MiB  bin KiB
  ─────────────────────────────────────────────────────────────────────────
  rust        36.79    35.46   188.3   92.9  8.76x faster      4.8      841
  go          39.91    38.81   423.3  155.5  8.07x faster     11.9     1751
  cpp         65.17    64.12   161.9   39.4  4.94x faster      5.3       36
  java        75.66    73.36   81.01    3.3  4.26x faster     60.4        1
  js          78.94    76.07   108.8   13.8  4.08x faster     45.7        -
  python      277.1    275.8   307.4    3.8  1.16x faster     12.7        -
  cp3         322.2    317.4   555.7   23.5      baseline      9.7      526
    ✓  output verified: 7/7 match oracle '1348958'
  · omit  map-churn: goose: goose entry not authored for this task yet

  ◆ map-churn  expected = 942471769 | 100,000-key hash map, delete/reinsert/update churn | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%        vs cp3  RSS MiB  bin KiB
  ─────────────────────────────────────────────────────────────────────────
  rust        14.42    13.63   210.4  183.0  1.55x faster      6.4      847
  go          16.03    15.34   389.2  221.5  1.40x faster      8.1     1756
  cpp         21.14    19.49   99.25   82.6  1.06x faster      9.1       24
  cp3         22.38    19.28   205.1  127.8      baseline     15.0      796
  python      69.45    66.31   91.77   10.5  3.10x slower     24.0        -
  js          80.22    74.80   108.5   12.1  3.58x slower     47.2        -
  java        110.1    95.76   126.2    8.0  4.92x slower     72.8        1
    ✓  output verified: 7/7 match oracle '942471769'
  · omit  utf8-text: goose: goose entry not authored for this task yet

  ◆ utf8-text  expected = 78156718 | 417,792-byte UTF-8 text, 32 manual decode rounds | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%         vs cp3  RSS MiB  bin KiB
  ──────────────────────────────────────────────────────────────────────────
  rust        48.12    47.59   281.3  102.0   1.78x faster      4.6      841
  go          51.83    48.20   405.9  126.0   1.65x faster      6.2     1756
  cpp         53.40    52.82   136.2   42.0   1.61x faster      4.9       24
  cp3         85.73    84.78   288.7   63.3       baseline      6.8      534
  java        114.1    112.2   117.8    1.3   1.33x slower     42.3        2
  js          204.1    182.9   228.8    6.2   2.38x slower     41.0        -
  python     2218.1   2176.4  2346.1    2.4  25.87x slower     12.7        -
    ✓  output verified: 7/7 match oracle '78156718'
  · omit  regex-scan: rust: no regex engine in Rust std; adding the regex crate compares dependencies
  · omit  regex-scan: goose: goose entry not authored for this task yet

  ◆ regex-scan  expected = 735703090 | 240,000-byte text, global [0-9]+ scan, 8 rounds | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%        vs cp3  RSS MiB  bin KiB
  ─────────────────────────────────────────────────────────────────────────
  cp3         33.93    33.47   301.2  122.3      baseline      9.0     1233
  cpp         58.45    57.01   92.42   20.2  1.72x slower      5.0      124
  js          73.06    70.56   79.69    4.1  2.15x slower     44.3        -
  go          89.50    87.33   503.7   98.0  2.64x slower     12.0     2074
  python      92.53    89.38   132.7   16.4  2.73x slower     15.5        -
  java        127.4    102.5   158.7   14.4  3.76x slower     55.0        1
    ✓  output verified: 6/6 match oracle '735703090'
  · omit  json-parse-large: cpp: no JSON in the C++ standard library; a dependency-free file would vendor a parser
  · omit  json-parse-large: rust: no JSON in Rust std without a crate; adding serde_json compares dependencies
  · omit  json-parse-large: goose: goose entry not authored for this task yet

  ◆ json-parse-large  expected = 613781 | 204,472-byte JSON record, 20 parse rounds | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms   CV%        vs cp3  RSS MiB  bin KiB
  ────────────────────────────────────────────────────────────────────────
  cp3         57.53    48.85   306.8  97.4      baseline     14.0      880
  js          84.59    83.00   91.30   2.9  1.47x slower     52.1        -
  go          121.8    118.9   552.7  81.5  2.12x slower     17.0     2154
  python      130.4    125.1   167.9  10.8  2.27x slower     16.8        -
  java        180.3    168.1   223.0   9.6  3.13x slower    132.0        3
    ✓  output verified: 5/5 match oracle '613781'
  · omit  deep-recursion: goose: goose entry not authored for this task yet

  ◆ deep-recursion  expected = 292249866 | 5,000-deep recursion, 200 rounds | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%         vs cp3  RSS MiB  bin KiB
  ──────────────────────────────────────────────────────────────────────────
  rust         8.88     8.19   182.6  201.5   1.69x faster      4.7      839
  go           9.86     9.39   359.7  241.4   1.52x faster      5.5     1750
  cpp         14.34    13.10   58.10   72.9   1.05x faster      2.3       22
  cp3         14.99    12.67   236.7  155.6       baseline      6.2      512
  js          64.65    60.04   91.36   14.5   4.31x slower     38.4        -
  java        65.26    63.10   115.4   22.6   4.35x slower     39.1        1
  python      156.6    145.3   178.3    8.0  10.45x slower     11.8        -
    ✓  output verified: 7/7 match oracle '292249866'
  · omit  exception-cost: rust: no exceptions in Rust; Result is the returned-value path, not throw/catch
  · omit  exception-cost: go: no exceptions in Go; error values are the returned-value path, not throw/catch
  · omit  exception-cost: goose: goose entry not authored for this task yet

  ◆ exception-cost  expected = 446742259 446742259 | 1,000,000 throw/catch vs sentinel-return iterations | median/best/p95 ms; C…
  lang    median ms  best ms  p95 ms   CV%        vs cp3  RSS MiB  bin KiB
  ────────────────────────────────────────────────────────────────────────
  java        265.6    246.2   286.9   5.1  4.46x faster    189.3        1
  python      395.0    390.2   545.6  11.4  3.00x faster     11.1        -
  cpp         592.5    584.3   648.7   3.2  2.00x faster      4.9       23
  cp3        1184.7   1161.2  1466.7   8.3      baseline      6.4      523
  js         1741.6   1532.6  1994.6   7.5  1.47x slower     40.6        -
    ✓  output verified: 5/5 match oracle '446742259 446742259'
  · omit  file-big: goose: goose entry not authored for this task yet

  ◆ file-big  expected = 779913 | 8 MiB file, 8 write/read rounds | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms   CV%        vs cp3  RSS MiB  bin KiB
  ────────────────────────────────────────────────────────────────────────
  js          208.1    200.8   243.1   6.4  2.38x faster    111.4        -
  java        282.6    275.6   313.5   4.1  1.76x faster    131.7        2
  rust        345.7    264.1   530.0  18.8  1.43x faster     20.3      842
  cpp         357.0    315.2   491.9  13.7  1.39x faster     20.8       33
  go          365.1    327.9   701.0  27.4  1.36x faster     47.4     1891
  cp3         496.1    440.1   879.5  27.0      baseline     34.0     1380
  python      624.0    587.3   695.5   4.9  1.26x slower     37.8        -
    ✓  output verified: 7/7 match oracle '779913'
  · omit  tree-walk: goose: goose entry not authored for this task yet

  ◆ tree-walk  expected = 16383
66134180 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%        vs cp3  RSS MiB  bin KiB
  ─────────────────────────────────────────────────────────────────────────
  go          10.39     9.02   376.2  245.0  2.24x faster      6.1     1752
  rust        13.93    11.83   231.9  191.9  1.67x faster      4.8      841
  cpp         18.01    12.29   118.4  114.1  1.29x faster      4.7       71
  cp3         23.31    21.90   223.2  129.0      baseline      7.6      516
  python      71.40    67.17   105.9   15.6  3.06x slower     12.6        -
  js          76.54    70.45   129.4   22.0  3.28x slower     43.8        -
  java        93.26    76.82   98.01    7.8  4.00x slower     39.1        1
    ✓  output verified: 7/7 match oracle '16383\n66134180'
  · omit  graph-bfs: goose: goose entry not authored for this task yet

  ◆ graph-bfs  cross-check only (no oracle yet) | graph-bfs | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%         vs cp3  RSS MiB  bin KiB
  ──────────────────────────────────────────────────────────────────────────
  go          32.46    26.05   388.9  166.4   1.97x faster     12.6     1751
  rust        35.63    33.76   233.3  112.7   1.79x faster     10.5      841
  cpp         45.10    40.54   130.2   51.0   1.41x faster      9.8       51
  cp3         63.79    51.37   333.5   89.6       baseline     17.9      529
  java        161.4    155.2   182.8    4.6   2.53x slower     73.2        1
  js          267.7    251.4   280.8    3.5   4.20x slower     85.9        -
  python      770.4    725.6   861.4    5.1  12.08x slower     32.9        -
    ✓  output verified: 7/7 match across languages
  · omit  strlist: goose: goose entry not authored for this task yet

  ◆ strlist  expected = 100000
92177148 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%         vs cp3  RSS MiB  bin KiB
  ──────────────────────────────────────────────────────────────────────────
  cpp         22.97    20.38   81.22   61.8   3.06x faster      9.2       50
  rust        25.99    23.56   237.7  142.8   2.70x faster      9.6      841
  go          30.06    22.92   416.0  182.6   2.34x faster     15.7     1751
  cp3         70.19    69.26   266.3   72.4       baseline     14.4      544
  java        123.9    104.0   131.2    6.0   1.77x slower     53.4        1
  js          292.3    280.5   312.6    4.0   4.16x slower     84.0        -
  python      833.0    815.1   903.5    3.3  11.87x slower     19.0        -
    ✓  output verified: 7/7 match oracle '100000\n92177148'
  · lru: pending (no cases folder yet) -- skipped
  · omit  interp: rust: no virtual dispatch in Rust; enum + match is the idiomatic analogue (kept for cross-language comparison
          but listed here to match exception-cost)
  · omit  interp: go: no inheritance in Go; interface + type-switch is the idiomatic analogue
  · omit  interp: goose: goose entry not authored for this task yet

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
  · omit  blur: goose: goose entry not authored for this task yet

  ◆ blur  expected = 256
7734030 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%         vs cp3  RSS MiB  bin KiB
  ──────────────────────────────────────────────────────────────────────────
  rust        12.83    11.90   188.1  176.7   1.68x faster      4.7      843
  cpp         19.29    14.83   100.6   99.7   1.12x faster      4.4       53
  go          21.48    13.47   377.0  200.7   1.00x faster      6.0     1750
  cp3         21.52    18.67   207.2  129.3       baseline      8.6      525
  js          92.31    82.02   149.7   20.5   4.29x slower     41.0        -
  java        115.4    106.3   156.3   13.7   5.36x slower     38.8        1
  python      512.2    500.8   533.1    1.8  23.81x slower     12.2        -
    ✓  output verified: 7/7 match oracle '256\n7734030'

  ◆ calc  expected = 3750
1250
580458 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%        vs cp3  RSS MiB  bin KiB
  ─────────────────────────────────────────────────────────────────────────
  goose       11.74    10.90   103.5  138.7  1.19x faster      3.1       61
  cpp         12.35    11.53   103.3  133.0  1.13x faster      4.7       63
  rust        12.77     8.90   218.0  198.8  1.09x faster      4.8      843
  cp3         13.98    12.67   224.9  155.5      baseline      6.3      522
  go          15.42    11.60   332.5  213.6  1.10x slower      4.3     1754
  python      78.74    76.70   115.9   15.2  5.63x slower     11.6        -
  js          85.41    73.76   104.4   11.9  6.11x slower     44.4        -
  java        101.7    93.63   143.3   16.0  7.28x slower     41.8        2
    ✓  output verified: 8/8 match oracle '3750\n1250\n580458'

  ◆ particles  expected = 5000
28315536 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%         vs cp3  RSS MiB  bin KiB
  ──────────────────────────────────────────────────────────────────────────
  rust        12.84    11.48   237.8  188.4   1.17x faster      4.6      840
  goose       13.14    10.52   103.9  129.7   1.14x faster      4.4       61
  cpp         14.78    12.19   94.10  107.2   1.01x faster      3.6       49
  cp3         14.98    14.05   232.2  152.2       baseline      5.4      562
  go          17.54    10.54   368.8  208.6   1.17x slower      6.0     1751
  js          88.49    75.50   112.2   13.5   5.91x slower     41.0        -
  java        107.3    97.40   129.5    9.8   7.17x slower     38.3        1
  python      461.9    438.4   488.4    4.1  30.84x slower     12.1        -
    ✓  output verified: 8/8 match oracle '5000\n28315536'
  · omit  push: goose: goose entry not authored for this task yet

  ◆ push  expected = 1000000
15625
499758894813
750050 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%         vs cp3  RSS MiB  bin KiB
  ──────────────────────────────────────────────────────────────────────────
  cpp         20.09    19.23   104.5   92.9   1.34x faster     12.3       49
  rust        22.41    18.17   234.7  154.3   1.20x faster     21.2      840
  go          26.70    16.48   378.7  181.9   1.01x faster     22.7     1752
  cp3         26.97    25.70   261.6  127.9       baseline     33.5      543
  java        105.0    102.5   120.2    5.9   3.89x slower     80.7        1
  js          396.4    352.2   431.6    5.7  14.70x slower    301.3        -
  python      729.6    710.1   760.0    2.0  27.05x slower    112.9        -
    ✓  output verified: 7/7 match oracle '1000000\n15625\n499758894813\n750050'

  ◆ records  expected = 100000
17463411840 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%        vs cp3  RSS MiB  bin KiB
  ─────────────────────────────────────────────────────────────────────────
  goose       17.22    16.57   106.1  106.1  2.63x faster      7.4       61
  rust        17.75    14.00   262.0  179.1  2.55x faster     11.8      841
  cpp         18.59    16.34   101.0   96.0  2.44x faster      8.8       51
  go          21.91    14.86   328.1  179.5  2.07x faster     11.5     1752
  cp3         45.33    43.28   251.1   94.9      baseline     17.2      542
  java        89.99    82.07   100.4    6.3  1.99x slower     45.2        2
  js          137.3    116.3   149.2    9.3  3.03x slower     69.2        -
  python      242.5    229.0   317.9   10.9  5.35x slower     27.0        -
    ✓  output verified: 8/8 match oracle '100000\n17463411840'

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
  · omit  sexp: goose: goose entry not authored for this task yet

  ◆ sexp  cross-check only (no oracle yet) | sexp | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%        vs cp3  RSS MiB  bin KiB
  ─────────────────────────────────────────────────────────────────────────
  go          11.89    11.03   283.2  217.3  6.09x faster      6.2     1754
  cpp         13.18    10.40   75.45  101.0  5.50x faster      4.7       56
  rust        15.28    11.03   224.2  180.0  4.74x faster      4.7      841
  cp3         72.43    70.88   276.2   70.6      baseline      7.1      532
  java        79.18    71.64   125.7   19.9  1.09x slower     39.8        1
  js          79.97    73.15   115.1   14.6  1.10x slower     44.1        -
  python      110.5    101.4   137.6   11.2  1.53x slower     11.8        -
    ✗  rust output '122590\n6764934848165057546'; expected '56938\n13287444230854067034'

  ◆ respond  expected = 578079
3348416444655930007 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%         vs cp3  RSS MiB  bin KiB
  ──────────────────────────────────────────────────────────────────────────
  goose       13.22    12.06   95.57  118.5   7.23x faster      4.4       60
  cpp         14.36    12.02   94.02  113.5   6.66x faster      5.9       53
  go          17.38    12.84   356.7  200.9   5.50x faster     10.3     1756
  rust        17.58    12.96   242.1  179.1   5.44x faster      5.9      842
  java        94.27    90.78   109.7    8.1   1.01x faster     43.8        2
  cp3         95.58    86.45   306.9   61.9       baseline      8.8      546
  js          130.1    120.3   166.1   10.9   1.36x slower     60.1        -
  python     1060.1   1006.7  2093.7   36.8  11.09x slower     13.5        -
    ✓  output verified: 8/8 match oracle '578079\n3348416444655930007'
  · omit  sum-array: goose: goose entry not authored for this task yet

  ◆ sum-array  expected = 4000000
15987891712 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%         vs cp3  RSS MiB  bin KiB
  ──────────────────────────────────────────────────────────────────────────
  rust        31.97    29.33   207.5  110.5   1.87x faster     19.5      841
  cpp         35.81    31.48   133.1   66.6   1.67x faster     19.5       49
  go          38.78    33.21   386.3  148.6   1.55x faster     22.2     1750
  cp3         59.94    57.07   251.4   75.3       baseline     69.3      524
  java        117.4    112.9   129.6    4.3   1.96x slower     55.0        1
  js          641.1    615.3   694.9    3.4  10.70x slower     56.2        -
  python     3068.5   3013.9  3182.3    1.7  51.20x slower    159.4        -
    ✓  output verified: 7/7 match oracle '4000000\n15987891712'

  ◆ array-sort  expected = 240000
25016 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%        vs cp3  RSS MiB  bin KiB
  ─────────────────────────────────────────────────────────────────────────
  rust        14.05    11.82   16.38   11.5  2.03x faster      7.8      861
  goose       19.42    17.22   25.19   12.9  1.47x faster      6.6       62
  go          20.52    18.54   35.13   22.3  1.39x faster      9.9     1784
  cpp         22.74    21.62   30.30   10.5  1.25x faster      6.2       44
  cp3         28.53    26.58   202.5  117.5      baseline      9.9      552
  js          86.46    77.79   102.9   10.3  3.03x slower     45.6        -
  java        124.7    122.6   140.0    4.0  4.37x slower     48.4        3
  python      193.2    172.3   270.9   13.5  6.77x slower     24.6        -
    ✓  output verified: 8/8 match oracle '240000\n25016'

  ◆ array-parallel-sort  expected = 240000
25016 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%         vs cp3  RSS MiB  bin KiB
  ──────────────────────────────────────────────────────────────────────────
  rust        16.14    14.29   21.40   13.9   1.52x faster      6.7      861
  goose       19.96    17.24   29.56   17.8   1.23x faster      9.1       62
  cpp         22.12    17.67   38.50   29.6   1.11x faster      6.5       44
  go          22.79    18.51   36.41   26.0   1.08x faster     10.9     1784
  cp3         24.52    22.11   236.6  146.2       baseline     14.1      863
  js          131.8    119.6   139.8    4.8   5.38x slower     60.9        -
  java        171.8    156.9   174.2    2.9   7.01x slower     51.5        3
  python      424.4    396.7   504.3    6.7  17.31x slower     28.8        -
    ✓  output verified: 8/8 match oracle '240000\n25016'

  ◆ performance gate  D64 target: cp3 within about 5% of cpp/rust (WARN over 1.05x); BIG WARN over 1.20x cpp/rust or slower than…
  ────────────────────────────────────────────────────────────────────────────────────────────────────────────
  ▲ BIG WARN  health-server: cp3 11927 req/s is 1.38x slower than cpp (16478 req/s), tripwire 1.20x
  ▲ BIG WARN  health-server: cp3 11927 req/s is 1.68x slower than rust (20038 req/s), tripwire 1.20x
  ▲ BIG WARN  health-server: cp3 11927 req/s is 1.46x slower than go (17401 req/s), tripwire 1.00x
  ▲ BIG WARN  health-server: cp3 11927 req/s is 1.14x slower than js (13566 req/s), tripwire 1.00x
  ▲ BIG WARN  compute-single-int: cp3 340 ms is 1.84x cpp (184 ms), tripwire 1.20x
  ▲ BIG WARN  compute-single-int: cp3 340 ms is 2.57x rust (132 ms), tripwire 1.20x
  ▲ BIG WARN  compute-single-int: cp3 340 ms is 1.81x go (188 ms), tripwire 1.00x
  ▲ BIG WARN  compute-single-int: cp3 340 ms is 1.33x java (256 ms), tripwire 1.00x
  ▲ WARN      multi-core compute-multi: cp3 32 ms is 1.02x cpp (31 ms); multi-core rows must be faster than cpp (target < 1.00x)
  ▲ BIG WARN  compute-multi: cp3 32 ms is 1.63x rust (20 ms), tripwire 1.20x
  ▲ BIG WARN  compute-multi: cp3 32 ms is 1.16x go (28 ms), tripwire 1.00x
  ▲ BIG WARN  dev-reload: cp3 2756 ms is 5.21x cpp (528 ms), tripwire 1.20x
  ▲ BIG WARN  dev-reload: cp3 2756 ms is 7.64x rust (361 ms), tripwire 1.20x
  ▲ BIG WARN  dev-reload: cp3 2756 ms is 3.49x go (789 ms), tripwire 1.00x
  ▲ BIG WARN  dev-reload: cp3 2756 ms is 57.76x js (48 ms), tripwire 1.00x
  ▲ BIG WARN  dev-reload: cp3 2756 ms is 94.10x python (29 ms), tripwire 1.00x
  ▲ BIG WARN  dev-reload: cp3 2756 ms is 6.18x java (446 ms), tripwire 1.00x
  ▲ BIG WARN  giant-repo-dev-reload: cp3 4066 ms is 4.42x cpp (920 ms), tripwire 1.20x
  ▲ BIG WARN  giant-repo-dev-reload: cp3 4066 ms is 4.74x rust (857 ms), tripwire 1.20x
  ▲ BIG WARN  giant-repo-dev-reload: cp3 4066 ms is 2.11x go (1928 ms), tripwire 1.00x
  ▲ BIG WARN  giant-repo-dev-reload: cp3 4066 ms is 10.59x js (384 ms), tripwire 1.00x
  ▲ BIG WARN  giant-repo-dev-reload: cp3 4066 ms is 12.75x python (319 ms), tripwire 1.00x
  ▲ BIG WARN  giant-repo-dev-reload: cp3 4066 ms is 2.19x java (1854 ms), tripwire 1.00x
  ▲ BIG WARN  buffer-copy: cp3 31 ms is 1.46x rust (21 ms), tripwire 1.20x
  ▲ BIG WARN  typed-array-sum: cp3 41 ms is 1.43x cpp (29 ms), tripwire 1.20x
  ▲ WARN      typed-array-sum: cp3 41 ms is 1.10x rust (38 ms), watch 1.05x
  ▲ WARN      math-kernel: cp3 47 ms is 1.06x cpp (45 ms), watch 1.05x
  ▲ BIG WARN  word-frequency: cp3 102 ms is 1.46x cpp (70 ms), tripwire 1.20x
  ▲ BIG WARN  word-frequency: cp3 102 ms is 1.50x rust (68 ms), tripwire 1.20x
  ▲ BIG WARN  word-frequency: cp3 102 ms is 1.95x go (53 ms), tripwire 1.00x
  ▲ BIG WARN  closure-capture: cp3 45 ms is 2.22x rust (20 ms), tripwire 1.20x
  ▲ BIG WARN  closure-capture: cp3 45 ms is 2.27x go (20 ms), tripwire 1.00x
  ▲ BIG WARN  interface-dispatch: cp3 496 ms is 4.17x cpp (119 ms), tripwire 1.20x
  ▲ BIG WARN  interface-dispatch: cp3 496 ms is 3.77x rust (132 ms), tripwire 1.20x
  ▲ BIG WARN  interface-dispatch: cp3 496 ms is 9.99x go (50 ms), tripwire 1.00x
  ▲ BIG WARN  interface-dispatch: cp3 496 ms is 2.61x java (190 ms), tripwire 1.00x
  ▲ WARN      generics-mono: cp3 30 ms is 1.14x cpp (27 ms), watch 1.05x
  ▲ WARN      generics-mono: cp3 30 ms is 1.15x rust (27 ms), watch 1.05x
  ▲ BIG WARN  generics-mono: cp3 30 ms is 1.25x go (24 ms), tripwire 1.00x
  ▲ BIG WARN  async-fanout: cp3 16 ms is 1.04x go (15 ms), tripwire 1.00x
  ▲ WARN      file-roundtrip: cp3 330 ms is 1.15x rust (286 ms), watch 1.05x
  ▲ BIG WARN  file-roundtrip: cp3 330 ms is 1.09x go (302 ms), tripwire 1.00x
  ▲ BIG WARN  file-roundtrip: cp3 330 ms is 1.46x java (225 ms), tripwire 1.00x
  ▲ BIG WARN  path-join: cp3 142 ms is 1.90x go (75 ms), tripwire 1.00x
  ▲ BIG WARN  os-probe: cp3 240 ms is 1.27x java (188 ms), tripwire 1.00x
  ▲ BIG WARN  binary-trees: cp3 322 ms is 4.94x cpp (65 ms), tripwire 1.20x
  ▲ BIG WARN  binary-trees: cp3 322 ms is 8.76x rust (37 ms), tripwire 1.20x
  ▲ BIG WARN  binary-trees: cp3 322 ms is 8.07x go (40 ms), tripwire 1.00x
  ▲ BIG WARN  binary-trees: cp3 322 ms is 4.08x js (79 ms), tripwire 1.00x
  ▲ BIG WARN  binary-trees: cp3 322 ms is 1.16x python (277 ms), tripwire 1.00x
  ▲ BIG WARN  binary-trees: cp3 322 ms is 4.26x java (76 ms), tripwire 1.00x
  ▲ WARN      map-churn: cp3 22 ms is 1.06x cpp (21 ms), watch 1.05x
  ▲ BIG WARN  map-churn: cp3 22 ms is 1.55x rust (14 ms), tripwire 1.20x
  ▲ BIG WARN  map-churn: cp3 22 ms is 1.40x go (16 ms), tripwire 1.00x
  ▲ BIG WARN  utf8-text: cp3 86 ms is 1.61x cpp (53 ms), tripwire 1.20x
  ▲ BIG WARN  utf8-text: cp3 86 ms is 1.78x rust (48 ms), tripwire 1.20x
  ▲ BIG WARN  utf8-text: cp3 86 ms is 1.65x go (52 ms), tripwire 1.00x
  ▲ BIG WARN  exception-cost: cp3 1185 ms is 2.00x cpp (592 ms), tripwire 1.20x
  ▲ BIG WARN  exception-cost: cp3 1185 ms is 3.00x python (395 ms), tripwire 1.00x
  ▲ BIG WARN  exception-cost: cp3 1185 ms is 4.46x java (266 ms), tripwire 1.00x
  ▲ BIG WARN  file-big: cp3 496 ms is 1.39x cpp (357 ms), tripwire 1.20x
  ▲ BIG WARN  file-big: cp3 496 ms is 1.43x rust (346 ms), tripwire 1.20x
  ▲ BIG WARN  file-big: cp3 496 ms is 1.36x go (365 ms), tripwire 1.00x
  ▲ BIG WARN  file-big: cp3 496 ms is 2.38x js (208 ms), tripwire 1.00x
  ▲ BIG WARN  file-big: cp3 496 ms is 1.76x java (283 ms), tripwire 1.00x
  ▲ BIG WARN  tree-walk: cp3 23 ms is 1.29x cpp (18 ms), tripwire 1.20x
  ▲ BIG WARN  tree-walk: cp3 23 ms is 1.67x rust (14 ms), tripwire 1.20x
  ▲ BIG WARN  tree-walk: cp3 23 ms is 2.24x go (10 ms), tripwire 1.00x
  ▲ BIG WARN  graph-bfs: cp3 64 ms is 1.41x cpp (45 ms), tripwire 1.20x
  ▲ BIG WARN  graph-bfs: cp3 64 ms is 1.79x rust (36 ms), tripwire 1.20x
  ▲ BIG WARN  graph-bfs: cp3 64 ms is 1.97x go (32 ms), tripwire 1.00x
  ▲ BIG WARN  strlist: cp3 70 ms is 3.06x cpp (23 ms), tripwire 1.20x
  ▲ BIG WARN  strlist: cp3 70 ms is 2.70x rust (26 ms), tripwire 1.20x
  ▲ BIG WARN  strlist: cp3 70 ms is 2.34x go (30 ms), tripwire 1.00x
  ▲ WARN      blur: cp3 22 ms is 1.12x cpp (19 ms), watch 1.05x
  ▲ BIG WARN  blur: cp3 22 ms is 1.68x rust (13 ms), tripwire 1.20x
  ▲ BIG WARN  blur: cp3 22 ms is 1.00x go (21 ms), tripwire 1.00x
  ▲ WARN      calc: cp3 14 ms is 1.13x cpp (12 ms), watch 1.05x
  ▲ WARN      calc: cp3 14 ms is 1.09x rust (13 ms), watch 1.05x
  ▲ WARN      particles: cp3 15 ms is 1.17x rust (13 ms), watch 1.05x
  ▲ BIG WARN  push: cp3 27 ms is 1.34x cpp (20 ms), tripwire 1.20x
  ▲ BIG WARN  push: cp3 27 ms is 1.20x rust (22 ms), tripwire 1.20x
  ▲ BIG WARN  push: cp3 27 ms is 1.01x go (27 ms), tripwire 1.00x
  ▲ BIG WARN  records: cp3 45 ms is 2.44x cpp (19 ms), tripwire 1.20x
  ▲ BIG WARN  records: cp3 45 ms is 2.55x rust (18 ms), tripwire 1.20x
  ▲ BIG WARN  records: cp3 45 ms is 2.07x go (22 ms), tripwire 1.00x
  ▲ BIG WARN  sexp: cp3 72 ms is 5.50x cpp (13 ms), tripwire 1.20x
  ▲ BIG WARN  sexp: cp3 72 ms is 4.74x rust (15 ms), tripwire 1.20x
  ▲ BIG WARN  sexp: cp3 72 ms is 6.09x go (12 ms), tripwire 1.00x
  ▲ BIG WARN  respond: cp3 96 ms is 6.66x cpp (14 ms), tripwire 1.20x
  ▲ BIG WARN  respond: cp3 96 ms is 5.44x rust (18 ms), tripwire 1.20x
  ▲ BIG WARN  respond: cp3 96 ms is 5.50x go (17 ms), tripwire 1.00x
  ▲ BIG WARN  respond: cp3 96 ms is 1.01x java (94 ms), tripwire 1.00x
  ▲ BIG WARN  sum-array: cp3 60 ms is 1.67x cpp (36 ms), tripwire 1.20x
  ▲ BIG WARN  sum-array: cp3 60 ms is 1.87x rust (32 ms), tripwire 1.20x
  ▲ BIG WARN  sum-array: cp3 60 ms is 1.55x go (39 ms), tripwire 1.00x
  ▲ BIG WARN  array-sort: cp3 29 ms is 1.25x cpp (23 ms), tripwire 1.20x
  ▲ BIG WARN  array-sort: cp3 29 ms is 2.03x rust (14 ms), tripwire 1.20x
  ▲ BIG WARN  array-sort: cp3 29 ms is 1.39x go (21 ms), tripwire 1.00x
  ▲ WARN      array-parallel-sort: cp3 25 ms is 1.11x cpp (22 ms), watch 1.05x
  ▲ BIG WARN  array-parallel-sort: cp3 25 ms is 1.52x rust (16 ms), tripwire 1.20x
  ▲ BIG WARN  array-parallel-sort: cp3 25 ms is 1.08x go (23 ms), tripwire 1.00x
  ·           hello-world: cp3 9.0 ms vs rust 6.8 ms is noise-scale, ratio not gated
  ·           hello-world: cp3 9.0 ms vs go 7.7 ms is noise-scale, ratio not gated
  ·           small-array-churn: cp3 25.1 ms vs rust 9.6 ms is noise-scale, ratio not gated
  ·           small-array-churn: cp3 25.1 ms vs go 9.5 ms is noise-scale, ratio not gated
  ·           deep-recursion: cp3 15.0 ms vs rust 8.9 ms is noise-scale, ratio not gated
  ·           deep-recursion: cp3 15.0 ms vs go 9.9 ms is noise-scale, ratio not gated
  ────────────────────────────────────────────────────────────────────────────────────────────────────────────
  ▲ gate: 90 BIG WARN(s), 12 WARN(s); rerun with --strict to fail on warnings
```
<!-- latest-full-run:end -->
