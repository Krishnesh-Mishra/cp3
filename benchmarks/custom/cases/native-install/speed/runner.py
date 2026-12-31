"""Time the same complete C calls in fresh, warmed-up language processes."""

from collections import defaultdict
import json
import math
import os
from pathlib import Path
import shutil
import statistics
import subprocess
import sys
import tempfile

import benchlib as bl

HERE = Path(os.environ.get("BENCH_CASE_DIR", Path(__file__).resolve().parent))
WARMUP, CALLS = 16384, 524288
OPERATIONS = ("scalar", "label", "names", "point", "write_byte", "response")
SHARED = "bridge.dll" if os.name == "nt" else "libbridge.dylib" if sys.platform == "darwin" else "libbridge.so"


def checksums(n):
    # Both loop lengths are full periods of each workload.
    return [sum(range(256)) * (n // 256),
            sum(b"abcdefghijklmnopqrstuvwxyz012345") * (n // 32),
            sum(b"rgby") * (n // 4),
            (7 + 19) * (n // 2), sum(range(256)) * (n // 256),
            (5 + 36) * (n // 2)]


def samples(output):
    lines = output.splitlines()
    if len(lines) != len(OPERATIONS) * 2:
        raise ValueError(f"unexpected output {output[:400]!r}")
    measured = {}
    for line, operation, expected in zip(lines, OPERATIONS * 2, checksums(WARMUP) + checksums(CALLS)):
        name, checksum, duration = line.split()
        if name != operation or int(checksum) != expected:
            raise ValueError(f"expected {operation} checksum {expected}, got {line!r}")
        ms = float(duration)
        if not math.isfinite(ms) or ms <= 0:
            raise ValueError(f"invalid duration {line!r}")
        measured[name] = ms * 1e6 / CALLS  # replace the warmup
    return measured


def execute(work, *command, **env):
    proc = subprocess.run(command, cwd=work, env={**os.environ, **env}, capture_output=True,
                          text=True, errors="replace", timeout=300)
    if proc.returncode:
        raise RuntimeError(f"{command[0]} exited {proc.returncode} " +
                           (proc.stderr or proc.stdout).strip()[:900])
    return proc.stdout


def build(work, language, cc):
    if language == "cp3":
        shutil.copy(HERE / "cp3/main.cp3", work)
        (work / "config").mkdir(parents=True, exist_ok=True)
        (work / "config/package.json").write_text(
            '{"name":"native-speed","version":"0.1.0","main":"main.cp3"}')
        execute(work, bl.CP3C, "native-install", "bridge.h", "--name", "bridge",
                "--lib-dir", work, "--link", "bridge")
        execute(work, bl.CP3C, "build", "main.cp3", "--release")
        return [work / ".cp3/out" / ("main.exe" if os.name == "nt" else "main")]
    if language == "go":
        shutil.copy(HERE / "go/main.go", work)
        binary = work / ("client.exe" if os.name == "nt" else "client")
        execute(work, "go", "build", "-o", binary, "main.go", CC=cc, CGO_ENABLED="1")
        return [binary]
    if language == "js":
        return ["bun", HERE / "js/main.js", work / SHARED]
    return [sys.executable, HERE / "python/main.py", work / SHARED]


def measure(work, reps, report):
    cc = os.environ.get("CC") or ("gcc" if shutil.which("gcc") else "cc")
    if not shutil.which(cc):
        report["notes"].append(f"Skipped speed. Missing C compiler {cc}.")
        report["omits"].append({"language": cc, "kind": "skip"})
        return
    shutil.copy(HERE / "c/bridge.h", work)
    flags = ["-Wl,--out-implib,libbridge.a"] if os.name == "nt" else ["-fPIC"]
    execute(work, cc, "-O3", "-shared", *flags, HERE / "c/bridge.c", "-o", SHARED)
    report["notes"].append(execute(work, cc, "--version").splitlines()[0])
    if shutil.which("bun"):
        report["notes"].append("JavaScript uses Bun " + execute(work, "bun", "--version").strip())
    path = "PATH" if os.name == "nt" else "DYLD_LIBRARY_PATH" if sys.platform == "darwin" else "LD_LIBRARY_PATH"
    env = {path: os.pathsep.join(filter(None, [str(work), os.getenv(path)]))}
    entries = {}
    timings = {}
    for lang, tool in (("cp3", bl.CP3C), ("go", "go"), ("js", "bun"), ("python", sys.executable)):
        if not tool or not shutil.which(str(tool)):
            print(f"state:skip-lang:{lang}", flush=True)
            report["omits"].append({"language": lang, "kind": "skip"})
            report["notes"].append(f"{lang} toolchain unavailable")
            continue
        print(f"state:running-lang:{lang}", flush=True)
        try:
            entries[lang] = build(work, lang, cc)
            timings[lang] = defaultdict(list)
        except (OSError, RuntimeError, subprocess.TimeoutExpired) as exc:
            report["failures"].append(f"{lang} build failed. {exc}")

    for index in range(reps):
        order = list(entries)
        if order:
            shift = index % len(order)
            order = order[shift:] + order[:shift]
        for lang in order:
            try:
                values = samples(execute(work, *entries[lang], **env))
                for op, ns in values.items():
                    timings[lang][op].append(ns)
            except (ValueError, OSError, RuntimeError, subprocess.TimeoutExpired) as exc:
                report["failures"].append(f"{lang} trial {index + 1} failed. {exc}")
                del entries[lang]
    report["samples_ns"] = timings
    if entries:
        report["tables"].append({
            "title": f"Median ns/call across {reps} processes, {CALLS:,} calls per operation",
            "columns": ["operation", "checksum", *entries],
            "values": [[op, str(expected)] + [f"{statistics.median(timings[lang][op]):.3f}"
                                              for lang in entries]
                       for op, expected in zip(OPERATIONS, checksums(CALLS))],
        })


def main():
    args = bl._case_parser().parse_args()
    print("state:started", flush=True)
    report = {"table": "report", "header": "Native Install / C call speed",
              "tables": [], "notes": [], "omits": [], "failures": []}
    try:
        bl.BUILD.mkdir(parents=True, exist_ok=True)
        with tempfile.TemporaryDirectory(dir=bl.BUILD) as folder:
            measure(Path(folder), args.reps, report)
    except (OSError, RuntimeError, subprocess.TimeoutExpired) as exc:
        report["failures"].append(str(exc))
    print("state:done", flush=True)
    print("RESULT " + json.dumps(report))
    return int(bool(report["failures"]))


if __name__ == "__main__":
    sys.exit(main())
