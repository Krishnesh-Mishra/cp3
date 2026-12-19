#!/usr/bin/env python3
"""Run local CP3 ports against SHA-pinned official fixtures (correctness only)."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import signal
import subprocess
import sys
import time
import urllib.parse
import urllib.request

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "runner"))
from industry_results import record_receipt

HERE = Path(__file__).resolve().parent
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
    try:
        os.killpg(p.pid, signal.SIGTERM)
    except ProcessLookupError:
        pass
    # Kill any remaining group members even when the group leader obeyed
    # SIGTERM but a subprocess did not. Every group is runner-owned.
    try:
        p.wait(timeout=grace)
    except subprocess.TimeoutExpired:
        pass
    try:
        os.killpg(p.pid, signal.SIGKILL)
    except ProcessLookupError:
        pass
    p.wait()


def supervised(argv, cwd, env, stdout, stderr, stdin, deadline, stop):
    if stop is not None and stop.exists():
        raise RuntimeError("paused before command by stop file")
    argv = [str(v) for v in argv]
    with stdout.open("wb") as out, stderr.open("wb") as err:
        incoming = stdin.open("rb") if stdin else open(os.devnull, "rb")
        with incoming:
            p = subprocess.Popen(argv, cwd=cwd, env=env, stdin=incoming, stdout=out, stderr=err,
                                 start_new_session=True)
            try:
                while True:
                    status = p.poll()
                    wait = deadline - time.monotonic()
                    if wait <= 0:
                        raise RuntimeError("case timeout; partial stdout is not a result")
                    if status is not None:
                        break
                    if stop is not None and stop.exists():
                        raise RuntimeError("paused while command active")
                    time.sleep(min(0.2, wait))
            except BaseException:
                terminate(p, max(0, min(2, deadline - time.monotonic())))
                raise
    if p.returncode != 0:
        raise RuntimeError(f"exit {p.returncode}; see {stderr}")
    return argv


def output_matches(row, received, oracle):
    if row["validation"] != "number-lines-9":
        return digest(received) == digest(oracle)
    # The official n-body spec calls out 1e-8 absolute numeric tolerance;
    # keep the exact two-line format and trailing newline as separate gates.
    def parse(path):
        t = path.read_bytes().decode("ascii")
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
            print(f"{row['id']}: {row['status']} [{row['stdout']}]")
        return 0
    if not (args.cp3c and args.cp3_root and args.work):
        p.error("--cp3c, --cp3-root and --work are required for builds")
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
    c = shutil.which(args.cp3c)
    if not c:
        p.error("existing compiler executable not found")
    compiler = Path(c).resolve()
    cp3_root = args.cp3_root.resolve()
    if not (cp3_root / "src").is_dir():
        p.error("wrong --cp3-root")
    work.mkdir(parents=True)
    cache = (args.fixtures or work / "fixtures").resolve()
    if cache == HERE or HERE in cache.parents:
        p.error("--fixtures must be outside the suite")
    cache.mkdir(parents=True, exist_ok=True)

    def stopped(*_):
        raise KeyboardInterrupt("stopped")
    signal.signal(signal.SIGTERM, stopped)
    results = {}
    for name in ids:
        row = cases[name]
        src = HERE / "cases" / name
        if row["status"] not in STATUSES or not (src / "main.cp3").is_file():
            results[name] = {"status": "blocked", "detail": row["status"]}
            print(f"{name}: blocked ({row['status']})", flush=True)
            continue
        project = work / name
        (project / "src").mkdir(parents=True)
        shutil.copytree(src, project / "src", dirs_exist_ok=True)
        manifest = src / "package.json"
        if manifest.is_file():
            shutil.copyfile(manifest, project / "package.json")
        else:
            record(project / "package.json", {"name": name, "type": "application",
                   "version": "0.1.0", "main": "src/main.cp3"})
        env = {**os.environ, "CP3_ROOT": str(cp3_root), "LC_ALL": "C"}
        deadline = time.monotonic() + args.timeout
        result = {"status": "running", "compiler_sha256": digest(compiler),
                  "source_sha256": digest(src / "main.cp3"), "source_files_sha256": source_hashes(src),
                  "profile": args.profile}
        results[name] = result
        try:
            if args.profile == "small":
                small = row["small"]
                oracle = fixture(small["oracle"], cache, args.fetch_small)
                incoming = fixture(small["stdin"], cache, args.fetch_small) if small["stdin"] else None
                cli = small["argv"]
            else:
                oracle = checked_file(args.expected, args.expected_sha256)
                perf = row["performance"]
                if perf.get("stdin_fasta_n") and (not args.input or not args.input_sha256):
                    raise RuntimeError("supply matching canonical FASTA input and independent SHA")
                incoming = checked_file(args.input, args.input_sha256) if perf.get("stdin_fasta_n") else None
                cli = perf["argv"]
            result.update(oracle_sha256=digest(oracle), stdin_sha256=digest(incoming) if incoming else None,
                          argv=cli, spec=row["spec"], comparison=row["validation"])
            setup = src / "prepare.py"
            if setup.exists():
                supervised([sys.executable, setup, "--project", project, "--cp3c", compiler],
                           project, env, project / "setup.stdout", project / "setup.stderr", None,
                           deadline, args.stop_file)
            result["build"] = supervised([compiler, "build", "src/main.cp3", "--release"], project,
                env, project / "build.stdout", project / "build.stderr", None, deadline, args.stop_file)
            program = project / ".cp3/out/main"
            if not program.is_file():
                program = program.with_suffix(".exe")
            if not program.is_file():
                raise RuntimeError("CP3 build did not produce the expected standalone executable")
            result["run"] = supervised([program, *cli], project, env, project / "actual.stdout",
                project / "actual.stderr", incoming, deadline, args.stop_file)
            if (project / "actual.stderr").stat().st_size or not output_matches(row, project / "actual.stdout", oracle):
                raise RuntimeError("canonical stdout oracle or empty-stderr check failed")
            result.update(status="pass", binary_sha256=digest(program),
                          actual_stdout_sha256=digest(project / "actual.stdout"))
        except (OSError,ValueError,RuntimeError) as exc:
            result.update(status="failed", detail=str(exc))
        except KeyboardInterrupt:
            result.update(status="paused")
            record(work / "verification.json", results)
            return 130
        record(work / "verification.json", results)
        print(f"{name}: {result['status']}" + (f" ({result['detail']})" if "detail" in result else ""),
              flush=True)
        if args.stop_file is not None and args.stop_file.exists():
            return 130
    record(work / "verification.json", results)
    for case, result in results.items():
        record_receipt("benchmarks-game-" + args.profile + "-" + case, {
            "case": case, "status": result["status"], "profile": args.profile,
            "argv": result.get("argv"), "actual_stdout_sha256": result.get("actual_stdout_sha256"),
            "oracle_sha256": result.get("oracle_sha256"), "detail": result.get("detail")})
    return 0 if all(r["status"] == "pass" for r in results.values()) else 1


if __name__ == "__main__":
    raise SystemExit(main())
