# Industry benchmark results

See the [measurement rules](README.md) before comparing rows. Each section is dated independently.
Small and smoke inputs verify correctness and include process startup. The portable profiles
use local drivers. Historical upstream and performance sections use different workloads.

The December 27 Windows run used CP3 0.4.1 and three repetitions. The HTTP checks used
eight k6 VUs, 100 warmup requests per route and two seconds of measured load.
These short trials check the harness and do not establish a sustained throughput ranking.
The original cache trial encountered Windows socket exhaustion. After adding connection
reuse, all 30 replacement trials passed with 904,140 Redis hits for 45,207 requests.
The initial PostgreSQL run had a host timeout and an incomplete reset. Both attempts
were excluded from comparisons. NativeJSON DOM conformance remained at 126/136
on all three checks, so no DOM timing is reported.

## Latest results by test

<!-- latest-by-test:start -->
<!-- test:tech-empower-plain:start -->
### tech-empower-plain
_Updated 2026-12-27T14:10:29._

Load: k6; duration: 2.0s; concurrency: 8

| language | variant | route | path | status | rps | requests | errors | p50_ms | p95_ms | boot_ms | peak_rss_mb | binary_kb | build_ms | attempts | successful_runs | best_rps | worst_rps |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| cpp | plain-plaintext | plaintext | /plaintext | ok | 41511.534 | 239275 | 0 | 0 | 1.000 | 188.550 | 5.605 | 41.014 | - | 3 | 3 | 41892.605 | 36191.533 |
| cpp | plain-json | json | /json | ok | 35420.364 | 211259 | 0 | 0 | 0.999 | 188.550 | 5.605 | 41.014 | - | 3 | 3 | 38142.988 | 32046.915 |
| rust | plain-plaintext | plaintext | /plaintext | ok | 42257.578 | 252413 | 0 | 0 | 1.000 | 169.826 | 5.270 | 873.500 | - | 3 | 3 | 42934.294 | 40985.946 |
| rust | plain-json | json | /json | ok | 31949.450 | 192296 | 0 | 0 | 1.000 | 169.826 | 5.270 | 873.500 | - | 3 | 3 | 39577.992 | 24591.064 |
| go | plain-plaintext | plaintext | /plaintext | ok | 34975.974 | 207402 | 0 | 0 | 0.558 | 180.243 | 20.039 | 6207.000 | - | 3 | 3 | 35342.228 | 33364.115 |
| go | plain-json | json | /json | ok | 27861.659 | 174054 | 0 | 0 | 0.573 | 180.243 | 20.039 | 6207.000 | - | 3 | 3 | 32195.797 | 26949.498 |
| js | plain-plaintext | plaintext | /plaintext | ok | 21712.317 | 134716 | 0 | 0 | 1.035 | 179.036 | 80.445 | - | - | 3 | 3 | 23926.223 | 21694.708 |
| js | plain-json | json | /json | ok | 20137.043 | 124081 | 0 | 0 | 1.039 | 179.036 | 80.445 | - | - | 3 | 3 | 22384.244 | 19508.792 |
| java | plain-plaintext | plaintext | /plaintext | ok | 21629.011 | 123319 | 0 | 0 | 1.008 | 253.345 | 362.785 | 4.595 | - | 3 | 3 | 21840.361 | 18184.631 |
| java | plain-json | json | /json | ok | 27285.706 | 163498 | 0 | 0 | 1.003 | 253.345 | 362.785 | 4.595 | - | 3 | 3 | 28286.237 | 26156.533 |
| cp3 | plain-plaintext | plaintext | /plaintext | ok | 34726.774 | 202492 | 0 | 0 | 1.002 | 179.865 | 25.148 | 8168.500 | 23718.264 | 3 | 3 | 39757.678 | 26733.976 |
| cp3 | plain-json | json | /json | ok | 36053.331 | 207214 | 0 | 0 | 1.001 | 179.865 | 25.148 | 8168.500 | 23718.264 | 3 | 3 | 37175.453 | 30348.024 |
| cpp-drogon | plain-plaintext | plaintext | /plaintext | ok | 30225.357 | 181429 | 0 | 0 | 1.011 | 175.438 | 11.438 | 10228.014 | - | 3 | 3 | 30333.071 | 30149.016 |
| cpp-drogon | plain-json | json | /json | ok | 26828.112 | 157288 | 0 | 0 | 1.018 | 175.438 | 11.438 | 10228.014 | - | 3 | 3 | 28270.821 | 23515.507 |
| rust-axum | plain-plaintext | plaintext | /plaintext | ok | 39245.996 | 235545 | 0 | 0 | 1.000 | 186.430 | 7.414 | 2370.000 | 41578.986 | 3 | 3 | 39291.270 | 39197.086 |
| rust-axum | plain-json | json | /json | ok | 36540.212 | 219510 | 0 | 0 | 1.000 | 186.430 | 7.414 | 2370.000 | 41578.986 | 3 | 3 | 36670.791 | 36524.171 |
| go-gin | plain-plaintext | plaintext | /plaintext | ok | 34758.840 | 208619 | 0 | 0 | 0.560 | 177.648 | 22.496 | 15658.000 | - | 3 | 3 | 34998.631 | 34526.565 |
| go-gin | plain-json | json | /json | ok | 30527.996 | 179497 | 0 | 0 | 0.572 | 177.648 | 22.496 | 15658.000 | - | 3 | 3 | 30847.104 | 28358.547 |
| js-express | plain-plaintext | plaintext | /plaintext | ok | 21705.215 | 131225 | 0 | 0 | 1.013 | 652.833 | - | - | - | 3 | 3 | 23976.084 | 19917.493 |
| js-express | plain-json | json | /json | ok | 19348.834 | 115310 | 0 | 0 | 1.021 | 652.833 | - | - | - | 3 | 3 | 19556.294 | 18732.033 |
<!-- test:tech-empower-plain:end -->

<!-- test:tech-empower-postgres:start -->
### tech-empower-postgres
_Updated 2026-12-27T14:42:51._

Load: k6; duration: 2.0s; concurrency: 8

| language | variant | route | path | status | rps | requests | errors | p50_ms | p95_ms | boot_ms | peak_rss_mb | binary_kb | build_ms | attempts | successful_runs | best_rps | worst_rps |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| cpp | postgres-db | db | /db | ok | 8495.373 | 51558 | 0 | 1.039 | 1.127 | 185.748 | 6.984 | 118.514 | - | 3 | 3 | 8920.860 | 8352.467 |
| cpp | postgres-queries | queries | /queries?queries=20 | ok | 608.590 | 3811 | 0 | 12.786 | 15.017 | 185.748 | 6.984 | 118.514 | - | 3 | 3 | 703.605 | 581.914 |
| cpp | postgres-fortunes | fortunes | /fortunes | ok | 7462.420 | 45335 | 0 | 1.059 | 1.512 | 185.748 | 6.984 | 118.514 | - | 3 | 3 | 8323.515 | 6873.915 |
| cpp | postgres-updates | updates | /updates?queries=20 | ok | 185.974 | 1126 | 0 | 42.174 | 51.573 | 185.748 | 6.984 | 118.514 | - | 3 | 3 | 194.676 | 173.641 |
| rust | postgres-db | db | /db | ok | 8004.336 | 48303 | 0 | 1.052 | 1.242 | 183.747 | 5.965 | 914.500 | - | 3 | 3 | 8229.710 | 7911.271 |
| rust | postgres-queries | queries | /queries?queries=20 | ok | 561.971 | 3510 | 0 | 13.863 | 16.446 | 183.747 | 5.965 | 914.500 | - | 3 | 3 | 623.077 | 560.350 |
| rust | postgres-fortunes | fortunes | /fortunes | ok | 7030.090 | 43435 | 0 | 1.063 | 1.603 | 183.747 | 5.965 | 914.500 | - | 3 | 3 | 8034.990 | 6643.966 |
| rust | postgres-updates | updates | /updates?queries=20 | ok | 176.212 | 1089 | 0 | 44.551 | 52.593 | 183.747 | 5.965 | 914.500 | - | 3 | 3 | 189.940 | 168.221 |
| go | postgres-db | db | /db | ok | 7263.766 | 42618 | 0 | 1.064 | 1.610 | 181.776 | 19.910 | 6282.500 | - | 3 | 3 | 7444.578 | 6580.527 |
| go | postgres-queries | queries | /queries?queries=20 | ok | 536.876 | 3177 | 0 | 14.493 | 17.179 | 181.776 | 19.910 | 6282.500 | - | 3 | 3 | 569.634 | 474.171 |
| go | postgres-fortunes | fortunes | /fortunes | ok | 5552.652 | 34084 | 0 | 1.090 | 2.130 | 181.776 | 19.910 | 6282.500 | - | 3 | 3 | 6869.145 | 4609.584 |
| go | postgres-updates | updates | /updates?queries=20 | ok | 169.503 | 1047 | 0 | 46.144 | 55.501 | 181.776 | 19.910 | 6282.500 | - | 3 | 3 | 184.302 | 161.331 |
| js | postgres-db | db | /db | ok | 5945.259 | 34610 | 0 | 1.060 | 2.002 | 191.482 | 85.234 | - | - | 3 | 3 | 5947.376 | 5403.976 |
| js | postgres-queries | queries | /queries?queries=20 | ok | 568.072 | 3473 | 0 | 13.764 | 16.108 | 191.482 | 85.234 | - | - | 3 | 3 | 618.723 | 539.586 |
| js | postgres-fortunes | fortunes | /fortunes | ok | 5541.661 | 33372 | 0 | 1.086 | 2.097 | 191.482 | 85.234 | - | - | 3 | 3 | 5838.311 | 5294.585 |
| js | postgres-updates | updates | /updates?queries=20 | ok | 174.221 | 1088 | 0 | 44.347 | 54.696 | 191.482 | 85.234 | - | - | 3 | 3 | 189.132 | 172.622 |
| java | postgres-db | db | /db | ok | 6354.387 | 37848 | 0 | 1.071 | 1.643 | 261.692 | 337.570 | 11.076 | - | 3 | 3 | 6375.078 | 6184.344 |
| java | postgres-queries | queries | /queries?queries=20 | ok | 616.920 | 3787 | 0 | 12.725 | 14.961 | 261.692 | 337.570 | 11.076 | - | 3 | 3 | 658.972 | 607.131 |
| java | postgres-fortunes | fortunes | /fortunes | ok | 6650.354 | 40465 | 0 | 1.068 | 1.626 | 261.692 | 337.570 | 11.076 | - | 3 | 3 | 7225.522 | 6348.137 |
| java | postgres-updates | updates | /updates?queries=20 | ok | 186.844 | 1129 | 0 | 42.400 | 47.738 | 261.692 | 337.570 | 11.076 | - | 3 | 3 | 194.530 | 177.332 |
| cp3 | postgres-db | db | /db | ok | 7748.738 | 46841 | 0 | 1.054 | 1.292 | 247.874 | 29.355 | 9209.000 | 29108.395 | 3 | 3 | 8102.760 | 7560.717 |
| cp3 | postgres-queries | queries | /queries?queries=20 | ok | 611.178 | 3609 | 0 | 12.274 | 16.642 | 247.874 | 29.355 | 9209.000 | 29108.395 | 3 | 3 | 634.276 | 548.791 |
| cp3 | postgres-fortunes | fortunes | /fortunes | ok | 6906.225 | 41563 | 0 | 1.065 | 1.605 | 247.874 | 29.355 | 9209.000 | 29108.395 | 3 | 3 | 7069.707 | 6797.940 |
| cp3 | postgres-updates | updates | /updates?queries=20 | ok | 175.183 | 1090 | 0 | 44.140 | 51.089 | 247.874 | 29.355 | 9209.000 | 29108.395 | 3 | 3 | 186.118 | 175.031 |
| cpp-drogon | postgres-db | db | /db | ok | 8564.722 | 51374 | 0 | 1.039 | 1.116 | 188.044 | 14.945 | 10339.514 | - | 3 | 3 | 8579.098 | 8532.471 |
| cpp-drogon | postgres-queries | queries | /queries?queries=20 | ok | 623.928 | 3847 | 0 | 12.315 | 14.507 | 188.044 | 14.945 | 10339.514 | - | 3 | 3 | 672.360 | 615.268 |
| cpp-drogon | postgres-fortunes | fortunes | /fortunes | ok | 6804.435 | 41029 | 0 | 1.063 | 1.612 | 188.044 | 14.945 | 10339.514 | - | 3 | 3 | 6991.565 | 6705.641 |
| cpp-drogon | postgres-updates | updates | /updates?queries=20 | ok | 188.325 | 1152 | 0 | 41.563 | 46.201 | 188.044 | 14.945 | 10339.514 | - | 3 | 3 | 189.783 | 188.247 |
| rust-axum | postgres-db | db | /db | ok | 4865.148 | 28882 | 0 | 1.593 | 2.139 | 174.268 | 13.555 | 5278.000 | 45961.638 | 3 | 3 | 4905.492 | 4660.715 |
| rust-axum | postgres-queries | queries | /queries?queries=20 | ok | 274.208 | 1667 | 0 | 28.369 | 36.300 | 174.268 | 13.555 | 5278.000 | 45961.638 | 3 | 3 | 283.606 | 264.863 |
| rust-axum | postgres-fortunes | fortunes | /fortunes | ok | 4191.903 | 25107 | 0 | 1.623 | 2.234 | 174.268 | 13.555 | 5278.000 | 45961.638 | 3 | 3 | 4197.307 | 4154.411 |
| rust-axum | postgres-updates | updates | /updates?queries=20 | ok | 96.149 | 598 | 0 | 81.217 | 98.029 | 174.268 | 13.555 | 5278.000 | 45961.638 | 3 | 3 | 108.015 | 86.113 |
| go-gin | postgres-db | db | /db | ok | 8066.873 | 47282 | 0 | 1.054 | 1.248 | 187.609 | 27.691 | 20363.500 | - | 3 | 3 | 8189.998 | 7381.941 |
| go-gin | postgres-queries | queries | /queries?queries=20 | ok | 616.953 | 3673 | 0 | 12.578 | 15.266 | 187.609 | 27.691 | 20363.500 | - | 3 | 3 | 623.990 | 585.725 |
| go-gin | postgres-fortunes | fortunes | /fortunes | ok | 6352.257 | 38424 | 0 | 1.075 | 1.641 | 187.609 | 27.691 | 20363.500 | - | 3 | 3 | 6589.580 | 6263.505 |
| go-gin | postgres-updates | updates | /updates?queries=20 | ok | 187.778 | 1137 | 0 | 41.603 | 48.458 | 187.609 | 27.691 | 20363.500 | - | 3 | 3 | 190.923 | 180.866 |
| js-express | postgres-db | db | /db | ok | 4940.848 | 30104 | 0 | 1.592 | 2.131 | 816.264 | - | - | - | 3 | 3 | 5198.604 | 4904.081 |
| js-express | postgres-queries | queries | /queries?queries=20 | ok | 463.436 | 2784 | 0 | 16.813 | 19.278 | 816.264 | - | - | - | 3 | 3 | 471.227 | 446.963 |
| js-express | postgres-fortunes | fortunes | /fortunes | ok | 4924.195 | 30007 | 0 | 1.597 | 2.145 | 816.264 | - | - | - | 3 | 3 | 5216.971 | 4851.078 |
| js-express | postgres-updates | updates | /updates?queries=20 | ok | 160.461 | 973 | 0 | 49.488 | 53.925 | 816.264 | - | - | - | 3 | 3 | 161.559 | 154.256 |
<!-- test:tech-empower-postgres:end -->

<!-- test:tech-empower-cache:start -->
### tech-empower-cache
_Updated 2026-12-27T14:35:48._

Load: k6; duration: 2.0s; concurrency: 8

| language | variant | route | path | status | rps | requests | errors | p50_ms | p95_ms | boot_ms | peak_rss_mb | binary_kb | build_ms | attempts | successful_runs | best_rps | worst_rps |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| cpp | cache | cached-queries | /cached-queries?queries=20 | ok | 811.414 | 4891 | 0 | 9.473 | 11.254 | 187.358 | 6.457 | 106.514 | 4132.003 | 3 | 3 | 817.082 | 807.520 |
| rust | cache | cached-queries | /cached-queries?queries=20 | ok | 817.272 | 4899 | 0 | 9.486 | 11.061 | 185.384 | 5.488 | 906.000 | 2663.680 | 3 | 3 | 825.642 | 797.399 |
| go | cache | cached-queries | /cached-queries?queries=20 | ok | 773.550 | 4628 | 0 | 9.994 | 12.075 | 193.755 | 15.953 | 6260.000 | 2511.873 | 3 | 3 | 806.198 | 723.558 |
| js | cache | cached-queries | /cached-queries?queries=20 | ok | 724.601 | 4386 | 0 | 10.539 | 12.718 | 182.943 | 78.176 | - | - | 3 | 3 | 739.966 | 718.775 |
| java | cache | cached-queries | /cached-queries?queries=20 | ok | 709.867 | 4309 | 0 | 10.527 | 13.830 | 254.250 | 95.477 | 9.087 | 848.364 | 3 | 3 | 749.534 | 684.088 |
| cp3 | cache | cached-queries | /cached-queries?queries=20 | ok | 772.423 | 4682 | 0 | 9.976 | 11.714 | 182.402 | 28.531 | 9593.000 | 35534.959 | 3 | 3 | 787.686 | 770.894 |
| cpp-drogon | drogon | cached-queries | /cached-queries?queries=20 | ok | 817.643 | 4804 | 0 | 9.489 | 10.878 | 185.429 | 15.246 | 10318.014 | 9295.572 | 3 | 3 | 833.103 | 740.243 |
| rust-axum | axum | cached-queries | /cached-queries?queries=20 | ok | 740.784 | 4479 | 0 | 10.466 | 13.194 | 198.824 | 11.895 | 5233.000 | 53750.924 | 3 | 3 | 752.244 | 736.157 |
| go-gin | gin | cached-queries | /cached-queries?queries=20 | ok | 722.224 | 4398 | 0 | 10.692 | 12.373 | 177.002 | 22.535 | 20346.000 | 5584.079 | 3 | 3 | 777.034 | 685.180 |
| js-express | express | cached-queries | /cached-queries?queries=20 | ok | 595.104 | 3731 | 0 | 12.732 | 15.578 | 2525.785 | - | - | - | 3 | 3 | 667.145 | 592.746 |
<!-- test:tech-empower-cache:end -->

<!-- test:benchmarks-game-small-binary-trees:start -->
### benchmarks-game-small-binary-trees
_Updated 2026-12-27T15:13:32._

Host: win32; profile: small; repetitions: 3; arguments: `["10"]`

Input SHA-256: `none`  
Output oracle SHA-256: `b7f92c56b5d8aeb0a4d698842d1d87a57b4909865c3c84e5e10313e16663c3cb`

Wall time includes process startup and output. Build time is excluded. Every sample is checked against the pinned oracle.

| language | status | median_ms | best_ms | p95_ms | peak_rss_mb | runs | note |
| --- | --- | --- | --- | --- | --- | --- | --- |
| cp3 | pass | 84.714 | 66.979 | 521.645 | 11.490 | 3 |  |
| cpp | pass | 82.282 | 61.185 | 164.463 | 5.290 | 3 |  |
| go | pass | 36.166 | 35.049 | 407.938 | 8.500 | 3 |  |
| rust | pass | 35.672 | 32.899 | 386.631 | 5.380 | 3 |  |
| js | pass | 174.230 | 167.783 | 193.488 | 63.230 | 3 |  |
| python | pass | 157.479 | 145.375 | 193.163 | 11.840 | 3 |  |
<!-- test:benchmarks-game-small-binary-trees:end -->

<!-- test:benchmarks-game-small-fannkuch-redux:start -->
### benchmarks-game-small-fannkuch-redux
_Updated 2026-12-27T15:14:03._

Host: win32; profile: small; repetitions: 3; arguments: `["7"]`

Input SHA-256: `none`  
Output oracle SHA-256: `2dc0a3cd4a547ba69389f97f3b447bd4d487fe6216c3cacd2f9bf8c908dc127f`

Wall time includes process startup and output. Build time is excluded. Every sample is checked against the pinned oracle.

| language | status | median_ms | best_ms | p95_ms | peak_rss_mb | runs | note |
| --- | --- | --- | --- | --- | --- | --- | --- |
| cp3 | pass | 63.192 | 62.753 | 544.082 | 11.000 | 3 |  |
| cpp | pass | 70.008 | 53.969 | 145.575 | 5.240 | 3 |  |
| go | pass | 26.819 | 26.555 | 410.164 | 6.380 | 3 |  |
| rust | pass | 28.912 | 24.353 | 392.292 | 5.340 | 3 |  |
| js | pass | 169.238 | 164.852 | 178.824 | 61.070 | 3 |  |
| python | pass | 123.303 | 118.115 | 168.705 | 11.770 | 3 |  |
<!-- test:benchmarks-game-small-fannkuch-redux:end -->

<!-- test:benchmarks-game-small-n-body:start -->
### benchmarks-game-small-n-body
_Updated 2026-12-27T15:14:40._

Host: win32; profile: small; repetitions: 3; arguments: `["1000"]`

Input SHA-256: `none`  
Output oracle SHA-256: `76de83d6d51a74f82828547423f516e7815cfe8cfea6290a2831aa173f806de7`

Wall time includes process startup and output. Build time is excluded. Every sample is checked against the pinned oracle.

| language | status | median_ms | best_ms | p95_ms | peak_rss_mb | runs | note |
| --- | --- | --- | --- | --- | --- | --- | --- |
| cp3 | pass | 398.913 | 88.123 | 781.686 | 11.010 | 3 |  |
| cpp | pass | 65.389 | 56.375 | 144.431 | 5.320 | 3 |  |
| go | pass | 33.691 | 27.516 | 409.279 | 6.240 | 3 |  |
| rust | pass | 31.150 | 27.855 | 362.633 | 5.390 | 3 |  |
| js | pass | 184.450 | 174.493 | 231.898 | 62.520 | 3 |  |
| python | pass | 164.885 | 137.451 | 182.429 | 12.020 | 3 |  |
<!-- test:benchmarks-game-small-n-body:end -->

<!-- test:benchmarks-game-small-spectral-norm:start -->
### benchmarks-game-small-spectral-norm
_Updated 2026-12-27T15:15:17._

Host: win32; profile: small; repetitions: 3; arguments: `["100"]`

Input SHA-256: `none`  
Output oracle SHA-256: `a95e11fa07f7b196ef488e73f67afbbbc16cf6a2c6de5f8d54ea49821fe604e6`

Wall time includes process startup and output. Build time is excluded. Every sample is checked against the pinned oracle.

| language | status | median_ms | best_ms | p95_ms | peak_rss_mb | runs | note |
| --- | --- | --- | --- | --- | --- | --- | --- |
| cp3 | pass | 66.561 | 63.383 | 537.847 | 11.030 | 3 |  |
| cpp | pass | 63.892 | 48.383 | 153.354 | 5.320 | 3 |  |
| go | pass | 28.634 | 26.376 | 411.201 | 6.360 | 3 |  |
| rust | pass | 28.277 | 26.707 | 350.244 | 5.380 | 3 |  |
| js | pass | 167.268 | 166.234 | 173.485 | 62.850 | 3 |  |
| python | pass | 216.592 | 198.298 | 219.981 | 11.680 | 3 |  |
<!-- test:benchmarks-game-small-spectral-norm:end -->

<!-- test:benchmarks-game-small-mandelbrot:start -->
### benchmarks-game-small-mandelbrot
_Updated 2026-12-27T15:16:02._

Host: win32; profile: small; repetitions: 3; arguments: `["200"]`

Input SHA-256: `none`  
Output oracle SHA-256: `97610473750700638fc63d13cfa49d339b67c18e7f26b3f9c9acb61e746472d5`

Wall time includes process startup and output. Build time is excluded. Every sample is checked against the pinned oracle.

| language | status | median_ms | best_ms | p95_ms | peak_rss_mb | runs | note |
| --- | --- | --- | --- | --- | --- | --- | --- |
| cp3 | pass | 83.996 | 83.271 | 469.408 | 11.020 | 3 |  |
| cpp | pass | 63.967 | 54.470 | 161.535 | 5.300 | 3 |  |
| go | pass | 34.614 | 30.173 | 381.309 | 6.300 | 3 |  |
| rust | pass | 33.374 | 31.629 | 363.230 | 5.340 | 3 |  |
| js | pass | 189.537 | 167.892 | 194.579 | 61.850 | 3 |  |
| python | pass | 363.904 | 310.133 | 381.051 | 11.650 | 3 |  |
<!-- test:benchmarks-game-small-mandelbrot:end -->

<!-- test:benchmarks-game-small-pidigits:start -->
### benchmarks-game-small-pidigits
_Updated 2026-12-27T15:17:02._

Host: win32; profile: small; repetitions: 3; arguments: `["30"]`

Input SHA-256: `none`  
Output oracle SHA-256: `dbf95cc20ad23ff1a385d30436f0c63b5ae7f41bb1003cf204f5e4888b74a39c`

Wall time includes process startup and output. Build time is excluded. Every sample is checked against the pinned oracle.

| language | status | median_ms | best_ms | p95_ms | peak_rss_mb | runs | note |
| --- | --- | --- | --- | --- | --- | --- | --- |
| cp3 | pass | 79.700 | 76.542 | 479.340 | 11.050 | 3 |  |
| cpp | pass | 72.666 | 68.397 | 201.085 | 5.950 | 3 |  |
| go | pass | 33.714 | 29.855 | 386.195 | 6.360 | 3 |  |
| rust | pass | 29.050 | 28.868 | 226.726 | 5.420 | 3 |  |
| js | pass | 200.354 | 194.319 | 204.964 | 60.580 | 3 |  |
| python | pass | 128.990 | 120.924 | 153.120 | 11.550 | 3 |  |
<!-- test:benchmarks-game-small-pidigits:end -->

<!-- test:benchmarks-game-small-fasta:start -->
### benchmarks-game-small-fasta
_Updated 2026-12-27T15:17:48._

Host: win32; profile: small; repetitions: 3; arguments: `["1000"]`

Input SHA-256: `none`  
Output oracle SHA-256: `62d1e8d0df7938d2aefda9a37887e0389231ea72c099c29a51afb6edca1bdc73`

Wall time includes process startup and output. Build time is excluded. Every sample is checked against the pinned oracle.

| language | status | median_ms | best_ms | p95_ms | peak_rss_mb | runs | note |
| --- | --- | --- | --- | --- | --- | --- | --- |
| cp3 | pass | 86.315 | 75.666 | 474.104 | 11.230 | 3 |  |
| cpp | pass | 76.635 | 56.831 | 151.548 | 5.260 | 3 |  |
| go | pass | 35.435 | 24.789 | 386.161 | 6.370 | 3 |  |
| rust | pass | 32.408 | 25.140 | 327.127 | 5.320 | 3 |  |
| js | pass | 192.126 | 189.288 | 200.542 | 62.200 | 3 |  |
| python | pass | 125.280 | 118.732 | 158.677 | 11.750 | 3 |  |
<!-- test:benchmarks-game-small-fasta:end -->

<!-- test:benchmarks-game-small-k-nucleotide:start -->
### benchmarks-game-small-k-nucleotide
_Updated 2026-12-27T15:18:38._

Host: win32; profile: small; repetitions: 3; arguments: `[]`

Input SHA-256: `62d1e8d0df7938d2aefda9a37887e0389231ea72c099c29a51afb6edca1bdc73`  
Output oracle SHA-256: `baa63c46addb89c63e68ea0055952847fbccf450e89997b2b62234c90e66f500`

Wall time includes process startup and output. Build time is excluded. Every sample is checked against the pinned oracle.

| language | status | median_ms | best_ms | p95_ms | peak_rss_mb | runs | note |
| --- | --- | --- | --- | --- | --- | --- | --- |
| cp3 | pass | 84.285 | 83.271 | 518.001 | 12.240 | 3 |  |
| cpp | pass | 85.549 | 67.833 | 173.028 | 5.430 | 3 |  |
| go | pass | 37.109 | 35.171 | 415.569 | 7.050 | 3 |  |
| rust | pass | 32.324 | 30.028 | 375.727 | 5.560 | 3 |  |
| js | pass | 267.182 | 228.288 | 278.316 | 66.820 | 3 |  |
| python | pass | 239.875 | 191.339 | 249.265 | 12.610 | 3 |  |
<!-- test:benchmarks-game-small-k-nucleotide:end -->

<!-- test:benchmarks-game-small-reverse-complement:start -->
### benchmarks-game-small-reverse-complement
_Updated 2026-12-27T15:19:10._

Host: win32; profile: small; repetitions: 3; arguments: `[]`

Input SHA-256: `62d1e8d0df7938d2aefda9a37887e0389231ea72c099c29a51afb6edca1bdc73`  
Output oracle SHA-256: `549dcdcc7df2685145e6cbdfd682469bd9c12ff1beec93c270f8ba447acd4855`

Wall time includes process startup and output. Build time is excluded. Every sample is checked against the pinned oracle.

| language | status | median_ms | best_ms | p95_ms | peak_rss_mb | runs | note |
| --- | --- | --- | --- | --- | --- | --- | --- |
| cp3 | pass | 51.473 | 30.229 | 554.826 | 11.680 | 3 |  |
| cpp | pass | 54.443 | 50.729 | 147.618 | 5.300 | 3 |  |
| go | pass | 23.415 | 11.916 | 447.658 | 6.300 | 3 |  |
| rust | pass | 23.215 | 13.214 | 384.593 | 5.370 | 3 |  |
| js | pass | 159.561 | 154.265 | 184.948 | 62.960 | 3 |  |
| python | pass | 96.753 | 83.144 | 132.565 | 11.640 | 3 |  |
<!-- test:benchmarks-game-small-reverse-complement:end -->

<!-- test:benchmarks-game-small-regex-redux:start -->
### benchmarks-game-small-regex-redux
_Updated 2026-12-27T15:20:08._

Host: win32; profile: small; repetitions: 3; arguments: `[]`

Input SHA-256: `62d1e8d0df7938d2aefda9a37887e0389231ea72c099c29a51afb6edca1bdc73`  
Output oracle SHA-256: `9f417691b946e86f2a86df4340c17f8b5c7bd5f977df525072c66c89b8a656f1`

Wall time includes process startup and output. Build time is excluded. Every sample is checked against the pinned oracle.

| language | status | median_ms | best_ms | p95_ms | peak_rss_mb | runs | note |
| --- | --- | --- | --- | --- | --- | --- | --- |
| cp3 | pass | 58.088 | 39.304 | 700.307 | 11.970 | 3 |  |
| cpp | pass | 54.150 | 37.481 | 204.337 | 5.440 | 3 |  |
| go | pass | 29.658 | 24.097 | 381.339 | 6.870 | 3 |  |
| rust | pass | 23.037 | 21.274 | 288.724 | 6.300 | 3 |  |
| js | pass | 168.094 | 77.868 | 176.201 | 61.290 | 3 |  |
| python | pass | 129.802 | 127.947 | 166.661 | 12.820 | 3 |  |
<!-- test:benchmarks-game-small-regex-redux:end -->

<!-- test:kostya-smoke-base64:start -->
### kostya-smoke-base64
_Updated 2026-12-27T14:00:31._

Host: win32; profile: smoke; repetitions: 3; inputs: `{"bytes": 23, "rounds_each": 11}`

Wall time includes program startup and output; build and oracle validation are excluded.

| language | status | median_ms | best_ms | p95_ms | peak_rss_mb | runs | note |
| --- | --- | --- | --- | --- | --- | --- | --- |
| cp3 | pass | 284.429 | 31.67 | 540.889 | 11.24 | 3 |  |
| cpp | pass | 28.505 | 22.867 | 131.181 | 5.27 | 3 |  |
| go | pass | 12.815 | 11.318 | 305.013 | 6.26 | 3 |  |
| js | pass | 72.434 | 69.138 | 79.345 | 60.74 | 3 |  |
| python | pass | 41.265 | 40.985 | 78.727 | 11.66 | 3 |  |
<!-- test:kostya-smoke-base64:end -->

<!-- test:kostya-smoke-bench-b:start -->
### kostya-smoke-bench-b
_Updated 2026-12-27T14:00:47._

Host: win32; profile: smoke; repetitions: 3; inputs: `{"sha256": "1fcf9ecd7532ff06039d7b44b9d9203b756b107e03cbcc183159b729d9d2e1ff"}`

Wall time includes program startup and output; build and oracle validation are excluded.

| language | status | median_ms | best_ms | p95_ms | peak_rss_mb | runs | note |
| --- | --- | --- | --- | --- | --- | --- | --- |
| cp3 | pass | 222.182 | 27.192 | 432.974 | 11.27 | 3 |  |
| cpp | pass | 18.517 | 17.496 | 96.029 | 5.49 | 3 |  |
| go | pass | 11.447 | 11.037 | 475.379 | 6.43 | 3 |  |
| js | pass | 74.406 | 68.981 | 76.829 | 61.13 | 3 |  |
| python | pass | 44.971 | 36.336 | 57.179 | 11.62 | 3 |  |
<!-- test:kostya-smoke-bench-b:end -->

<!-- test:kostya-smoke-mandel-b:start -->
### kostya-smoke-mandel-b
_Updated 2026-12-27T14:00:48._

Host: win32; profile: smoke; repetitions: 3; inputs: `{"sha256": "274db243d401cd2422d95800efa87bb13404ea376b4d24953e278319b4fa9bdb"}`

Wall time includes program startup and output; build and oracle validation are excluded.

| language | status | median_ms | best_ms | p95_ms | peak_rss_mb | runs | note |
| --- | --- | --- | --- | --- | --- | --- | --- |
| cp3 | pass | 35.858 | 33.087 | 38.195 | 10.38 | 3 |  |
| cpp | pass | 35.253 | 34.446 | 35.912 | 4.98 | 3 |  |
| go | pass | 25.727 | 20.081 | 33.911 | 6.13 | 3 |  |
| js | pass | 119.724 | 118.004 | 140.389 | 61.0 | 3 |  |
| python | pass | 62.559 | 55.426 | 66.274 | 11.76 | 3 |  |
<!-- test:kostya-smoke-mandel-b:end -->

<!-- test:kostya-smoke-json:start -->
### kostya-smoke-json
_Updated 2026-12-27T14:01:43._

Host: win32; profile: smoke; repetitions: 3; inputs: `{"sha256": "c0106d138155040bbdce531441902e756adf5f7e794383bb3bee9589588f27b0", "records": 2}`

Wall time includes program startup and output; build and oracle validation are excluded.

| language | status | median_ms | best_ms | p95_ms | peak_rss_mb | runs | note |
| --- | --- | --- | --- | --- | --- | --- | --- |
| cp3 | pass | 199.968 | 20.366 | 441.63 | 11.42 | 3 |  |
| cpp | pass | 50.45 | 45.376 | 174.935 | 5.51 | 3 |  |
| go | pass | 15.126 | 13.437 | 560.314 | 6.79 | 3 |  |
| js | pass | 82.611 | 74.869 | 89.535 | 60.98 | 3 |  |
| python | pass | 78.365 | 73.149 | 108.618 | 13.39 | 3 |  |
<!-- test:kostya-smoke-json:end -->

<!-- test:kostya-smoke-matmul:start -->
### kostya-smoke-matmul
_Updated 2026-12-27T14:01:59._

Host: win32; profile: smoke; repetitions: 3; inputs: `{"size": 11, "effective_size": 10}`

Wall time includes program startup and output; build and oracle validation are excluded.

| language | status | median_ms | best_ms | p95_ms | peak_rss_mb | runs | note |
| --- | --- | --- | --- | --- | --- | --- | --- |
| cp3 | pass | 188.13 | 48.918 | 389.36 | 11.55 | 3 |  |
| cpp | pass | 20.242 | 19.196 | 109.496 | 5.28 | 3 |  |
| go | pass | 11.696 | 9.877 | 467.368 | 6.56 | 3 |  |
| js | pass | 71.35 | 61.508 | 72.714 | 62.87 | 3 |  |
| python | pass | 152.935 | 102.173 | 167.47 | 13.02 | 3 |  |
<!-- test:kostya-smoke-matmul:end -->

<!-- test:kostya-smoke-primes:start -->
### kostya-smoke-primes
_Updated 2026-12-27T14:02:19._

Host: win32; profile: smoke; repetitions: 3; inputs: `{"limit": 100, "prefix": 2}`

Wall time includes program startup and output; build and oracle validation are excluded.

| language | status | median_ms | best_ms | p95_ms | peak_rss_mb | runs | note |
| --- | --- | --- | --- | --- | --- | --- | --- |
| cp3 | pass | 167.933 | 32.87 | 356.825 | 11.23 | 3 |  |
| cpp | pass | 35.527 | 33.205 | 133.038 | 5.28 | 3 |  |
| go | pass | 16.488 | 15.3 | 431.586 | 6.25 | 3 |  |
| js | pass | 103.415 | 89.726 | 107.497 | 60.67 | 3 |  |
| python | pass | 58.951 | 51.415 | 86.742 | 12.09 | 3 |  |
<!-- test:kostya-smoke-primes:end -->

<!-- test:nativejson-check:start -->
### nativejson-check
_Updated 2026-12-27T14:05:03._

| metric | value |
| --- | --- |
| benchmark | CP3 runtime (C++) |
| integer_precision / canada.json / tokens | 46 |
| integer_precision / canada.json / not_exact_in_binary64 | 0 |
| integer_precision / citm_catalog.json / tokens | 14392 |
| integer_precision / citm_catalog.json / not_exact_in_binary64 | 0 |
| integer_precision / twitter.json / tokens | 2108 |
| integer_precision / twitter.json / not_exact_in_binary64 | 172 |
| upstream | 478d5727c2a4048e835a29c65adecc7d795360d5 |
| oracle | f54b0e47a08782a6131cc3d60f94d038fa6e0a51 |
| host | Windows-11-10.0.26300-SP0 |
| oracle_compatibility | deleted unused ill-formed GenericStringRef assignment in scratch include |
| not_measured | ["SAX round-trip", "SAX UTF-8/UTF-16 statistics", "standalone jsonstat code size", "allocation counts", "RSS"] |
| repetitions | 3 |
| verification | pass |
| conformance / 1. Parse Validation / passed | 31 |
| conformance / 1. Parse Validation / total | 34 |
| conformance / 1. Parse Validation / failures | ["fail13", "fail25", "fail27"] |
| conformance / 2. Parse Double / passed | 66 |
| conformance / 2. Parse Double / total | 66 |
| conformance / 2. Parse Double / failures | [] |
| conformance / 3. Parse String / passed | 9 |
| conformance / 3. Parse String / total | 9 |
| conformance / 3. Parse String / failures | [] |
| conformance / 4. Roundtrip / passed | 20 |
| conformance / 4. Roundtrip / total | 27 |
| conformance / 4. Roundtrip / failures | ["roundtrip13", "roundtrip14", "roundtrip18", "roundtrip19", "roundtrip20", "roundtrip21", "roundtrip27"] |
| reference_conformance / 1. Parse Validation / passed | 34 |
| reference_conformance / 1. Parse Validation / total | 34 |
| reference_conformance / 1. Parse Validation / failures | [] |
| reference_conformance / 2. Parse Double / passed | 47 |
| reference_conformance / 2. Parse Double / total | 66 |
| reference_conformance / 2. Parse Double / failures | ["double19", "double21", "double29", "double32", "double37", "double40", "double44", "double45", "double48", "double55", "double56", "double57", "double59", "double60", "double61", "double62", "double63", "double64", "double65"] |
| reference_conformance / 3. Parse String / passed | 9 |
| reference_conformance / 3. Parse String / total | 9 |
| reference_conformance / 3. Parse String / failures | [] |
| reference_conformance / 4. Roundtrip / passed | 27 |
| reference_conformance / 4. Roundtrip / total | 27 |
| reference_conformance / 4. Roundtrip / failures | [] |
| checks | [{"verification": "pass", "conformance": {"1. Parse Validation": {"passed": 31, "total": 34, "failures": ["fail13", "fail25", "fail27"]}, "2. Parse Double": {"passed": 66, "total": 66, "failures": []}, "3. Parse String": {"passed": 9, "total": 9, "failures": []}, "4. Roundtrip": {"passed": 20, "total": 27, "failures": ["roundtrip13", "roundtrip14", "roundtrip18", "roundtrip19", "roundtrip20", "roundtrip21", "roundtrip27"]}}, "reference_conformance": {"1. Parse Validation": {"passed": 34, "total": 34, "failures": []}, "2. Parse Double": {"passed": 47, "total": 66, "failures": ["double19", "double21", "double29", "double32", "double37", "double40", "double44", "double45", "double48", "double55", "double56", "double57", "double59", "double60", "double61", "double62", "double63", "double64", "double65"]}, "3. Parse String": {"passed": 9, "total": 9, "failures": []}, "4. Roundtrip": {"passed": 27, "total": 27, "failures": []}}}, {"verification": "pass", "conformance": {"1. Parse Validation": {"passed": 31, "total": 34, "failures": ["fail13", "fail25", "fail27"]}, "2. Parse Double": {"passed": 66, "total": 66, "failures": []}, "3. Parse String": {"passed": 9, "total": 9, "failures": []}, "4. Roundtrip": {"passed": 20, "total": 27, "failures": ["roundtrip13", "roundtrip14", "roundtrip18", "roundtrip19", "roundtrip20", "roundtrip21", "roundtrip27"]}}, "reference_conformance": {"1. Parse Validation": {"passed": 34, "total": 34, "failures": []}, "2. Parse Double": {"passed": 47, "total": 66, "failures": ["double19", "double21", "double29", "double32", "double37", "double40", "double44", "double45", "double48", "double55", "double56", "double57", "double59", "double60", "double61", "double62", "double63", "double64", "double65"]}, "3. Parse String": {"passed": 9, "total": 9, "failures": []}, "4. Roundtrip": {"passed": 27, "total": 27, "failures": []}}}, {"verification": "pass", "conformance": {"1. Parse Validation": {"passed": 31, "total": 34, "failures": ["fail13", "fail25", "fail27"]}, "2. Parse Double": {"passed": 66, "total": 66, "failures": []}, "3. Parse String": {"passed": 9, "total": 9, "failures": []}, "4. Roundtrip": {"passed": 20, "total": 27, "failures": ["roundtrip13", "roundtrip14", "roundtrip18", "roundtrip19", "roundtrip20", "roundtrip21", "roundtrip27"]}}, "reference_conformance": {"1. Parse Validation": {"passed": 34, "total": 34, "failures": []}, "2. Parse Double": {"passed": 47, "total": 66, "failures": ["double19", "double21", "double29", "double32", "double37", "double40", "double44", "double45", "double48", "double55", "double56", "double57", "double59", "double60", "double61", "double62", "double63", "double64", "double65"]}, "3. Parse String": {"passed": 9, "total": 9, "failures": []}, "4. Roundtrip": {"passed": 27, "total": 27, "failures": []}}}] |
<!-- test:nativejson-check:end -->

<!-- test:nativejson-public-cp3:start -->
### nativejson-public-cp3
_Updated 2026-12-19T06:03:30._

| metric | value |
| --- | --- |
| status | pass |
| positions | 55563 |
| longitude_sum | -49576383293 |
| latitude_sum | 36921072423 |
| timings | not measured |
<!-- test:nativejson-public-cp3:end -->

<!-- test:memtier-pipeline-1:start -->
### memtier-pipeline-1
_Updated 2026-12-19T06:10:42._

| metric | value |
| --- | --- |
| status | verified |
| scope | standalone smoke, not a language ranking |
| pipeline | 1 |
| request_budget | 256 |
| redis_version | Redis server v=8.0.5 sha=00000000:0 malloc=jemalloc-5.3.0 bits=64 build=d47fc40702b1fad8 |
| memtier_sha256 | 8c2e131bf9d596149755f5c27cddc470030e8c185cb1643303b6a71abb96ada8 |
| redis_sha256 | 0f3f5d696b7dabd9af484c2d8844dbb0c9bc7722ddf794f63b911a9795509293 |
| trace_sha256 | 61cc95b651c80b9ee40a778578813e51f112f2c4fe6b3001e471934918fe71d8 |
| memtier_version | memtier_benchmark v=2.6.2 sha=ffcaed71:0 bits=64 libevent=2.1.12-stable openssl=OpenSSL 3.5.5 27 Jan 2026 prometheus=yes |
| rows / memtier / commands / set | 64 |
| rows / memtier / commands / get | 192 |
| rows / memtier / keys_verified | 64 |
| rows / memtier / spawn_to_exit_ms_smoke_only | 1022.577 |
| rows / cp3 / commands / set | 64 |
| rows / cp3 / commands / get | 192 |
| rows / cp3 / keys_verified | 64 |
| rows / cp3 / spawn_to_exit_ms_smoke_only | 16.197 |
<!-- test:memtier-pipeline-1:end -->

<!-- test:memtier-pipeline-8:start -->
### memtier-pipeline-8
_Updated 2026-12-19T06:08:03._

| metric | value |
| --- | --- |
| status | verified |
| scope | standalone smoke, not a language ranking |
| pipeline | 8 |
| request_budget | 256 |
| memtier_version | memtier_benchmark v=2.6.2 sha=ffcaed71:0 bits=64 libevent=2.1.12-stable openssl=OpenSSL 3.5.5 27 Jan 2026 prometheus=yes |
| redis_version | Redis server v=8.0.5 sha=00000000:0 malloc=jemalloc-5.3.0 bits=64 build=d47fc40702b1fad8 |
| memtier_sha256 | 8c2e131bf9d596149755f5c27cddc470030e8c185cb1643303b6a71abb96ada8 |
| redis_sha256 | 0f3f5d696b7dabd9af484c2d8844dbb0c9bc7722ddf794f63b911a9795509293 |
| rows / memtier / commands / set | 64 |
| rows / memtier / commands / get | 192 |
| rows / memtier / keys_verified | 64 |
| rows / memtier / spawn_to_exit_ms_smoke_only | 1020.471 |
<!-- test:memtier-pipeline-8:end -->

<!-- test:wrk2-cp3:start -->
### wrk2-cp3
_Updated 2026-12-19T06:08:54._

| metric | value |
| --- | --- |
| server | cp3 |
| status | complete |
| offered_rps | 500 |
| duration_s | 35 |
| connections | 16 |
| measured / completed | 17498 |
| measured / checked | 17498 |
| measured / bad | 0 |
| measured / achieved_rps | 499.99 |
| measured / observed_duration_s | 35.0 |
| measured / corrected_histogram_count | 12478 |
| measured / p99_ms | 2.13 |
| measured / p99_9_ms | 4.02 |
| invalid_reason | - |
<!-- test:wrk2-cp3:end -->

<!-- test:benchmarks-game-performance-pidigits:start -->
### benchmarks-game-performance-pidigits
_Updated 2026-12-27T15:22:52._

Host: win32; profile: performance; repetitions: 3; arguments: `["10000"]`

Input SHA-256: `none`  
Output oracle SHA-256: `bdfa7b6c756d96492f472f97aee9cc139bee954d271eacedfd7ace5d2875f06c`

Wall time includes process startup and output. Build time is excluded. Every sample is checked against the pinned oracle.

| language | status | median_ms | best_ms | p95_ms | peak_rss_mb | runs | note |
| --- | --- | --- | --- | --- | --- | --- | --- |
| cp3 | pass | 1010.896 | 1000.594 | 1388.212 | 12.440 | 3 |  |
| cpp | pass | 1035.010 | 987.303 | 1114.089 | 6.310 | 3 |  |
| go | pass | 1848.657 | 1821.333 | 2037.292 | 18.400 | 3 |  |
| rust | pass | 9990.081 | 9736.423 | 11393.638 | 10.640 | 3 |  |
| js | pass | 11096.921 | 11082.613 | 11392.880 | 195.370 | 3 |  |
| python | pass | 3903.607 | 3891.900 | 4011.175 | 13.250 | 3 |  |
<!-- test:benchmarks-game-performance-pidigits:end -->

<!-- test:kostya-official-base64:start -->
### kostya-official-base64
_Updated 2026-12-19T12:28:21._

Host: win32; profile: official; repetitions: 3; inputs: `{"bytes": 131072, "rounds_each": 8192}`

Wall time includes program startup and output; build and oracle validation are excluded.

| language | status | median_ms | best_ms | p95_ms | peak_rss_mb | runs | note |
| --- | --- | --- | --- | --- | --- | --- | --- |
| cp3 | pass | 574.23 | 445.984 | 780.309 | 12.48 | 3 |  |
| cpp | pass | 2951.445 | 2721.703 | 4455.038 | 5.46 | 3 |  |
| go | pass | 2609.061 | 2031.54 | 3118.296 | 43.96 | 3 |  |
| js | pass | 1481.477 | 1352.534 | 1611.227 | 114.82 | 3 |  |
| python | pass | 5169.304 | 5022.794 | 5712.986 | 12.28 | 3 |  |
<!-- test:kostya-official-base64:end -->

<!-- test:kostya-official-primes:start -->
### kostya-official-primes
_Updated 2026-12-19T12:28:42._

Host: win32; profile: official; repetitions: 3; inputs: `{"limit": 5000000, "prefix": 32338}`

Wall time includes program startup and output; build and oracle validation are excluded.

| language | status | median_ms | best_ms | p95_ms | peak_rss_mb | runs | note |
| --- | --- | --- | --- | --- | --- | --- | --- |
| cp3 | pass | 354.546 | 119.936 | 416.75 | 70.68 | 3 |  |
| cpp | pass | 70.026 | 55.497 | 164.462 | 51.55 | 3 |  |
| go | pass | 124.176 | 116.288 | 565.587 | 138.27 | 3 |  |
| js | pass | 297.035 | 296.376 | 302.131 | 220.86 | 3 |  |
| python | pass | 1951.262 | 1877.601 | 1962.222 | 138.95 | 3 |  |
<!-- test:kostya-official-primes:end -->

<!-- test:nativejson-public-projection:start -->
### nativejson-public-projection
_Updated 2026-12-27T14:28:15._

Host: win32; repetitions: 3; verified positions: 55563

| language | status | median_ms | best_ms | p95_ms | peak_rss_mb | runs | note |
| --- | --- | --- | --- | --- | --- | --- | --- |
| cp3 | pass | 196.044 | 36.404 | 383.445 | 13.340 | 3 |  |
| cpp | pass | 14.807 | 12.626 | 131.992 | 8.370 | 3 |  |
| go | pass | 39.435 | 38.877 | 541.291 | 20.430 | 3 |  |
| js | pass | 100.101 | 99.181 | 113.104 | 76.160 | 3 |  |
| python | pass | 137.302 | 126.644 | 141.153 | 24.680 | 3 |  |
<!-- test:nativejson-public-projection:end -->

<!-- test:wrk2-portable-cp3:start -->
### wrk2-portable-cp3
_Updated 2026-12-19T12:31:03._

| metric | value |
| --- | --- |
| driver | portable-open-loop |
| host | win32 |
| server | cp3 |
| status | complete |
| offered_rps | 500 |
| duration_s | 10 |
| connections | 16 |
| warmup / completed | 2000 |
| warmup / checked | 2000 |
| warmup / bad | 0 |
| warmup / achieved_rps | 500.0 |
| warmup / observed_duration_s | 4 |
| warmup / p50_ms | 0.663 |
| warmup / p95_ms | 0.974 |
| warmup / p99_ms | 1.221 |
| warmup / p99_9_ms | 24.972 |
| measured / completed | 5000 |
| measured / checked | 5000 |
| measured / bad | 0 |
| measured / achieved_rps | 500.0 |
| measured / observed_duration_s | 10 |
| measured / p50_ms | 0.71 |
| measured / p95_ms | 1.152 |
| measured / p99_ms | 1.798 |
| measured / p99_9_ms | 13.876 |
| peak_rss_mb | 18.63 |
<!-- test:wrk2-portable-cp3:end -->

<!-- test:wrk2-portable-cpp:start -->
### wrk2-portable-cpp
_Updated 2026-12-19T12:31:17._

| metric | value |
| --- | --- |
| driver | portable-open-loop |
| host | win32 |
| server | cpp |
| status | complete |
| offered_rps | 500 |
| duration_s | 10 |
| connections | 16 |
| warmup / completed | 2000 |
| warmup / checked | 2000 |
| warmup / bad | 0 |
| warmup / achieved_rps | 500.0 |
| warmup / observed_duration_s | 4 |
| warmup / p50_ms | 0.662 |
| warmup / p95_ms | 1.075 |
| warmup / p99_ms | 1.403 |
| warmup / p99_9_ms | 15.187 |
| measured / completed | 5000 |
| measured / checked | 5000 |
| measured / bad | 0 |
| measured / achieved_rps | 500.0 |
| measured / observed_duration_s | 10 |
| measured / p50_ms | 0.686 |
| measured / p95_ms | 1.171 |
| measured / p99_ms | 2.064 |
| measured / p99_9_ms | 20.769 |
| peak_rss_mb | 5.53 |
<!-- test:wrk2-portable-cpp:end -->

<!-- test:wrk2-portable-go:start -->
### wrk2-portable-go
_Updated 2026-12-19T12:31:31._

| metric | value |
| --- | --- |
| driver | portable-open-loop |
| host | win32 |
| server | go |
| status | complete |
| offered_rps | 500 |
| duration_s | 10 |
| connections | 16 |
| warmup / completed | 2000 |
| warmup / checked | 2000 |
| warmup / bad | 0 |
| warmup / achieved_rps | 500.0 |
| warmup / observed_duration_s | 4 |
| warmup / p50_ms | 0.795 |
| warmup / p95_ms | 1.346 |
| warmup / p99_ms | 2.116 |
| warmup / p99_9_ms | 23.24 |
| measured / completed | 5000 |
| measured / checked | 5000 |
| measured / bad | 0 |
| measured / achieved_rps | 500.0 |
| measured / observed_duration_s | 10 |
| measured / p50_ms | 0.699 |
| measured / p95_ms | 1.185 |
| measured / p99_ms | 1.599 |
| measured / p99_9_ms | 5.87 |
| peak_rss_mb | 51.46 |
<!-- test:wrk2-portable-go:end -->

<!-- test:wrk2-portable-js:start -->
### wrk2-portable-js
_Updated 2026-12-19T12:31:46._

| metric | value |
| --- | --- |
| driver | portable-open-loop |
| host | win32 |
| server | js |
| status | complete |
| offered_rps | 500 |
| duration_s | 10 |
| connections | 16 |
| warmup / completed | 2000 |
| warmup / checked | 2000 |
| warmup / bad | 0 |
| warmup / achieved_rps | 500.0 |
| warmup / observed_duration_s | 4 |
| warmup / p50_ms | 0.729 |
| warmup / p95_ms | 1.276 |
| warmup / p99_ms | 1.761 |
| warmup / p99_9_ms | 18.992 |
| measured / completed | 5000 |
| measured / checked | 5000 |
| measured / bad | 0 |
| measured / achieved_rps | 500.0 |
| measured / observed_duration_s | 10 |
| measured / p50_ms | 0.688 |
| measured / p95_ms | 1.118 |
| measured / p99_ms | 1.512 |
| measured / p99_9_ms | 13.473 |
| peak_rss_mb | 67.46 |
<!-- test:wrk2-portable-js:end -->

<!-- test:wrk2-portable-python:start -->
### wrk2-portable-python
_Updated 2026-12-19T12:32:00._

| metric | value |
| --- | --- |
| driver | portable-open-loop |
| host | win32 |
| server | python |
| status | complete |
| offered_rps | 500 |
| duration_s | 10 |
| connections | 16 |
| warmup / completed | 2000 |
| warmup / checked | 2000 |
| warmup / bad | 0 |
| warmup / achieved_rps | 500.0 |
| warmup / observed_duration_s | 4 |
| warmup / p50_ms | 0.833 |
| warmup / p95_ms | 1.547 |
| warmup / p99_ms | 1.992 |
| warmup / p99_9_ms | 15.467 |
| measured / completed | 5000 |
| measured / checked | 5000 |
| measured / bad | 0 |
| measured / achieved_rps | 500.0 |
| measured / observed_duration_s | 10 |
| measured / p50_ms | 0.694 |
| measured / p95_ms | 1.217 |
| measured / p99_ms | 1.589 |
| measured / p99_9_ms | 17.649 |
| peak_rss_mb | 26.86 |
<!-- test:wrk2-portable-python:end -->

<!-- test:memtier-portable-pipeline-1:start -->
### memtier-portable-pipeline-1
_Updated 2026-12-27T14:30:36._

Host: win32; driver: portable RESP2 client; pipeline: 1; repetitions: 3

Each sample uses an isolated Redis instance and verifies all 256 operations and final keys. Timing covers the client process; build and Redis startup are excluded.

| language | status | median_ms | best_ms | p95_ms | peak_rss_mb | sets | gets | keys_verified | runs | note |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| cp3 | pass | 116.225 | 107.832 | 426.478 | 12.150 | 64 | 192 | 64 | 3 |  |
| cpp | pass | 100.568 | 89.037 | 172.454 | 5.920 | 64 | 192 | 64 | 3 |  |
| go | pass | 102.770 | 96.381 | 184.624 | 7.370 | 64 | 192 | 64 | 3 |  |
| js | pass | 166.209 | 163.898 | 192.585 | 63.090 | 64 | 192 | 64 | 3 |  |
| python | pass | 151.309 | 129.289 | 155.656 | 14.020 | 64 | 192 | 64 | 3 |  |
<!-- test:memtier-portable-pipeline-1:end -->

<!-- test:wrk2-portable-plain:start -->
### wrk2-portable-plain
_Updated 2026-12-27T14:29:46._

Portable HTTP, 500 offered requests/s, 16 connections, 1s warmup, 2s measured, 3 trials. Medians of per-trial measurements. Latency includes scheduling delay.

| server | status | runs | achieved_rps | p50_ms | p95_ms | p99_ms | p99_9_ms |
| --- | --- | --- | --- | --- | --- | --- | --- |
| cp3 | pass | 3 | 500.000 | 0.943 | 1.675 | 14.089 | 24.987 |
| cpp | pass | 3 | 500.000 | 0.835 | 1.470 | 17.263 | 25.815 |
| go | pass | 3 | 500.000 | 0.777 | 1.387 | 15.481 | 25.719 |
| js | pass | 3 | 500.000 | 0.906 | 1.649 | 15.714 | 25.274 |
| python | pass | 3 | 500.000 | 1.031 | 1.815 | 13.824 | 25.110 |
<!-- test:wrk2-portable-plain:end -->

<!-- latest-by-test:end -->
