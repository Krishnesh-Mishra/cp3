# Industry benchmark results

## Latest results by test

<!-- latest-by-test:start -->
<!-- test:tech-empower-plain:start -->
### tech-empower-plain
_Updated 2026-12-18T20:59:15._

Load: k6; duration: 4s; concurrency: 20

| language | variant | route | path | status | rps | requests | errors | p50_ms | p95_ms | boot_ms | peak_rss_mb | binary_kb | build_ms | attempts | successful_runs |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| cpp | plain | plaintext | /plaintext | ok | 6823.355096980534 | 27304 | 0 | 15.001499996287748 | 16.578500013565645 | 237.5707000028342 | 7.171875 | 38.013671875 | 7762.670800002525 | 1 | 1 |
| rust | plain | plaintext | /plaintext | ok | 5389.183087582939 | 21584 | 0 | 14.937849991838448 | 25.65090000280179 | 284.5374000025913 | 7.328125 | 872.5 | 3163.764600001741 | 1 | 1 |
| go | plain | plaintext | /plaintext | ok | 42704.01163963328 | 170886 | 0 | 0.12680000509135425 | 0.2806999837048352 | 624.4287999870721 | 59.44921875 | 6207.0 | 6112.394099996891 | 1 | 1 |
| js | plain | plaintext | /plaintext | ok | 14508.623747406238 | 58051 | 0 | 0.2539999986765906 | 0.34180001239292324 | 203.38200000696816 | 73.609375 | - | - | 1 | 1 |
| java | plain | plaintext | /plaintext | ok | 28803.4437550332 | 115230 | 0 | 0.3409999917494133 | 0.5246999789960682 | 397.2265000047628 | 357.0 | 4.5947265625 | 1044.0881999966223 | 1 | 1 |
| cp3 | plain | plaintext | /plaintext | ok | 38988.0785087215 | 155992 | 0 | 0.18890001229010522 | 0.24690001737326384 | 1260.101299994858 | 26.0859375 | 8168.5 | 26416.62209999049 | 1 | 1 |
| cpp-drogon | drogon | plaintext | /plaintext | ok | 32589.943110711058 | 130429 | 0 | 0.23925000277813524 | 0.3603999793995172 | 886.2260000023525 | 20.33203125 | 10228.013671875 | 13457.211400003871 | 1 | 1 |
| rust-axum | axum | plaintext | /plaintext | ok | 53121.99329895298 | 212561 | 0 | 0.10124999971594661 | 0.1765000051818788 | 442.9812999733258 | 10.26953125 | 2370.0 | 63742.82410001615 | 1 | 1 |
| go-gin | gin | plaintext | /plaintext | ok | 45755.56658692902 | 183064 | 0 | 0.1484500098740682 | 0.2557000261731446 | 289.5788000023458 | 71.7734375 | 15658.0 | 2695.0448999996297 | 1 | 1 |
| js-express | express | plaintext | /plaintext | ok | 21377.448857983196 | 85550 | 0 | 0.41894998867064714 | 0.6590999837499112 | 804.984600021271 | 65.7109375 | - | 4707.531299995026 | 1 | 1 |
<!-- test:tech-empower-plain:end -->

<!-- test:tech-empower-postgres:start -->
### tech-empower-postgres
_Updated 2026-12-18T20:59:15._

Load: k6; duration: 4s; concurrency: 20

| language | variant | route | path | status | rps | requests | errors | p50_ms | p95_ms | boot_ms | peak_rss_mb | binary_kb | build_ms | attempts | successful_runs |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| cpp | postgres-db | db | /db | ok | 6776.411381942407 | 27120 | 0 | 13.710799990803935 | 21.7527000058908 | 262.95920001575723 | 9.2890625 | 116.513671875 | 4609.562400000868 | 1 | 1 |
| cpp | postgres-queries | queries | /queries?queries=20 | ok | 642.9865916027633 | 2600 | 0 | 13.710799990803935 | 21.7527000058908 | 262.95920001575723 | 9.2890625 | 116.513671875 | 4609.562400000868 | 1 | 1 |
| cpp | postgres-fortunes | fortunes | /fortunes | ok | 2072.5439287601894 | 8305 | 0 | 13.710799990803935 | 21.7527000058908 | 262.95920001575723 | 9.2890625 | 116.513671875 | 4609.562400000868 | 1 | 1 |
| cpp | postgres-updates | updates | /updates?queries=20 | ok | 117.63258445730303 | 488 | 0 | 13.710799990803935 | 21.7527000058908 | 262.95920001575723 | 9.2890625 | 116.513671875 | 4609.562400000868 | 1 | 1 |
| rust | postgres-db | db | /db | ok | 5369.583242382737 | 21490 | 0 | 15.249800009769388 | 27.48700001393445 | 348.77829998731613 | 9.01953125 | 913.5 | 3680.0211999798194 | 1 | 1 |
| rust | postgres-queries | queries | /queries?queries=20 | ok | 634.0843425635315 | 2551 | 0 | 15.249800009769388 | 27.48700001393445 | 348.77829998731613 | 9.01953125 | 913.5 | 3680.0211999798194 | 1 | 1 |
| rust | postgres-fortunes | fortunes | /fortunes | ok | 4964.1834290510515 | 19870 | 0 | 15.249800009769388 | 27.48700001393445 | 348.77829998731613 | 9.01953125 | 913.5 | 3680.0211999798194 | 1 | 1 |
| rust | postgres-updates | updates | /updates?queries=20 | ok | 242.80932855709818 | 986 | 0 | 15.249800009769388 | 27.48700001393445 | 348.77829998731613 | 9.01953125 | 913.5 | 3680.0211999798194 | 1 | 1 |
| go | postgres-db | db | /db | ok | 10575.964069262305 | 42319 | 0 | 0.8932000055210665 | 1.0842000192496926 | 622.2339000087231 | 59.87109375 | 6282.5 | 2631.8157999776304 | 1 | 1 |
| go | postgres-queries | queries | /queries?queries=20 | ok | 704.4780467712271 | 2834 | 0 | 0.8932000055210665 | 1.0842000192496926 | 622.2339000087231 | 59.87109375 | 6282.5 | 2631.8157999776304 | 1 | 1 |
| go | postgres-fortunes | fortunes | /fortunes | ok | 8203.572125805631 | 32831 | 0 | 0.8932000055210665 | 1.0842000192496926 | 622.2339000087231 | 59.87109375 | 6282.5 | 2631.8157999776304 | 1 | 1 |
| go | postgres-updates | updates | /updates?queries=20 | ok | 222.01666762472308 | 903 | 0 | 0.8932000055210665 | 1.0842000192496926 | 622.2339000087231 | 59.87109375 | 6282.5 | 2631.8157999776304 | 1 | 1 |
| js | postgres-db | db | /db | ok | 5557.547870940643 | 22240 | 0 | 1.1473000049591064 | 2.1763000113423914 | 188.96090000635013 | 94.5859375 | - | - | 1 | 1 |
| js | postgres-queries | queries | /queries?queries=20 | ok | 631.5031423810265 | 2539 | 0 | 1.1473000049591064 | 2.1763000113423914 | 188.96090000635013 | 94.5859375 | - | - | 1 | 1 |
| js | postgres-fortunes | fortunes | /fortunes | ok | 5785.921214839598 | 23160 | 0 | 1.1473000049591064 | 2.1763000113423914 | 188.96090000635013 | 94.5859375 | - | - | 1 | 1 |
| js | postgres-updates | updates | /updates?queries=20 | ok | 273.98679216115903 | 1112 | 0 | 1.1473000049591064 | 2.1763000113423914 | 188.96090000635013 | 94.5859375 | - | - | 1 | 1 |
| java | postgres-db | db | /db | ok | 9790.807152312327 | 39178 | 0 | 1.0507999977562577 | 1.6434999997727573 | 243.03059998783283 | 403.7734375 | 11.076171875 | 809.5583000103943 | 1 | 1 |
| java | postgres-queries | queries | /queries?queries=20 | ok | 791.6187458603952 | 3181 | 0 | 1.0507999977562577 | 1.6434999997727573 | 243.03059998783283 | 403.7734375 | 11.076171875 | 809.5583000103943 | 1 | 1 |
| java | postgres-fortunes | fortunes | /fortunes | ok | 11794.26866524244 | 47190 | 0 | 1.0507999977562577 | 1.6434999997727573 | 243.03059998783283 | 403.7734375 | 11.076171875 | 809.5583000103943 | 1 | 1 |
| java | postgres-updates | updates | /updates?queries=20 | ok | 241.70382391202023 | 982 | 0 | 1.0507999977562577 | 1.6434999997727573 | 243.03059998783283 | 403.7734375 | 11.076171875 | 809.5583000103943 | 1 | 1 |
| cp3 | postgres-db | db | /db | ok | 11275.571590857744 | 45118 | 0 | 1.3552000018535182 | 2.2720999841112643 | 859.0657000022475 | 30.16796875 | 9207.0 | 33162.19339999952 | 1 | 1 |
| cp3 | postgres-queries | queries | /queries?queries=20 | ok | 855.8363125777778 | 3442 | 0 | 1.3552000018535182 | 2.2720999841112643 | 859.0657000022475 | 30.16796875 | 9207.0 | 33162.19339999952 | 1 | 1 |
| cp3 | postgres-fortunes | fortunes | /fortunes | ok | 8176.876605549737 | 32724 | 0 | 1.3552000018535182 | 2.2720999841112643 | 859.0657000022475 | 30.16796875 | 9207.0 | 33162.19339999952 | 1 | 1 |
| cp3 | postgres-updates | updates | /updates?queries=20 | ok | 300.2672526463455 | 1218 | 0 | 1.3552000018535182 | 2.2720999841112643 | 859.0657000022475 | 30.16796875 | 9207.0 | 33162.19339999952 | 1 | 1 |
| cpp-drogon | postgres-db | db | /db | ok | 11828.658699633823 | 47328 | 0 | 0.8863000111887231 | 1.1002999963238835 | 901.7512999998871 | 24.33203125 | 10339.513671875 | 12955.196299997624 | 1 | 1 |
| cpp-drogon | postgres-queries | queries | /queries?queries=20 | ok | 847.8923473630623 | 3404 | 0 | 0.8863000111887231 | 1.1002999963238835 | 901.7512999998871 | 24.33203125 | 10339.513671875 | 12955.196299997624 | 1 | 1 |
| cpp-drogon | postgres-fortunes | fortunes | /fortunes | ok | 10978.8827766524 | 43929 | 0 | 0.8863000111887231 | 1.1002999963238835 | 901.7512999998871 | 24.33203125 | 10339.513671875 | 12955.196299997624 | 1 | 1 |
| cpp-drogon | postgres-updates | updates | /updates?queries=20 | ok | 306.104922004219 | 1240 | 0 | 0.8863000111887231 | 1.1002999963238835 | 901.7512999998871 | 24.33203125 | 10339.513671875 | 12955.196299997624 | 1 | 1 |
| rust-axum | postgres-db | db | /db | ok | 3803.4145955704143 | 15227 | 0 | 2.0905499841319397 | 3.2669999927747995 | 470.29830000246875 | 19.20703125 | 5278.0 | 62397.81620001304 | 1 | 1 |
| rust-axum | postgres-queries | queries | /queries?queries=20 | ok | 282.6212692105435 | 1142 | 0 | 2.0905499841319397 | 3.2669999927747995 | 470.29830000246875 | 19.20703125 | 5278.0 | 62397.81620001304 | 1 | 1 |
| rust-axum | postgres-fortunes | fortunes | /fortunes | ok | 4552.6576794756675 | 18230 | 0 | 2.0905499841319397 | 3.2669999927747995 | 470.29830000246875 | 19.20703125 | 5278.0 | 62397.81620001304 | 1 | 1 |
| rust-axum | postgres-updates | updates | /updates?queries=20 | ok | 57.59184868010521 | 240 | 0 | 2.0905499841319397 | 3.2669999927747995 | 470.29830000246875 | 19.20703125 | 5278.0 | 62397.81620001304 | 1 | 1 |
| go-gin | postgres-db | db | /db | ok | 10183.463259072065 | 40754 | 0 | 2.031850002822466 | 3.7094999861437827 | 320.7172999973409 | 84.984375 | 20363.5 | 6161.548400006723 | 1 | 1 |
| go-gin | postgres-queries | queries | /queries?queries=20 | ok | 758.0120378783968 | 3045 | 0 | 2.031850002822466 | 3.7094999861437827 | 320.7172999973409 | 84.984375 | 20363.5 | 6161.548400006723 | 1 | 1 |
| go-gin | postgres-fortunes | fortunes | /fortunes | ok | 10221.483974786355 | 40911 | 0 | 2.031850002822466 | 3.7094999861437827 | 320.7172999973409 | 84.984375 | 20363.5 | 6161.548400006723 | 1 | 1 |
| go-gin | postgres-updates | updates | /updates?queries=20 | ok | 246.11629352811659 | 997 | 0 | 2.031850002822466 | 3.7094999861437827 | 320.7172999973409 | 84.984375 | 20363.5 | 6161.548400006723 | 1 | 1 |
| js-express | postgres-db | db | /db | ok | 2916.1344471417647 | 11670 | 0 | 4.263600014382973 | 8.511299995006993 | 2590.124000009382 | 69.0390625 | - | 5549.789300013799 | 1 | 1 |
| js-express | postgres-queries | queries | /queries?queries=20 | ok | 170.9510610157543 | 695 | 0 | 4.263600014382973 | 8.511299995006993 | 2590.124000009382 | 69.0390625 | - | 5549.789300013799 | 1 | 1 |
| js-express | postgres-fortunes | fortunes | /fortunes | ok | 3210.014786597328 | 12853 | 0 | 4.263600014382973 | 8.511299995006993 | 2590.124000009382 | 69.0390625 | - | 5549.789300013799 | 1 | 1 |
| js-express | postgres-updates | updates | /updates?queries=20 | ok | 111.7861065804473 | 463 | 0 | 4.263600014382973 | 8.511299995006993 | 2590.124000009382 | 69.0390625 | - | 5549.789300013799 | 1 | 1 |
<!-- test:tech-empower-postgres:end -->

<!-- test:tech-empower-cache:start -->
### tech-empower-cache
_Updated 2026-12-18T20:59:15._

Load: k6; duration: 4s; concurrency: 20

| language | variant | route | path | status | rps | requests | errors | p50_ms | p95_ms | boot_ms | peak_rss_mb | binary_kb | build_ms | attempts | successful_runs |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| cpp | cache | cached-queries | /cached-queries?queries=20 | ok | 548.272045026369 | 2204 | 0 | 2.4317000061273575 | 24.91330000339076 | 248.1502000009641 | 8.16015625 | 102.013671875 | 5085.34800002235 | 1 | 1 |
| rust | cache | cached-queries | /cached-queries?queries=20 | ok | 258.16610263755337 | 1045 | 0 | 6.133000002591871 | 29.6706999943126 | 327.76539999758825 | 7.29296875 | 904.0 | 2871.4532000012696 | 1 | 1 |
| go | cache | cached-queries | /cached-queries?queries=20 | ok | 658.6696403783025 | 2651 | 0 | 1.2642999936360866 | 1.6934000013861805 | 939.981200004695 | 57.046875 | 6260.0 | 4616.897200001404 | 1 | 1 |
| js | cache | cached-queries | /cached-queries?queries=20 | ok | 493.4375174105932 | 1983 | 0 | 1.4605000178562477 | 2.664700004970655 | 191.38369997381233 | 81.390625 | - | - | 1 | 1 |
| java | cache | cached-queries | /cached-queries?queries=20 | ok | 799.1997240468983 | 3208 | 0 | 1.8912999948952347 | 4.23439999576658 | 242.2861999948509 | 190.98828125 | 8.8193359375 | 919.6265999926254 | 1 | 1 |
| cp3 | cache | cached-queries | /cached-queries?queries=20 | ok | 816.0891376346273 | 3280 | 0 | 0.8564000017940998 | 1.2663000088650733 | 866.6334000008646 | 29.0078125 | 9592.5 | 32985.19579999265 | 1 | 1 |
| cpp-drogon | drogon | cached-queries | /cached-queries?queries=20 | ok | 89.61476692464134 | 379 | 0 | 1.4942999987397343 | 1.9879000028595328 | 850.9578999946825 | 22.21875 | 10319.513671875 | 13021.986500010826 | 1 | 1 |
| rust-axum | axum | cached-queries | /cached-queries?queries=20 | ok | 831.3880123708744 | 3339 | 0 | 1.6935500025283545 | 4.275700019206852 | 618.1278000003658 | 17.19921875 | 5225.0 | 55997.77859999449 | 1 | 1 |
| go-gin | gin | cached-queries | /cached-queries?queries=20 | ok | 687.8175370378793 | 2764 | 0 | 2.0034000044688582 | 2.599500003270805 | 288.61680001136847 | 75.3125 | 20345.5 | 2555.7619000028353 | 1 | 1 |
| js-express | express | cached-queries | /cached-queries?queries=20 | ok | 814.1577688191437 | 3277 | 0 | 1.5423000004375353 | 4.405399988172576 | 3040.672499977518 | 103.0 | - | 3612.8067999961786 | 1 | 1 |
<!-- test:tech-empower-cache:end -->

<!-- test:benchmarks-game-small-binary-trees:start -->
### benchmarks-game-small-binary-trees
_Updated 2026-12-19T12:21:07._

Host: win32; profile: small; repetitions: 3; arguments: `["10"]`

Input SHA-256: `none`  
Output oracle SHA-256: `b7f92c56b5d8aeb0a4d698842d1d87a57b4909865c3c84e5e10313e16663c3cb`

Wall time includes process startup and output. Build time is excluded. Every sample is checked against the pinned oracle.

| language | status | median_ms | best_ms | p95_ms | peak_rss_mb | runs | note |
| --- | --- | --- | --- | --- | --- | --- | --- |
| cp3 | pass | 177.489 | 22.317 | 414.49 | 11.5 | 3 |  |
| cpp | pass | 19.542 | 18.098 | 61.614 | 5.29 | 3 |  |
| go | pass | 11.408 | 11.402 | 230.68 | 8.54 | 3 |  |
| js | pass | 64.795 | 60.14 | 65.62 | 40.66 | 3 |  |
| python | pass | 67.71 | 58.079 | 74.117 | 11.86 | 3 |  |
<!-- test:benchmarks-game-small-binary-trees:end -->

<!-- test:benchmarks-game-small-fannkuch-redux:start -->
### benchmarks-game-small-fannkuch-redux
_Updated 2026-12-19T12:21:21._

Host: win32; profile: small; repetitions: 3; arguments: `["7"]`

Input SHA-256: `none`  
Output oracle SHA-256: `2dc0a3cd4a547ba69389f97f3b447bd4d487fe6216c3cacd2f9bf8c908dc127f`

Wall time includes process startup and output. Build time is excluded. Every sample is checked against the pinned oracle.

| language | status | median_ms | best_ms | p95_ms | peak_rss_mb | runs | note |
| --- | --- | --- | --- | --- | --- | --- | --- |
| cp3 | pass | 217.155 | 21.564 | 545.14 | 10.99 | 3 |  |
| cpp | pass | 13.108 | 11.556 | 57.853 | 5.28 | 3 |  |
| go | pass | 14.192 | 12.83 | 237.919 | 6.25 | 3 |  |
| js | pass | 66.769 | 63.687 | 73.496 | 38.53 | 3 |  |
| python | pass | 61.669 | 59.041 | 61.876 | 11.77 | 3 |  |
<!-- test:benchmarks-game-small-fannkuch-redux:end -->

<!-- test:benchmarks-game-small-n-body:start -->
### benchmarks-game-small-n-body
_Updated 2026-12-19T12:21:34._

Host: win32; profile: small; repetitions: 3; arguments: `["1000"]`

Input SHA-256: `none`  
Output oracle SHA-256: `76de83d6d51a74f82828547423f516e7815cfe8cfea6290a2831aa173f806de7`

Wall time includes process startup and output. Build time is excluded. Every sample is checked against the pinned oracle.

| language | status | median_ms | best_ms | p95_ms | peak_rss_mb | runs | note |
| --- | --- | --- | --- | --- | --- | --- | --- |
| cp3 | pass | 202.558 | 23.195 | 371.281 | 11.04 | 3 |  |
| cpp | pass | 12.371 | 12.175 | 51.823 | 5.27 | 3 |  |
| go | pass | 9.291 | 8.885 | 230.431 | 6.23 | 3 |  |
| js | pass | 58.147 | 57.636 | 73.684 | 37.63 | 3 |  |
| python | pass | 60.115 | 57.896 | 61.405 | 11.81 | 3 |  |
<!-- test:benchmarks-game-small-n-body:end -->

<!-- test:benchmarks-game-small-spectral-norm:start -->
### benchmarks-game-small-spectral-norm
_Updated 2026-12-19T12:21:49._

Host: win32; profile: small; repetitions: 3; arguments: `["100"]`

Input SHA-256: `none`  
Output oracle SHA-256: `a95e11fa07f7b196ef488e73f67afbbbc16cf6a2c6de5f8d54ea49821fe604e6`

Wall time includes process startup and output. Build time is excluded. Every sample is checked against the pinned oracle.

| language | status | median_ms | best_ms | p95_ms | peak_rss_mb | runs | note |
| --- | --- | --- | --- | --- | --- | --- | --- |
| cp3 | pass | 187.615 | 25.117 | 433.95 | 11.04 | 3 |  |
| cpp | pass | 11.953 | 11.235 | 56.484 | 5.3 | 3 |  |
| go | pass | 10.689 | 9.699 | 222.767 | 6.18 | 3 |  |
| js | pass | 68.151 | 63.58 | 75.782 | 40.4 | 3 |  |
| python | pass | 110.801 | 107.255 | 129.297 | 11.56 | 3 |  |
<!-- test:benchmarks-game-small-spectral-norm:end -->

<!-- test:benchmarks-game-small-mandelbrot:start -->
### benchmarks-game-small-mandelbrot
_Updated 2026-12-19T12:31:18._

Host: win32; profile: small; repetitions: 3; arguments: `["200"]`

Input SHA-256: `none`  
Output oracle SHA-256: `97610473750700638fc63d13cfa49d339b67c18e7f26b3f9c9acb61e746472d5`

Wall time includes process startup and output. Build time is excluded. Every sample is checked against the pinned oracle.

| language | status | median_ms | best_ms | p95_ms | peak_rss_mb | runs | note |
| --- | --- | --- | --- | --- | --- | --- | --- |
| cp3 | pass | 58.988 | 26.189 | 268.164 | 11.04 | 3 |  |
| cpp | pass | 41.256 | 40.892 | 74.761 | 5.27 | 3 |  |
| go | pass | 17.774 | 13.21 | 250.959 | 6.19 | 3 |  |
| js | pass | 85.02 | 84.062 | 100.963 | 54.52 | 3 |  |
| python | pass | 276.249 | 213.434 | 291.902 | 11.66 | 3 |  |
<!-- test:benchmarks-game-small-mandelbrot:end -->

<!-- test:benchmarks-game-small-pidigits:start -->
### benchmarks-game-small-pidigits
_Updated 2026-12-19T12:24:34._

Host: win32; profile: small; repetitions: 3; arguments: `["30"]`

Input SHA-256: `none`  
Output oracle SHA-256: `dbf95cc20ad23ff1a385d30436f0c63b5ae7f41bb1003cf204f5e4888b74a39c`

Wall time includes process startup and output. Build time is excluded. Every sample is checked against the pinned oracle.

| language | status | median_ms | best_ms | p95_ms | peak_rss_mb | runs | note |
| --- | --- | --- | --- | --- | --- | --- | --- |
| cp3 | pass | 157.283 | 15.397 | 532.555 | 11.07 | 3 |  |
| cpp | pass | 10.991 | 10.633 | 63.075 | 5.89 | 3 |  |
| go | pass | 7.497 | 6.865 | 243.432 | 6.28 | 3 |  |
| js | pass | 44.193 | 42.033 | 56.05 | 35.18 | 3 |  |
| python | pass | 30.013 | 27.908 | 39.255 | 11.58 | 3 |  |
<!-- test:benchmarks-game-small-pidigits:end -->

<!-- test:benchmarks-game-small-fasta:start -->
### benchmarks-game-small-fasta
_Updated 2026-12-19T12:22:38._

Host: win32; profile: small; repetitions: 3; arguments: `["1000"]`

Input SHA-256: `none`  
Output oracle SHA-256: `62d1e8d0df7938d2aefda9a37887e0389231ea72c099c29a51afb6edca1bdc73`

Wall time includes process startup and output. Build time is excluded. Every sample is checked against the pinned oracle.

| language | status | median_ms | best_ms | p95_ms | peak_rss_mb | runs | note |
| --- | --- | --- | --- | --- | --- | --- | --- |
| cp3 | pass | 213.875 | 40.577 | 535.484 | 11.21 | 3 |  |
| cpp | pass | 16.534 | 16.341 | 46.234 | 5.22 | 3 |  |
| go | pass | 14.158 | 13.748 | 241.14 | 6.28 | 3 |  |
| js | pass | 80.412 | 73.77 | 82.322 | 39.86 | 3 |  |
| python | pass | 53.475 | 49.401 | 57.087 | 11.8 | 3 |  |
<!-- test:benchmarks-game-small-fasta:end -->

<!-- test:benchmarks-game-small-k-nucleotide:start -->
### benchmarks-game-small-k-nucleotide
_Updated 2026-12-19T12:22:57._

Host: win32; profile: small; repetitions: 3; arguments: `[]`

Input SHA-256: `62d1e8d0df7938d2aefda9a37887e0389231ea72c099c29a51afb6edca1bdc73`  
Output oracle SHA-256: `baa63c46addb89c63e68ea0055952847fbccf450e89997b2b62234c90e66f500`

Wall time includes process startup and output. Build time is excluded. Every sample is checked against the pinned oracle.

| language | status | median_ms | best_ms | p95_ms | peak_rss_mb | runs | note |
| --- | --- | --- | --- | --- | --- | --- | --- |
| cp3 | pass | 224.871 | 30.906 | 516.605 | 12.18 | 3 |  |
| cpp | pass | 17.307 | 14.995 | 53.9 | 5.4 | 3 |  |
| go | pass | 13.713 | 12.309 | 185.434 | 7.34 | 3 |  |
| js | pass | 95.484 | 91.62 | 97.847 | 44.99 | 3 |  |
| python | pass | 90.944 | 82.148 | 100.573 | 12.61 | 3 |  |
<!-- test:benchmarks-game-small-k-nucleotide:end -->

<!-- test:benchmarks-game-small-reverse-complement:start -->
### benchmarks-game-small-reverse-complement
_Updated 2026-12-19T12:23:14._

Host: win32; profile: small; repetitions: 3; arguments: `[]`

Input SHA-256: `62d1e8d0df7938d2aefda9a37887e0389231ea72c099c29a51afb6edca1bdc73`  
Output oracle SHA-256: `549dcdcc7df2685145e6cbdfd682469bd9c12ff1beec93c270f8ba447acd4855`

Wall time includes process startup and output. Build time is excluded. Every sample is checked against the pinned oracle.

| language | status | median_ms | best_ms | p95_ms | peak_rss_mb | runs | note |
| --- | --- | --- | --- | --- | --- | --- | --- |
| cp3 | pass | 236.329 | 28.358 | 480.454 | 11.68 | 3 |  |
| cpp | pass | 24.201 | 22.826 | 76.083 | 5.27 | 3 |  |
| go | pass | 16.334 | 8.982 | 274.813 | 6.27 | 3 |  |
| js | pass | 106.081 | 95.375 | 118.218 | 41.08 | 3 |  |
| python | pass | 59.777 | 55.616 | 61.854 | 11.75 | 3 |  |
<!-- test:benchmarks-game-small-reverse-complement:end -->

<!-- test:benchmarks-game-small-regex-redux:start -->
### benchmarks-game-small-regex-redux
_Updated 2026-12-19T12:23:39._

Host: win32; profile: small; repetitions: 3; arguments: `[]`

Input SHA-256: `62d1e8d0df7938d2aefda9a37887e0389231ea72c099c29a51afb6edca1bdc73`  
Output oracle SHA-256: `9f417691b946e86f2a86df4340c17f8b5c7bd5f977df525072c66c89b8a656f1`

Wall time includes process startup and output. Build time is excluded. Every sample is checked against the pinned oracle.

| language | status | median_ms | best_ms | p95_ms | peak_rss_mb | runs | note |
| --- | --- | --- | --- | --- | --- | --- | --- |
| cp3 | pass | 324.975 | 22.577 | 745.228 | 11.94 | 3 |  |
| cpp | pass | 28.591 | 18.4 | 110.493 | 5.45 | 3 |  |
| go | pass | 18.5 | 13.29 | 381.999 | 6.83 | 3 |  |
| js | pass | 64.914 | 62.482 | 95.796 | 36.0 | 3 |  |
| python | pass | 78.186 | 46.269 | 80.512 | 12.79 | 3 |  |
<!-- test:benchmarks-game-small-regex-redux:end -->

<!-- test:kostya-smoke-base64:start -->
### kostya-smoke-base64
_Updated 2026-12-19T12:26:07._

Host: win32; profile: smoke; repetitions: 3; inputs: `{"bytes": 23, "rounds_each": 11}`

Wall time includes program startup and output; build and oracle validation are excluded.

| language | status | median_ms | best_ms | p95_ms | peak_rss_mb | runs | note |
| --- | --- | --- | --- | --- | --- | --- | --- |
| cp3 | pass | 272.423 | 19.922 | 517.054 | 11.23 | 3 |  |
| cpp | pass | 18.391 | 16.551 | 143.303 | 5.25 | 3 |  |
| go | pass | 13.128 | 9.665 | 427.599 | 6.45 | 3 |  |
| js | pass | 64.44 | 63.527 | 71.67 | 35.52 | 3 |  |
| python | pass | 45.718 | 40.293 | 53.471 | 11.59 | 3 |  |
<!-- test:kostya-smoke-base64:end -->

<!-- test:kostya-smoke-bench-b:start -->
### kostya-smoke-bench-b
_Updated 2026-12-19T12:26:20._

Host: win32; profile: smoke; repetitions: 3; inputs: `{"sha256": "1fcf9ecd7532ff06039d7b44b9d9203b756b107e03cbcc183159b729d9d2e1ff"}`

Wall time includes program startup and output; build and oracle validation are excluded.

| language | status | median_ms | best_ms | p95_ms | peak_rss_mb | runs | note |
| --- | --- | --- | --- | --- | --- | --- | --- |
| cp3 | pass | 202.752 | 20.189 | 283.194 | 11.27 | 3 |  |
| cpp | pass | 13.815 | 12.509 | 108.106 | 5.46 | 3 |  |
| go | pass | 11.497 | 9.84 | 398.435 | 6.39 | 3 |  |
| js | pass | 71.262 | 65.081 | 78.233 | 36.09 | 3 |  |
| python | pass | 38.22 | 27.138 | 45.745 | 11.67 | 3 |  |
<!-- test:kostya-smoke-bench-b:end -->

<!-- test:kostya-smoke-mandel-b:start -->
### kostya-smoke-mandel-b
_Updated 2026-12-19T12:26:20._

Host: win32; profile: smoke; repetitions: 3; inputs: `{"sha256": "274db243d401cd2422d95800efa87bb13404ea376b4d24953e278319b4fa9bdb"}`

Wall time includes program startup and output; build and oracle validation are excluded.

| language | status | median_ms | best_ms | p95_ms | peak_rss_mb | runs | note |
| --- | --- | --- | --- | --- | --- | --- | --- |
| cp3 | pass | 21.301 | 20.795 | 21.543 | 10.42 | 3 |  |
| cpp | pass | 15.302 | 12.853 | 17.678 | 4.97 | 3 |  |
| go | pass | 10.864 | 10.577 | 14.06 | 6.15 | 3 |  |
| js | pass | 52.674 | 50.663 | 58.592 | 36.18 | 3 |  |
| python | pass | 30.526 | 28.522 | 33.554 | 11.81 | 3 |  |
<!-- test:kostya-smoke-mandel-b:end -->

<!-- test:kostya-smoke-json:start -->
### kostya-smoke-json
_Updated 2026-12-19T12:27:05._

Host: win32; profile: smoke; repetitions: 3; inputs: `{"sha256": "c0106d138155040bbdce531441902e756adf5f7e794383bb3bee9589588f27b0", "records": 2}`

Wall time includes program startup and output; build and oracle validation are excluded.

| language | status | median_ms | best_ms | p95_ms | peak_rss_mb | runs | note |
| --- | --- | --- | --- | --- | --- | --- | --- |
| cp3 | pass | 247.36 | 18.757 | 434.562 | 11.43 | 3 |  |
| cpp | pass | 14.065 | 13.173 | 115.174 | 5.51 | 3 |  |
| go | pass | 17.291 | 13.248 | 461.555 | 6.73 | 3 |  |
| js | pass | 54.631 | 49.379 | 58.596 | 36.2 | 3 |  |
| python | pass | 48.976 | 45.057 | 49.968 | 13.29 | 3 |  |
<!-- test:kostya-smoke-json:end -->

<!-- test:kostya-smoke-matmul:start -->
### kostya-smoke-matmul
_Updated 2026-12-19T12:27:17._

Host: win32; profile: smoke; repetitions: 3; inputs: `{"size": 11, "effective_size": 10}`

Wall time includes program startup and output; build and oracle validation are excluded.

| language | status | median_ms | best_ms | p95_ms | peak_rss_mb | runs | note |
| --- | --- | --- | --- | --- | --- | --- | --- |
| cp3 | pass | 157.855 | 23.681 | 367.501 | 11.56 | 3 |  |
| cpp | pass | 17.058 | 13.303 | 96.925 | 5.29 | 3 |  |
| go | pass | 12.028 | 11.679 | 439.91 | 6.58 | 3 |  |
| js | pass | 53.735 | 52.065 | 60.653 | 40.82 | 3 |  |
| python | pass | 111.695 | 101.88 | 115.818 | 12.9 | 3 |  |
<!-- test:kostya-smoke-matmul:end -->

<!-- test:kostya-smoke-primes:start -->
### kostya-smoke-primes
_Updated 2026-12-19T12:27:29._

Host: win32; profile: smoke; repetitions: 3; inputs: `{"limit": 100, "prefix": 2}`

Wall time includes program startup and output; build and oracle validation are excluded.

| language | status | median_ms | best_ms | p95_ms | peak_rss_mb | runs | note |
| --- | --- | --- | --- | --- | --- | --- | --- |
| cp3 | pass | 194.684 | 33.246 | 406.295 | 11.22 | 3 |  |
| cpp | pass | 14.324 | 13.761 | 99.911 | 5.25 | 3 |  |
| go | pass | 11.121 | 9.075 | 381.255 | 6.29 | 3 |  |
| js | pass | 47.964 | 45.238 | 51.215 | 35.52 | 3 |  |
| python | pass | 28.881 | 27.835 | 32.913 | 11.86 | 3 |  |
<!-- test:kostya-smoke-primes:end -->

<!-- test:nativejson-check:start -->
### nativejson-check
_Updated 2026-12-19T06:02:56._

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
| host | Linux-6.6.114.1-microsoft-standard-WSL2-x86_64-with-glibc2.43 |
| oracle_compatibility | deleted unused ill-formed GenericStringRef assignment in scratch include |
| not_measured | ["SAX round-trip", "SAX UTF-8/UTF-16 statistics", "standalone jsonstat code size", "allocation counts", "RSS"] |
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
_Updated 2026-12-19T12:25:55._

Host: win32; profile: performance; repetitions: 3; arguments: `["10000"]`

Input SHA-256: `none`  
Output oracle SHA-256: `bdfa7b6c756d96492f472f97aee9cc139bee954d271eacedfd7ace5d2875f06c`

Wall time includes process startup and output. Build time is excluded. Every sample is checked against the pinned oracle.

| language | status | median_ms | best_ms | p95_ms | peak_rss_mb | runs | note |
| --- | --- | --- | --- | --- | --- | --- | --- |
| cp3 | pass | 1609.527 | 1036.827 | 1941.518 | 12.45 | 3 |  |
| cpp | pass | 1026.995 | 986.589 | 1125.271 | 6.37 | 3 |  |
| go | pass | 2123.419 | 1875.69 | 2800.632 | 21.48 | 3 |  |
| js | pass | 12015.138 | 11275.063 | 15851.118 | 173.83 | 3 |  |
| python | pass | 4417.221 | 4081.377 | 4664.208 | 13.57 | 3 |  |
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
_Updated 2026-12-19T12:29:47._

Host: win32; repetitions: 3; verified positions: 55563

| language | status | median_ms | best_ms | p95_ms | peak_rss_mb | runs | note |
| --- | --- | --- | --- | --- | --- | --- | --- |
| cp3 | pass | 212.674 | 39.479 | 483.444 | 13.38 | 3 |  |
| cpp | pass | 26.879 | 21.349 | 137.282 | 8.36 | 3 |  |
| go | pass | 53.359 | 51.295 | 408.166 | 20.61 | 3 |  |
| js | pass | 109.34 | 105.225 | 117.903 | 67.12 | 3 |  |
| python | pass | 150.735 | 147.408 | 161.405 | 24.77 | 3 |  |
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
_Updated 2026-12-19T12:35:28._

Host: win32; driver: portable RESP2 client; pipeline: 1; repetitions: 3
Fixture: Redis 8.12.2 Windows x64 MSYS2 build; measured clients were native Windows processes.

Each sample uses an isolated Redis instance and verifies all 256 operations and final keys. Timing covers the client process; build and Redis startup are excluded.

| language | status | median_ms | best_ms | p95_ms | peak_rss_mb | sets | gets | keys_verified | runs | note |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| cp3 | pass | 56.557 | 36.038 | 443.269 | 12.13 | 64 | 192 | 64 | 3 |  |
| cpp | pass | 33.54 | 29.417 | 69.117 | 5.92 | 64 | 192 | 64 | 3 |  |
| go | pass | 44.137 | 29.08 | 156.373 | 7.38 | 64 | 192 | 64 | 3 |  |
| js | pass | 73.362 | 71.252 | 76.136 | 56.25 | 64 | 192 | 64 | 3 |  |
| python | pass | 65.244 | 64.517 | 67.85 | 13.9 | 64 | 192 | 64 | 3 |  |
<!-- test:memtier-portable-pipeline-1:end -->

<!-- latest-by-test:end -->
