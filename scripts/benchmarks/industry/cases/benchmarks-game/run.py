#!/usr/bin/env python3
"""Run matched language ports against pinned Benchmarks Game fixtures."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import signal
import subprocess
import statistics
import threading
import sys
import time
import urllib.parse
import urllib.request

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
from industry_results import record_section, table
from live_results import emit
from peer import available_languages, build_peer, gmp_flags, kill_process_tree, windows_peak_rss, normalized_text

HERE = Path(__file__).resolve().parents[5] / "benchmarks/industry/cases/benchmarks-game"
OFFICIAL = "https://benchmarksgame-team.pages.debian.net/benchmarksgame/download/"
STATUSES = {"authored", "smoke-verified", "pending", "blocked"}
NUMBER_FORMAT = re.compile(r"-?[0-9]+\.[0-9]{9}")


def digest(path):
    with path.open("rb") as f:
        h = hashlib.sha256()
        for block in iter(lambda: f.read(1 << 20), b""):
            h.update(block)
    return h.hexdigest()


class OfficialOnly(urllib.request.HTTPRedirectHandler):
    def redirect_request(self, req, fp, code, msg, headers, url):
        raise RuntimeError(f"unexpected upstream redirect: {url}")


def checked_file(path, sha, size=None):
    p = path.resolve(strict=True)
    if not p.is_file() or (size is not None and p.stat().st_size != size) or digest(p) != sha:
        raise RuntimeError(f"size/hash check failed: {path}")
    return p


def fixture(entry, cache, allow_fetch):
    path = cache / entry["file"]
    if not path.exists():
        if not allow_fetch:
            raise RuntimeError(f"missing official fixture: {path}; use --fetch-small explicitly")
        ref = urllib.parse.urlsplit(entry["url"])
        if entry["url"] != OFFICIAL + path.name or ref.scheme != "https" or path.parent != cache:
            raise RuntimeError("fixture URL does not match an official download")
        with urllib.request.build_opener(OfficialOnly()).open(entry["url"], timeout=20) as src:
            bits = src.read(entry["bytes"] + 1)
        if len(bits) != entry["bytes"] or hashlib.sha256(bits).hexdigest() != entry["sha256"]:
            raise RuntimeError(f"changed upstream fixture: {entry['url']}")
        with path.open("xb") as f:
            f.write(bits)
    return checked_file(path, entry["sha256"], entry["bytes"])


def terminate(p, grace):
    kill_process_tree(p)
    p.wait()


def supervised(argv, cwd, env, stdout, stderr, stdin, deadline, stop, rss_file=None):
    if stop is not None and stop.exists():
        raise RuntimeError("paused before command by stop file")
    argv = [str(v) for v in argv]
    measure_rss = rss_file is not None and os.name == "posix" and shutil.which("time")
    if measure_rss:
        argv = [str(measure_rss), "-f", "%M", "-o", str(rss_file), *argv]
    with stdout.open("wb") as out, stderr.open("wb") as err:
        incoming = stdin.open("rb") if stdin else open(os.devnull, "rb")
        with incoming:
            begin = time.perf_counter()
            p = subprocess.Popen(argv, cwd=cwd, env=env, stdin=incoming, stdout=out, stderr=err,
                                 start_new_session=True)
            try:
                if stop is None:
                    timed_out = threading.Event()
                    def expire():
                        timed_out.set()
                        try:
                            kill_process_tree(p)
                        except ProcessLookupError:
                            pass
                    timer = threading.Timer(max(0.0, deadline - time.monotonic()), expire)
                    timer.start()
                    try:
                        p.wait()
                    finally:
                        timer.cancel()
                    if timed_out.is_set():
                        raise RuntimeError("case timeout; partial stdout is not a result")
                else:
                    while p.poll() is None:
                        if stop.exists() or time.monotonic() >= deadline:
                            raise RuntimeError("case stopped or timed out")
                        try:
                            p.wait(timeout=.025)
                        except subprocess.TimeoutExpired:
                            pass
            except BaseException:
                terminate(p, max(0, min(2, deadline - time.monotonic())))
                raise
    if p.returncode != 0:
        detail = stderr.read_text(encoding="utf-8", errors="replace").strip()
        if detail:
            print(detail, file=sys.stderr, flush=True)
        raise RuntimeError(f"exit {p.returncode}: {detail[:300] or 'no diagnostic'}")
    elapsed = (time.perf_counter() - begin) * 1000
    rss = windows_peak_rss(p) if rss_file is not None else None
    if measure_rss and rss_file.is_file():
        rss = int(rss_file.read_text().strip()) / 1024
    return elapsed, rss


def output_matches(row, received, oracle):
    if row["validation"] != "number-lines-9":
        if os.name == "nt" and row["stdout"] == "text":
            return normalized_text(received.read_bytes()) == normalized_text(oracle.read_bytes())
        return digest(received) == digest(oracle)
    # The official n-body spec calls out 1e-8 absolute numeric tolerance;
    # keep the exact two-line format and trailing newline as separate gates.
    def parse(path):
        t = normalized_text(path.read_bytes()).decode("ascii")
        if t.count("\n") != 2 or not t.endswith("\n") or len(t.splitlines()) != 2:
            raise RuntimeError("expected exactly two newline-terminated numeric lines")
        lines = t.splitlines()
        if any(NUMBER_FORMAT.fullmatch(item) is None for item in lines):
            raise RuntimeError("expected fixed nine decimal places")
        return [float(item) for item in lines]
    return all(abs(a - b) <= 1e-8 for a, b in zip(parse(received), parse(oracle)))


def source_hashes(case):
    return {str(path.relative_to(case)): digest(path)
            for path in sorted(case.rglob("*")) if path.is_file()}


def record(write_to, data):
    write_to.write_text(json.dumps(data, indent=2) + "\n", encoding="utf-8")


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--list", action="store_true")
    p.add_argument("--case", action="append", help="task id; repeat for multiple small cases")
    p.add_argument("--all-small", action="store_true")
    p.add_argument("--language", action="append", choices=["cp3", "cpp", "go", "rust", "js", "python", "java"], help="repeat to select peers; defaults to every available implementation")
    p.add_argument("--reps", type=int, default=None, help="measured repetitions; defaults to 1 small or 3 performance")
    p.add_argument("--profile", choices=["small", "performance"], default="small")
    p.add_argument("--cp3c", help="existing matching compiler (never builds the compiler)")
    p.add_argument("--cp3-root", type=Path, help="matching runtime/source root")
    p.add_argument("--work", type=Path, help="fresh scratch directory outside the suite")
    p.add_argument("--fixtures", type=Path, help="official-input/output cache outside the suite")
    p.add_argument("--fetch-small", action="store_true", help="fetch only pinned official small files")
    p.add_argument("--expected", type=Path, help="independent canonical stdout oracle, not tested output")
    p.add_argument("--expected-sha256")
    p.add_argument("--input", type=Path, help="independently generated/verified canonical stdin")
    p.add_argument("--input-sha256")
    p.add_argument("--timeout", type=int, default=600, help="entire case including setup/build, <= 600")
    p.add_argument("--stop-file", type=Path)
    args = p.parse_args()
    rows = json.loads((HERE / "manifest.json").read_text(encoding="utf-8"))["active"]
    cases = {row["id"]: row for row in rows}
    if args.list:
        for row in rows:
            case_dir = HERE / row["id"]
            print(f"{row['id']}: {row['status']} [{row['stdout']}] — " + ", ".join(["cp3", *available_languages(case_dir)]))
        return 0
    if not args.work:
        p.error("--work is required")
    if (args.language is None or "cp3" in args.language) and not (args.cp3c and args.cp3_root):
        p.error("--cp3c and --cp3-root are required when selecting CP3")
    reps = args.reps if args.reps is not None else (3 if args.profile == "performance" else 1)
    if not 1 <= reps <= 30:
        p.error("--reps must be in 1..30")
    if not 1 <= args.timeout <= 600:
        p.error("--timeout must be in 1..600 seconds")
    if bool(args.case) == args.all_small:
        p.error("choose explicit --case or --all-small")
    ids = list(dict.fromkeys(args.case or cases))
    if any(i not in cases for i in ids):
        p.error("unknown active task id")
    work = args.work.resolve()
    if HERE in work.parents or work == HERE:
        p.error("--work must be outside the suite")
    if args.profile == "performance":
        if len(ids) != 1 or not args.expected or not args.expected_sha256:
            p.error("select one task and supply --expected with independent --expected-sha256")
        if args.all_small:
            p.error("--all-small cannot be used for performance-size input")
    elif args.expected or args.expected_sha256 or args.input or args.input_sha256:
        p.error("the small profile uses official manifest fixtures, not custom oracles")
    compiler = Path(shutil.which(args.cp3c) or args.cp3c).resolve() if args.cp3c else None
    cp3_root = args.cp3_root.resolve() if args.cp3_root else None
    if compiler and (not compiler.is_file() or not (cp3_root / "src").is_dir()):
        p.error("wrong compiler or --cp3-root")
    work.mkdir(parents=True)
    cache = (args.fixtures or work / "fixtures").resolve()
    if cache == HERE or HERE in cache.parents:
        p.error("--fixtures must be outside the suite")
    cache.mkdir(parents=True, exist_ok=True)

    def stopped(*_):
        raise KeyboardInterrupt("stopped")
    signal.signal(signal.SIGTERM, stopped)
    results = {}
    env = {**os.environ, "LC_ALL": "C"}
    if cp3_root:
        env["CP3_ROOT"] = str(cp3_root)
    for name in ids:
        row = cases[name]
        case = HERE / name
        case_work = work / name
        case_work.mkdir()
        if args.profile == "small":
            small = row["small"]
            oracle = fixture(small["oracle"], cache, args.fetch_small)
            incoming = fixture(small["stdin"], cache, args.fetch_small) if small["stdin"] else None
            cli = small["argv"]
        else:
            oracle = checked_file(args.expected, args.expected_sha256)
            perf = row["performance"]
            if perf.get("stdin_fasta_n") and (not args.input or not args.input_sha256):
                raise ValueError("supply matching canonical FASTA input and independent SHA")
            incoming = checked_file(args.input, args.input_sha256) if perf.get("stdin_fasta_n") else None
            cli = perf["argv"]
        languages = args.language or ["cp3", *available_languages(case)]
        measured = []
        results[name] = measured
        # Build every selected implementation before running any measurements.
        commands = {}
        for language in dict.fromkeys(languages):
            project = case_work / language
            result = {"language": language, "status": "failed", "median_ms": None, "best_ms": None,
                      "p95_ms": None, "peak_rss_mb": None, "runs": 0, "note": ""}
            measured.append(result)
            try:
                deadline = time.monotonic() + args.timeout
                if language == "cp3":
                    source = case / "cp3"
                    shutil.copytree(source, project, ignore=shutil.ignore_patterns(".cp3"))
                    setup = project / "prepare.py"
                    if setup.exists():
                        supervised([sys.executable, setup, "--project", project, "--cp3c", compiler],
                                   project, env, project / "setup.stdout", project / "setup.stderr", None,
                                   deadline, args.stop_file)
                    supervised([compiler, "build", "src/main.cp3", "--release"], project, env,
                               project / "build.stdout", project / "build.stderr", None, deadline, args.stop_file)
                    program = project / ".cp3/out/main"
                    if os.name == "nt":
                        program = program.with_suffix(".exe")
                    commands[language] = [str(program)]
                elif language in available_languages(case):
                    def invoke(argv):
                        supervised(argv, project, env, project / "build.stdout",
                                   project / "build.stderr", None, deadline, args.stop_file)
                    flags = gmp_flags() if name == "pidigits" and language == "cpp" else ()
                    commands[language] = build_peer(language, case / language, project, invoke, cpp_flags=flags)
                else:
                    result["note"] = "no implementation for this workload"
                    continue
                result["status"] = "built"
            except (OSError, ValueError, RuntimeError, subprocess.SubprocessError) as exc:
                result["note"] = str(exc)
        # Rotate the order of peers each round to reduce systematic warm-machine bias.
        candidates = [result for result in measured if result["status"] == "built"]
        samples = {result["language"]: [] for result in candidates}
        memory = {result["language"]: [] for result in candidates}
        for repetition in range(reps):
            order = candidates[repetition % len(candidates):] + candidates[:repetition % len(candidates)] if candidates else []
            for result in order:
                if result["status"] == "failed":
                    continue
                language = result["language"]
                project = case_work / language
                stdout, stderr = project / f"actual-{repetition}.stdout", project / f"actual-{repetition}.stderr"
                try:
                    elapsed, rss = supervised([*commands[language], *cli], project, env, stdout, stderr,
                                         incoming, time.monotonic() + args.timeout, args.stop_file,
                                         project / f"actual-{repetition}.rss")
                    if stderr.stat().st_size or not output_matches(row, stdout, oracle):
                        raise RuntimeError("canonical stdout oracle or empty-stderr check failed")
                    samples[language].append(elapsed)
                    if rss is not None:
                        memory[language].append(rss)
                except (OSError, ValueError, RuntimeError) as exc:
                    result.update(status="failed", note=str(exc))
        for result in candidates:
            times = samples[result["language"]]
            result["samples_ms"] = times
            result["runs"] = len(times)
            if len(times) == reps and result["status"] != "failed":
                result.update(status="pass", median_ms=round(statistics.median(times), 3),
                              best_ms=round(min(times), 3),
                              peak_rss_mb=round(max(memory[result["language"]]), 2) if memory[result["language"]] else None,
                              p95_ms=round(sorted(times)[max(0, (95 * len(times) + 99) // 100 - 1)], 3))
        for result in measured:
            emit(name, result)
            print(f"{name}/{result['language']}: {result['status']} {result['median_ms'] or ''}", flush=True)
        record(work / "verification.json", results)
        heading = (f"Host: {sys.platform}; profile: {args.profile}; repetitions: {reps}; arguments: `{json.dumps(cli)}`\n\n"
                   f"Input SHA-256: `{digest(incoming) if incoming else 'none'}`  \n"
                   f"Output oracle SHA-256: `{digest(oracle)}`\n\n"
                   "Wall time includes process startup and output. Build time is excluded. Every sample is checked against the pinned oracle.\n\n")
        record_section(f"benchmarks-game-{args.profile}-{name}", heading + table(measured, (
            "language", "status", "median_ms", "best_ms", "p95_ms", "peak_rss_mb", "runs", "note")))
        if args.stop_file and args.stop_file.exists():
            return 130
    return 0 if all(result["status"] == "pass" for group in results.values() for result in group) else 1


if __name__ == "__main__":
    raise SystemExit(main())
