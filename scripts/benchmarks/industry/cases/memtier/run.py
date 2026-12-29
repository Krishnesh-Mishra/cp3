#!/usr/bin/env python3
"""Fixed-request Redis smoke. Starts and cleans up its own loopback-only server."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import signal
import socket
import subprocess as sp
import time
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
from industry_results import record_receipt
from peer import build_peer, kill_process_tree, normalized_text

HOST = "127.0.0.1"
PREFIX = "cp3:memtier:"
VALUE = "abcdefghijklmnopqrstuvwxyz012345"  # 32 ASCII bytes
KEYS, READS = 64, 3
COUNTS = {"set": KEYS, "get": READS * KEYS}
REQUESTS = sum(COUNTS.values())
VERSION = "2.6.2"

def require(condition, message):
    if not condition:
        raise RuntimeError(message)

def file_hash(path):
    with path.open("rb") as source:
        return hashlib.file_digest(source, "sha256").hexdigest()

def write_json(path, value):
    tmp = path.with_suffix(".tmp")
    tmp.write_text(json.dumps(value, indent=2) + "\n", encoding="utf-8")
    tmp.replace(path)

def resp(port, *words):
    """Tiny bounded RESP2 oracle for the runner's private Redis, not a client benchmark."""
    args = [str(word).encode("ascii") for word in words]
    packet = b"*%d\r\n" % len(args)
    for arg in args:
        packet += b"$%d\r\n" % len(arg) + arg + b"\r\n"
    with socket.create_connection((HOST, port), timeout=1.5) as wire:
        wire.sendall(packet)
        with wire.makefile("rb") as stream:
            line = stream.readline(4096)
            require(line.endswith(b"\r\n"), "short or malformed Redis reply")
            if line[:1] == b"+":
                return line[1:-2]
            if line[:1] == b":":
                return int(line[1:-2])
            if line[:1] == b"$":
                n = int(line[1:-2])
                if n == -1:
                    return None
                require(0 <= n <= 1024 * 1024, "unexpected Redis reply size")
                blob = stream.read(n + 2)
                require(len(blob) == n + 2 and blob[-2:] == b"\r\n", "truncated Redis bulk reply")
                return blob[:-2]
            raise RuntimeError(f"Redis oracle rejected: {line[:240]!r}")

def free_port():
    with socket.socket() as sock:
        sock.bind((HOST, 0))
        return sock.getsockname()[1]

def counter(port):
    text = resp(port, "INFO", "commandstats").decode("ascii")
    result = {}
    for cmd in COUNTS:
        match = re.search(r"^cmdstat_" + cmd + r":calls=(\d+),.*$", text, flags=re.MULTILINE)
        result[cmd] = int(match[1]) if match else 0
    return result

def stream_trace(path):
    with path.open("x", encoding="ascii") as stream:
        for i in range(1, KEYS + 1):
            key = PREFIX + str(i)
            # Generated synthetic fixture, never a capture from a real service.
            for words in [("SET", key, VALUE)] + [("GET", key)] * READS:
                pieces = " ".join(json.dumps(word) for word in words)
                stream.write("0.000000 [0 127.0.0.1:0] " + pieces + "\n")

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--memtier-bin", required=True, type=Path)
    parser.add_argument("--redis-server-bin", required=True, type=Path)
    parser.add_argument("--out", required=True, type=Path, help="new directory for all private results")
    parser.add_argument("--pipeline", type=int, choices=[1, 8], default=1)
    parser.add_argument("--cp3-bin", type=Path, help="optional matching compiled CP3 program; pipeline 1 only")
    parser.add_argument("--peer", action="append", choices=("cpp", "go", "js", "python"), help="build and run a matching sequential client")
    a = parser.parse_args()
    if (a.cp3_bin or a.peer) and a.pipeline != 1:
        parser.error("the CP3 client path is sequential; do not compare it to a pipelined memtier run")
    # Debian Redis dispatches by argv[0]: keep its redis-server symlink name.
    tool, redis = a.memtier_bin.absolute(), a.redis_server_bin.absolute()
    cp3 = a.cp3_bin.absolute() if a.cp3_bin else None
    require(all(path.is_file() for path in (tool, redis) + ((cp3,) if cp3 else ())),
            "all supplied binary paths must exist")
    dest = a.out.resolve()
    dest.mkdir(parents=True, exist_ok=False)
    # Keep cleanup inside the advertised cap rather than spending all of it in the workload.
    deadline = time.monotonic() + 592
    status_file = dest / "run.json"
    def remaining(cap):
        left = deadline - time.monotonic()
        require(left > 0, "ten-minute cap expired")
        return min(left, cap)
    def interrupted(signum, _frame):
        raise InterruptedError(f"interrupted by signal {signum}")
    for sig in (signal.SIGINT, signal.SIGTERM):
        signal.signal(sig, interrupted)
    result = {
        "status": "running", "scope": "standalone smoke, not a language ranking",
        "host": HOST, "protocol": "RESP2, plaintext", "pipeline": a.pipeline,
        "clients": 1, "threads": 1, "request_budget": REQUESTS, "keys": KEYS,
        "payload_bytes": len(VALUE), "expected": COUNTS, "rows": {},
    }
    write_json(status_file, result)
    def run_and_capture(cmd, label, cap, env=None):
        start = time.monotonic()
        with (dest / f"{label}.stdout").open("xb") as out, (dest / f"{label}.stderr").open("xb") as err:
            process = sp.Popen([str(x) for x in cmd], stdin=sp.DEVNULL, stdout=out,
                               stderr=err, env=env, cwd=dest, start_new_session=True)
            try:
                code = process.wait(timeout=remaining(cap))
            finally:
                if process.poll() is None:
                    try:
                        kill_process_tree(process)
                    except ProcessLookupError:
                        pass
                    process.wait(timeout=3)
        require(code == 0, f"{label} failed with exit {code}; inspect its logs")
        return round(1000 * (time.monotonic() - start), 3)
    try:
        run_and_capture([tool, "--version"], "memtier-version", 10)
        run_and_capture([redis, "--version"], "redis-version", 10)
        version = (dest / "memtier-version.stdout").read_text(errors="replace") + (dest / "memtier-version.stderr").read_text(errors="replace")
        require(re.search(r"(?<![\d.])" + re.escape(VERSION) + r"(?![\d.])", version), f"expected memtier_benchmark {VERSION}")
        server_version = (dest / "redis-version.stdout").read_text().strip()
        require(re.match(r"(Redis|Valkey) server\b", server_version, re.IGNORECASE),
                "supplied binary did not identify itself as a Redis or Valkey server")
        result.update(memtier_version=version.strip(), memtier_sha256=file_hash(tool),
                      redis_version=server_version,
                      redis_sha256=file_hash(redis))
        trace = dest / "commands.monitor"
        stream_trace(trace)
        result["trace_sha256"] = file_hash(trace)
        profiles = [
            ("memtier", [tool, f"--server={HOST}", "--protocol=resp2", "--threads=1",
                         "--clients=1", f"--requests={REQUESTS}", "--run-count=1",
                         f"--pipeline={a.pipeline}", "--hide-histogram",
                         f"--monitor-input={trace}", "--monitor-pattern=S",
                         "--command=__monitor_line@__", f"--json-out-file={dest / 'memtier-raw.json'}"]),
        ]
        if cp3:
            result["cp3_client_sha256"] = file_hash(cp3)
            profiles.append(("cp3", [cp3]))
        for language in dict.fromkeys(a.peer or []):
            project = dest / "peers" / language
            def invoke(argv):
                run_and_capture(argv, language + "-build", 120)
            command = build_peer(language, Path(__file__).resolve().parents[5] / "benchmarks/industry/cases/memtier" / "resp2" / language, project, invoke, cpp_flags=["-lws2_32"] if os.name=="nt" and language=="cpp" else ())
            profiles.append((language, command))
        for label, argv in profiles:
            port = free_port()
            local = dest / (label + "-redis")
            local.mkdir()
            server_cmd = [redis, "--bind", HOST, "--port", str(port), "--protected-mode", "yes",
                          "--save", "", "--appendonly", "no", "--daemonize", "no", "--dir", local,
                          "--maxmemory", "32mb", "--maxmemory-policy", "noeviction"]
            with (local / "server.log").open("xb") as log:
                server = sp.Popen([str(x) for x in server_cmd], stdin=sp.DEVNULL, stdout=log,
                                  stderr=sp.STDOUT, cwd=local, start_new_session=True)
                try:
                    ready_before = time.monotonic() + remaining(10)
                    while time.monotonic() < ready_before:
                        require(server.poll() is None, "private Redis exited; inspect server.log")
                        try:
                            info = resp(port, "INFO", "server").decode("ascii")
                            if re.search(rf"(?m)^process_id:{server.pid}\r?$", info):
                                require(resp(port, "PING") == b"PONG", "Redis ping failed")
                                break
                        except OSError:
                            pass
                        time.sleep(0.04)
                    else:
                        raise RuntimeError("could not verify privately launched Redis PID on loopback")
                    require(resp(port, "DBSIZE") == 0, "expected an empty Redis instance")
                    before = counter(port)
                    cmd = list(argv) + ([f"--port={port}"] if label == "memtier" else [])
                    env = dict(os.environ, CP3_MEMTIER_PORT=str(port)) if label != "memtier" else None
                    wall_ms = run_and_capture(cmd, label, 30, env)
                    after = counter(port)
                    observed = {name: after[name] - before[name] for name in COUNTS}
                    require(observed == COUNTS, f"{label}: Redis observed {observed}, expected {COUNTS}")
                    require(resp(port, "DBSIZE") == KEYS, "wrong number of final Redis keys")
                    require(all(resp(port, "GET", PREFIX + str(i)) == VALUE.encode("ascii") for i in range(1, KEYS + 1)),
                            "wrong final Redis values")
                    if label == "memtier":
                        native = json.loads((dest / "memtier-raw.json").read_text())["ALL STATS"]["Totals"]
                        require(native["Count"] == REQUESTS and native["Connection Errors"] == 0
                                and native.get("Errors", 0) == 0 and native["Misses/sec"] == 0,
                                "memtier counters did not confirm the full successful query mix")
                    else:
                        require(normalized_text((dest / f"{label}.stdout").read_bytes()) == b"sets=64 gets=192 verified=192\n"
                                and not (dest / f"{label}.stderr").stat().st_size, f"{label} read-output oracle failed")
                    result["rows"][label] = {"commands": observed, "keys_verified": KEYS,
                                             "spawn_to_exit_ms_smoke_only": wall_ms, "argv": [str(x) for x in cmd]}
                finally:
                    if server.poll() is None:
                        server.terminate()
                        try:
                            server.wait(timeout=5)
                        except sp.TimeoutExpired:
                            server.kill()
                            server.wait(timeout=3)
        result["status"] = "verified"
        write_json(status_file, result)
        record_receipt(f"memtier-pipeline-{a.pipeline}", {
            **{key: result[key] for key in ("status", "scope", "pipeline", "request_budget",
                "redis_version", "memtier_sha256", "redis_sha256", "trace_sha256")},
            "memtier_version": result["memtier_version"].splitlines()[0],
            "rows": {name: {key: value for key, value in row.items() if key != "argv"}
                     for name, row in result["rows"].items()}})
        print(json.dumps(result, indent=2))
    except Exception as err:
        result.update(status="failed", error=str(err))
        write_json(status_file, result)
        raise

if __name__ == "__main__":
    if "--portable" in sys.argv:
        import portable
        sys.exit(portable.main([arg for arg in sys.argv[1:] if arg != "--portable"]))
    main()
