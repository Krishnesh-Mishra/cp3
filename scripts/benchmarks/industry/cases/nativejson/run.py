#!/usr/bin/env python3
"""Build/run the original nativejson harness with only CP3 and its pinned oracle."""
import argparse
import csv
import hashlib
import json
import os
import platform
from pathlib import Path
import shutil
import signal
import subprocess
import threading
import sys
import tempfile

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
from industry_results import record_receipt
from live_results import emit
from peer import kill_process_tree, windows_peak_rss

HERE = Path(__file__).resolve().parents[5] / "benchmarks/industry/cases/nativejson"
ROOT = HERE.parents[3]
PIN = json.loads((HERE / "upstream.json").read_text(encoding="utf-8"))
NAME = "CP3 runtime (C++)"
REFERENCE = "RapidJSON (C++)"
PHASES = ("Parse", "Stringify", "Prettify", "Statistics")


def git_rev(path):
    r = subprocess.run(["git", "-C", str(path), "rev-parse", "HEAD"],
                       capture_output=True, text=True, check=True, timeout=15)
    return r.stdout.strip()


def validate_upstream(upstream):
    rapidjson = upstream / "thirdparty" / "rapidjson"
    if not (rapidjson / "include/rapidjson/document.h").is_file():
        raise ValueError("missing RapidJSON gitlink; initialize only thirdparty/rapidjson per README")
    if git_rev(upstream) != PIN["commit"] or git_rev(rapidjson) != PIN["rapidjson_commit"]:
        raise ValueError("upstream or its official RapidJSON reference revision does not match upstream.json")
    if subprocess.run(["git", "-C", str(rapidjson), "diff", "--quiet", "HEAD", "--", "include"],
                      check=False, timeout=15).returncode:
        raise ValueError("RapidJSON oracle headers differ from their pinned Git blobs")
    for name, digest in PIN["sha256"].items():
        source = upstream / name
        # Don't accept a relative link that silently replaces an input outside the checkout.
        if not source.resolve().is_relative_to(upstream) or hashlib.sha256(source.read_bytes()).hexdigest() != digest:
            raise ValueError(f"upstream bytes differ for {name}")
    return rapidjson


def bounded(cmd, cwd, logfile, limit):
    """Bound the complete process tree, preserve logs, and never trust partial tables."""
    with logfile.open("wb") as log:
        proc = subprocess.Popen(cmd, cwd=cwd, stdout=log, stderr=subprocess.STDOUT,
                                start_new_session=True)
        expired = threading.Event()
        def timeout():
            expired.set()
            try:
                kill_process_tree(proc)
            except ProcessLookupError:
                pass
        timer = threading.Timer(limit, timeout)
        timer.start()
        try:
            code = proc.wait()
        except KeyboardInterrupt:
            timeout()
            proc.wait()
            raise
        finally:
            timer.cancel()
        if expired.is_set():
            raise TimeoutError(f"{limit}s limit; partial output at {logfile}")
    if code:
        raise RuntimeError(f"process returned {code}; see {logfile}")
    return windows_peak_rss(proc)


def prepare_oracle(rapidjson, work):
    """Do not edit the pinned checkout or alter its oracle algorithms."""
    destination = work/"oracle/include"
    shutil.copytree(rapidjson/"include/rapidjson", destination/"rapidjson")
    header = destination/"rapidjson/document.h"
    # Git may check out this C++ source with CRLF on Windows.
    old = header.read_bytes().replace(b"\r\n", b"\n")
    if hashlib.sha256(old).hexdigest() != PIN["rapidjson_legacy_header_sha256"]:
        raise ValueError("legacy RapidJSON header changed; refuse the compatibility shim")
    # The pinned 2016 template tries to assign to const data members.
    # Deleting the invalid operator makes this target compile and proves
    # the enabled reference operations never call it.
    broken = b"GenericStringRef& operator=(const GenericStringRef& rhs) { s = rhs.s; length = rhs.length; }"
    if old.count(broken) != 1:
        raise ValueError("unrecognized legacy RapidJSON assignment operator")
    header.write_bytes(old.replace(broken, b"GenericStringRef& operator=(const GenericStringRef&) = delete;"))
    return destination


def build(cxx, upstream, rapidjson, work, timeout):
    vendor = ROOT / "vendor/third_party"
    including = [work, upstream/"src", prepare_oracle(rapidjson, work)]
    # Upstream resultfilename.h normally gets this tiny generated header
    # from build/machine.sh; isolate it rather than writing to upstream/src.
    (work / "machine.h").write_text('#define MACHINE "cp3-local"\n', encoding="utf-8")
    including += sorted(path for path in ROOT.glob("src/**/include") if path.is_dir())
    including += [vendor / name / "include" for name in ("simdjson", "glaze", "fast_float", "function2")]
    main = upstream / "src/main.cpp"
    if os.name == "nt":
        # Select the existing Windows process API when building with MinGW.
        # Keep the pinned checkout and the harness's timed code unchanged.
        source = main.read_text(encoding="utf-8")
        replacements = {
            "#if defined(_MSC_VER) || defined(__CYGWIN__)\n#include <process.h>":
                "#if defined(_WIN32) || defined(__CYGWIN__)\n#include <process.h>",
            "#ifdef _MSC_VER\n    int ret = _spawnv":
                "#ifdef _WIN32\n    int ret = _spawnv",
            "    BenchCodeSize(test, testJsons, fp);\n": "",
        }
        for before, after in replacements.items():
            if source.count(before) != 1:
                raise ValueError("unrecognized nativejson Windows process branch")
            source = source.replace(before, after)
        main = work / "main.cpp"
        main.write_text(source, encoding="utf-8")
    inputs = [main, upstream/"src/memorystat.cpp",
              upstream/"src/tests/rapidjsontest.cpp", HERE/"dom/cpp/adapter.cpp",
              ROOT/"src/std/json/parse.cpp", vendor/"simdjson/src/simdjson.cpp"]
    inputs += [ROOT/"src/runtime/src/core"/name for name in ("runtime.cpp", "error.cpp", "cycle.cpp")]
    binary = work / ("bin/nativejson_release_x64.exe" if os.name == "nt" else "bin/nativejson_release_x64")
    # Verify the same optimized build that is timed. With MinGW at -O0,
    # simdjson's AVX2 implementation can fault in its vector helpers.
    args = [cxx, "-std=c++23", "-O3", "-DNDEBUG", "-DUSE_MEMORYSTAT=0",
            "-DSIMDJSON_MINUS_ZERO_AS_FLOAT=1", "-pthread"]
    args += [f"-I{x}" for x in including] + [str(x) for x in inputs] + ["-o", str(binary)]
    (work / "build_command.json").write_text(json.dumps(args, indent=2)+"\n", encoding="utf-8")
    bounded(args, work, work/"build.log", timeout)
    return binary


def read_table(work, filename):
    hits = [p for d in (work / "bin", work / "result", work) for p in d.glob(filename) if p.is_file()]
    if len(hits) != 1:
        raise ValueError(f"expected exactly one complete {filename}; inspect the raw logs")
    with hits[0].open(newline="", encoding="utf-8") as file:
        return list(csv.DictReader(file))


def report_conformance(rows, observations, name=NAME, key="conformance"):
    table = {}
    seen = set()
    for row in rows:
        if row.get("Library") != name:
            continue
        case = (row.get("Type"), row.get("Test"))
        actual = row.get("Result")
        if case in seen or actual not in {"true","false"}:
            raise ValueError(f"duplicate/malformed conformance row {row}")
        seen.add(case)
        group = table.setdefault(case[0], {"passed": 0, "total": 0, "failures": []})
        group["total"] += 1
        if actual == "true":
            group["passed"] += 1
        else:
            group["failures"].append(case[1])
    expected = {(phase, case) for phase, cases in PIN["conformance"].items() for case in cases}
    if seen != expected:
        raise ValueError(f"incomplete conformance; missing={sorted(expected-seen)}, extra={sorted(seen-expected)}")
    print(name)
    for phase, info in table.items():
        print(f"{phase}: {info['passed']}/{info['total']}")
        if info["failures"]:
            print("  Failures: " + ", ".join(info["failures"]))
    observations[key] = table
    return all(not info["failures"] for info in table.values())


def integer_precision(path):
    """Audit original integer tokens, independent of the benchmark's statistics."""
    total = inexact = 0
    def inspect(token):
        nonlocal total, inexact
        exact = int(token)
        total += 1
        try:
            if int(float(exact)) != exact:
                inexact += 1
        except OverflowError:
            inexact += 1
        return None
    json.loads(path.read_bytes(), parse_int=inspect)
    return {"tokens": total, "not_exact_in_binary64": inexact}


def report_performance(rows, observations):
    observed = {}
    for row in rows:
        if row.get("Library") != NAME:
            continue
        phase = row.get("Type","").partition(". ")[2]
        file = row.get("Filename") or row.get("Test") or row.get("Data")
        if phase not in PHASES or not file:
            continue
        if (phase,file) in observed:
            raise ValueError(f"duplicate performance measurement: {phase}/{file}")
        value = float(row.get("Time (ms)") or row.get("Time") or "nan")
        if not 0.0 < value < float("inf"):
            raise ValueError(f"missing/nonpositive performance measurement: {phase}/{file}")
        observed[phase,file] = value
    expect = {(phase, file) for phase in PHASES for file in PIN["performance"]}
    if set(observed) != expect:
        raise ValueError(f"incomplete performance table: missing {sorted(expect - set(observed))}")
    observations["runtime_ms"] = {f"{p}/{f}": value for (p,f),value in observed.items()}


def execute(args):
    upstream = args.upstream.resolve()
    rapidjson = validate_upstream(upstream)
    cxx = shutil.which(args.cxx)
    if not cxx:
        raise ValueError(f"compiler not found: {args.cxx}")
    if args.output:
        args.output.mkdir(parents=True, exist_ok=True)
    work = Path(tempfile.mkdtemp(prefix="cp3-nativejson-", dir=args.output)).resolve()
    try:
        for name in ("bin", "result"):
            (work/name).mkdir()
        # Upstream ReadFiles uses ../data and official file names. Copy exact
        # inputs into a private run folder; CP3 never redistributes the corpus.
        for name in PIN["sha256"]:
            if name.startswith("data/"):
                destination = work / name
                destination.parent.mkdir(parents=True, exist_ok=True)
                shutil.copyfile(upstream / name, destination)
                if hashlib.sha256(destination.read_bytes()).hexdigest() != PIN["sha256"][name]:
                    raise ValueError(f"corpus file changed during staging: {name}")
        print(f"Raw output: {work}", flush=True)
        binary = build(cxx, upstream, rapidjson, work, args.build_timeout)
        precision = {name: integer_precision(work/"data"/name) for name in PIN["performance"]}
        observations = {"benchmark": NAME, "integer_precision": precision, "upstream": PIN["commit"], "oracle": PIN["rapidjson_commit"],
                        "host": platform.platform(),
                        "oracle_compatibility": "deleted unused ill-formed GenericStringRef assignment in scratch include",
                        "not_measured": ["SAX round-trip", "SAX UTF-8/UTF-16 statistics",
                                         "standalone jsonstat code size", "allocation counts", "RSS"]}
        modes = {"check": ["verify", "conformance"],
                 "performance": ["verify", "conformance", "performance"]}.get(args.mode,[args.mode])
        success = True
        for name, info in precision.items():
            if info["not_exact_in_binary64"]:
                print(f"{name}: {info['not_exact_in_binary64']} of {info['tokens']} original integer tokens "
                      "are not exact in the CP3 binary64 DOM.")
        observations["repetitions"] = args.reps
        for index in range(args.reps):
            trial = {}
            for mode in modes:
                if mode == "performance" and not args.allow_binary64_loss and any(
                        info["not_exact_in_binary64"] for info in precision.values()):
                    print("Performance withheld: some original integer tokens lose precision in CP3.", file=sys.stderr)
                    observations["performance_status"] = "withheld: known binary64 precision difference"
                    success = False
                    break
                log = work / (f"{index+1}-{mode}.log")
                if mode == "conformance":
                    (work / "result/conformance.csv").unlink(missing_ok=True)
                bounded([str(binary), f"--{mode}-only"], work/"bin", log, args.timeout)
                raw = log.read_text(encoding="utf-8", errors="replace")
                if any(f"Read '{fname}'" not in raw for fname in PIN["performance"]):
                    raise ValueError(f"upstream harness did not read the complete corpus: {log}")
                if mode == "verify":
                    ok = (f"Verifying {NAME} ... OK" in raw and
                          f"Verifying {REFERENCE} ... OK" in raw and
                          "Failed to generate reference" not in raw)
                    observations["verification"] = "pass" if ok else "fail"
                    print("DOM verification against RapidJSON:", observations["verification"])
                    success = observations["verification"] == "pass" and success
                if mode == "conformance":
                    rows = read_table(work, "conformance.csv")
                    success = report_conformance(rows, observations) and success
                    report_conformance(rows, observations, REFERENCE, "reference_conformance")
                if mode == "performance":
                    report_performance(read_table(work,"performance_*.csv"), observations)
                if args.mode == "performance" and (
                    observations["verification"] != "pass" or
                    (not success and not args.allow_conformance_differences)
                ):
                    print("Performance withheld: correctness did not pass.", file=sys.stderr)
                    observations["performance_status"] = "withheld: regression/verification gate"
                    break
            for field in ("verification", "conformance", "reference_conformance"):
                if field in observations:
                    trial[field] = observations[field]
            observations.setdefault("checks", []).append(trial)
            for key, label in (("conformance", "CP3"), ("reference_conformance", "RapidJSON")):
                if key in trial:
                    passed = sum(group["passed"] for group in trial[key].values())
                    total = sum(group["total"] for group in trial[key].values())
                    emit("DOM conformance", {"language": label, "status": "pass" if passed == total else "failed",
                                             "note": f"{passed}/{total} checks passed"},
                         trial=f"{index + 1}/{args.reps}")
        (work/"summary.json").write_text(json.dumps(observations, indent=2)+"\n", encoding="utf-8")
        if not args.no_record:
            record_receipt("nativejson-" + args.mode, observations)
        return 0 if success else 1
    except (ValueError, OSError, RuntimeError, subprocess.SubprocessError) as error:
        (work/"not_a_result.txt").write_text(str(error)+"\n", encoding="utf-8")
        print(str(error), file=sys.stderr)
        return 2


def main():
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument("--upstream", type=Path, required=True, help="pinned local Milo Yip checkout")
    cli.add_argument("--reps", type=int, default=1)
    cli.add_argument("--mode", choices=("check","verify","conformance","performance"), default="check")
    cli.add_argument("--allow-conformance-differences", action="store_true",
                     help="record timings on verified corpora even if separate conformance cases fail")
    cli.add_argument("--allow-binary64-loss", action="store_true",
                     help="acknowledge known integer precision differences in the timed corpus")
    cli.add_argument("--cxx", default=os.getenv("CXX", "clang++"))
    cli.add_argument("--output", type=Path, help="parent of a new isolated results directory")
    cli.add_argument("--no-record", action="store_true", help="save results only in the isolated run directory")
    cli.add_argument("--timeout", type=float, default=120)
    cli.add_argument("--build-timeout", type=float, default=240)
    args = cli.parse_args()
    if not 1 <= args.reps <= 30 or (args.mode == "performance" and args.reps != 1):
        cli.error("use 1..30 checks or one upstream performance harness invocation")
    if not (0 < args.timeout <= 600 and 0 < args.build_timeout <= 600):
        cli.error("timeouts must be positive and at most 600 seconds")
    try:
        return execute(args)
    except (ValueError, OSError, subprocess.SubprocessError) as error:
        print(str(error),file=sys.stderr)
        return 2


if __name__ == "__main__":
    sys.exit(main())
