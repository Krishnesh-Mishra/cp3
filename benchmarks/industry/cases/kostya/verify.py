#!/usr/bin/env python3
"""Build and verify CP3 Kostya entries. No timings are published by this tool."""
import argparse
import base64
from datetime import datetime, timezone
import hashlib
import json
import math
import os
from pathlib import Path
import shutil
import signal
import subprocess
import tempfile
import time
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "runner"))
from industry_results import record_receipt

ROOT = Path(__file__).resolve().parent
PIN = json.loads((ROOT / "upstream.json").read_text())
CASES = ("base64", "bench-b", "mandel-b", "json", "matmul", "primes")
MARKERS = b"@@kostya:start\n@@kostya:stop\n"
# Separate independent official C-oracle receipts go in upstream.json.
SMOKE_BF = {
    "bench-b": ("+++[>++<-]>.", bytes([6])),
    "mandel-b": ("++[>++[>+++<-]<-]>>.+.", bytes([12, 13])),
}


def sha(path):
    fingerprint = hashlib.sha256()
    with path.open("rb") as stream:
        for block in iter(lambda: stream.read(1024 * 1024), b""):
            fingerprint.update(block)
    return fingerprint.hexdigest()


def fletcher(data):
    first = second = 0
    for value in data:
        first = (first + value) % 255
        second = (second + first) % 255
    return (second << 8) | first


def run(argv, cwd, env, seconds):
    """No shell and no network. Kill and reap the local process group on timeout."""
    with subprocess.Popen(
        [str(x) for x in argv], cwd=cwd, env=env, stdout=subprocess.PIPE,
        stderr=subprocess.PIPE, start_new_session=True,
    ) as p:
        try:
            out, err = p.communicate(timeout=seconds)
        except subprocess.TimeoutExpired:
            try:
                os.killpg(p.pid, signal.SIGKILL)
            except ProcessLookupError:
                pass
            p.communicate()
            raise RuntimeError(f"timed out ({seconds:g}s): {argv[0]}") from None
        if p.returncode:
            detail = err[-2000:].decode("utf-8", errors="replace").strip()
            raise RuntimeError(f"exit {p.returncode}: {argv[0]}: {detail}")
        return out, err


def floats(output, expected):
    vals = [float(token) for token in output.split()]
    return len(vals) == len(expected) and all(
        math.isclose(x, y, rel_tol=2e-12, abs_tol=0.0) for x, y in zip(vals, expected)
    )


def upstream_file(upstream, rel):
    f = upstream / rel
    if not f.is_file() or sha(f) != PIN["source_sha256"][rel]:
        raise ValueError(f"{rel} does not match pinned upstream {PIN['commit']}")
    return f


def file_parameters(case, mode, upstream, json_file, work):
    if case in SMOKE_BF:
        if mode == "smoke":
            illustration, output = SMOKE_BF[case]
            f = work / (case + ".b")
            f.write_text(illustration, encoding="ascii")
            return [f], {"sha256": sha(f)}, output
        name = {"bench-b": "bench.b", "mandel-b": "mandel.b"}[case]
        f = upstream_file(upstream, "brainfuck/" + name)
        return [f], {"sha256": sha(f)}, PIN["brainfuck_oracle"][case]
    if case == "json":
        if mode == "smoke":
            f = work / "smoke-coordinates.json"
            f.write_text(json.dumps({"info": "other data", "coordinates": [
                {"name": "abc 12", "y": 10.0, "z": 0.125, "x": -2e-31, "opts": {"1": [1, True]}},
                {"x": -4e-31, "opts": {"1": [1, True]}, "z": 0.375, "name": "xyz 2", "y": 12.0},
            ]}), encoding="utf-8")
        else:
            upstream_file(upstream, "json/generate_json.rb")
            f = json_file
        data = json.loads(f.read_bytes())
        rows = data["coordinates"]
        if not isinstance(rows, list) or not rows or (mode == "official" and len(rows) != 524288):
            raise ValueError("wrong coordinate record count")
        if mode == "official" and data.get("info") != "some info":
            raise ValueError("unexpected info field for upstream generator")
        totals = [0.0, 0.0, 0.0]
        for row in rows:
            for i, key in enumerate("xyz"):
                v = row[key]
                if type(v) not in (int, float) or not math.isfinite(v):
                    raise ValueError(f"invalid numeric coordinate {key}")
                totals[i] += v
            if mode == "official" and (row.get("opts") != {"1": [1, True]}
                    or not isinstance(row.get("name"), str)
                    or not (-1e-29 <= row["x"] <= 0 and 0 <= row["y"] < 1e31 and 0 <= row["z"] < 1)):
                raise ValueError("unexpected coordinate shape/range for upstream generator")
        return [f], {"sha256": sha(f), "records": len(rows)}, [s / len(rows) for s in totals]
    raise AssertionError(case)


def case_parameters(case, mode, upstream, json_file, work):
    if case == "base64":
        n, k = (23, 11) if mode == "smoke" else (131072, 8192)
        source = b"a" * n
        enc = base64.b64encode(source)
        expect = b"encode %s %s %d\ndecode %s %s %d\n" % (
            source[:4], enc[:4], len(enc) * k, enc[:4], source[:4], n * k,
        )
        return [n, k], {"bytes": n, "rounds_each": k}, expect
    if case == "matmul":
        size = 11 if mode == "smoke" else 1500
        mid = size // 2
        n = mid * 2
        # Independent single-cell checker only; the CP3 executable constructs
        # both matrices, transposes the right matrix and computes all cells.
        ans = 0.0
        for k in range(n):
            left = (1.0 / n / n) * (mid - k) * (mid + k)
            right = (2.0 / n / n) * (k - mid) * (k + mid)
            ans += left * right
        return [size], {"size": size, "effective_size": n}, [ans]
    if case == "primes":
        n, prefix = (100, 2) if mode == "smoke" else (5000000, 32338)
        # Independent Eratosthenes oracle for the Atkin + trie implementation.
        prime = bytearray(b"\1") * (n + 1)
        prime[:2] = b"\0\0"
        for p in range(2, math.isqrt(n) + 1):
            if prime[p]:
                prime[p * p:n + 1:p] = b"\0" * ((n - p * p) // p + 1)
        hits = [p for p in range(2, n + 1) if prime[p] and str(p).startswith(str(prefix))]
        return [n, prefix], {"limit": n, "prefix": prefix}, (str(hits) + "\n").encode()
    return file_parameters(case, mode, upstream, json_file, work)


def verify(args):
    cases = args.case or list(CASES)
    if not math.isfinite(args.max_seconds) or not 0 < args.max_seconds <= 600:
        raise ValueError("--max-seconds must be >0 and <=600")
    if not math.isfinite(args.build_seconds) or not 0 < args.build_seconds <= 600:
        raise ValueError("--build-seconds must be >0 and <=600")
    if not math.isfinite(args.group_seconds) or not 0 < args.group_seconds <= 1800:
        raise ValueError("--group-seconds must be >0 and <=1800")
    if args.mode == "official" and ({"bench-b", "mandel-b", "json"} & set(cases)) and args.upstream is None:
        raise ValueError("official fixture cases require --upstream")
    if args.mode == "official" and "json" in cases and args.json_file is None:
        raise ValueError("official JSON requires --json-file from the audited upstream generator")
    if args.bin_dir is None and args.cp3c is None:
        raise ValueError("pass --cp3c or --bin-dir")
    runner_env = os.environ.copy()
    if args.cp3_root:
        runner_env["CP3_ROOT"] = str(args.cp3_root.resolve())
    runner_env["CP3_KOSTYA_PHASE"] = "1"
    with tempfile.TemporaryDirectory(prefix="cp3-kostya-") as tmp:
        work = Path(tmp)
        compiled = {}
        out_rows = []
        execution_left = args.group_seconds
        for case in cases:
            source = "brainfuck" if case in SMOKE_BF else case
            print(f"verifying {case} ({args.mode})", flush=True)
            if source not in compiled:
                if args.bin_dir:
                    compiled[source] = args.bin_dir.resolve() / source
                else:
                    project = work / source
                    shutil.copytree(ROOT / source / "cp3", project, ignore=shutil.ignore_patterns(".cp3"))
                    run([args.cp3c.resolve(), "build", "src/index.cp3", "--release"],
                        project, runner_env, args.build_seconds)
                    compiled[source] = project / ".cp3" / "out" / "index"
            exe = compiled[source]
            params, inputs, want = case_parameters(case, args.mode, args.upstream, args.json_file, work)
            env = runner_env.copy()
            env.pop("QUIET", None)
            if case in SMOKE_BF and not args.bf_verbose:
                env["QUIET"] = "1"
            if execution_left <= 0:
                raise RuntimeError("combined execution budget exhausted before next case")
            before = time.monotonic()
            out, err = run([exe, *params], work, env, min(args.max_seconds, execution_left))
            execution_left -= time.monotonic() - before
            if err != MARKERS:
                raise RuntimeError(f"{case}: missing phase markers or unexpected stderr: {err[-2000:]!r}")
            if isinstance(want, list):
                matched = floats(out, want)
            elif case not in SMOKE_BF:
                matched = out == want
            elif args.bf_verbose:
                matched = (out == want if isinstance(want, bytes)
                           else hashlib.sha256(out).hexdigest() == want["verbose_sha256"])
            else:
                checksum = fletcher(want) if isinstance(want, bytes) else want["fletcher16"]
                matched = out == f"Output checksum: {checksum}\n".encode()
            if not matched:
                raise RuntimeError(f"{case}: oracle mismatch: {out[:250]!r}")
            row = {"case": case, "inputs": inputs, "binary_sha256": sha(exe),
                   "stdout_sha256": hashlib.sha256(out).hexdigest(), "oracle": "PASS"}
            if case in SMOKE_BF:
                row["bf_mode"] = "verbose" if args.bf_verbose else "quiet"
            out_rows.append(row)
        return {
            "suite": PIN["commit"], "profile": args.mode, "timings": "not measured",
            "compiler_sha256": sha(args.cp3c.resolve()) if args.cp3c else None,
            "utc": datetime.now(timezone.utc).isoformat(), "cases": out_rows,
        }


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--mode", choices=("smoke", "official"), default="smoke")
    p.add_argument("--case", choices=CASES, action="append")
    g = p.add_mutually_exclusive_group(required=True)
    g.add_argument("--cp3c", type=Path, help="pinned compiler; builds isolated app copies")
    g.add_argument("--bin-dir", type=Path, help="ready releases named base64, brainfuck, json, matmul, primes")
    p.add_argument("--cp3-root", type=Path)
    p.add_argument("--upstream", type=lambda p: Path(p).resolve())
    p.add_argument("--json-file", type=lambda p: Path(p).resolve())
    p.add_argument("--bf-verbose", action="store_true")
    p.add_argument("--max-seconds", type=float, default=600, help="hard wall cap per case")
    p.add_argument("--build-seconds", type=float, default=600, help="app build cap, not a measured case")
    p.add_argument("--group-seconds", type=float, default=1800, help="hard combined app execution budget")
    p.add_argument("--report", type=Path, help="new JSON file; never updates suite history")
    args = p.parse_args()
    if args.report and args.report.exists():
        p.error("refusing to overwrite a prior report")
    try:
        r = verify(args)
    except (OSError, KeyError, ValueError, RuntimeError) as exc:
        p.exit(1, f"verification failed: {exc}\n")
    output = json.dumps(r, indent=2) + "\n"
    if args.report:
        with args.report.open("x") as stream:
            stream.write(output)
    for case in r["cases"]:
        record_receipt("kostya-" + args.mode + "-" + case["case"], case)
    print(output, end="")


if __name__ == "__main__":
    main()
