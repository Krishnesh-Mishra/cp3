"""http-client-concurrent (python entry) -- stdlib only.

Run: python main.py <port>   (the runner-owned mock server's port)

Workload (identical in every language, see ../README.md):
  REQUESTS=5000 GET /item?i=N requests, in waves of 256 concurrent
  (launch 256, await all, next wave).  chk(N) = (N*31+7) % 1000003;
  the expected body is exactly f"item-{N}-{chk(N)}".  A mismatch or
  any error counts as a failure.  fold = sum(chk(N) for successes)
  % 1000000007.

Output (two lines on full success):
  <success count>
  fold=<fold>
  and, only when there were failures, a third line: ERR <failures>

Mechanism: concurrent.futures.ThreadPoolExecutor(256) + http.client,
one fresh connection per request.  The stdlib has no async HTTP
client, so threads are the python concurrent mechanism (documented
deviation from the async entries; the workload is identical).
"""

import http.client
import sys
from concurrent.futures import ThreadPoolExecutor

REQUESTS = 5000
WAVE = 256
CHK_MOD = 1000003
FOLD_MOD = 1000000007


def chk(n):
    return (n * 31 + 7) % CHK_MOD


def one(port, n):
    conn = http.client.HTTPConnection("127.0.0.1", port, timeout=10)
    try:
        conn.request("GET", f"/item?i={n}", headers={"Connection": "close"})
        resp = conn.getresponse()
        body = resp.read().decode("utf-8", "replace")
        if resp.status == 200 and body == f"item-{n}-{chk(n)}":
            return chk(n)
        return -1
    except (OSError, http.client.HTTPException):
        return -1
    finally:
        conn.close()


def main():
    port = int(sys.argv[1]) if len(sys.argv) > 1 else 8080
    count = 0
    errs = 0
    fold = 0
    with ThreadPoolExecutor(max_workers=WAVE) as pool:
        start = 0
        while start < REQUESTS:
            end = min(start + WAVE, REQUESTS)
            futures = [pool.submit(one, port, n) for n in range(start, end)]
            for fut in futures:
                value = fut.result()
                if value >= 0:
                    count += 1
                    fold = (fold + value) % FOLD_MOD
                else:
                    errs += 1
            start = end
    print(count)
    print(f"fold={fold}")
    if errs:
        print(f"ERR {errs}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
