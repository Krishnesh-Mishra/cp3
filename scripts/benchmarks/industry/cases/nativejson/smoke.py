#!/usr/bin/env python3
"""Check the public CP3 typed Canada projection against the same real input."""
import argparse
import hashlib
import json
import math
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import statistics
import time

import run
from peer import available_languages, build_peer, normalized_text
from industry_results import record_section, table
from live_results import emit


def projection(path):
    document = json.loads(path.read_bytes())
    positions = longitude = latitude = 0
    for feature in document["features"]:
        if feature["geometry"]["type"] != "Polygon":
            raise ValueError("unexpected geometry in the pinned Canada corpus")
        for ring in feature["geometry"]["coordinates"]:
            for x,y in ring:
                longitude += math.trunc(x * 10000.0)
                latitude += math.trunc(y * 10000.0)
                positions += 1
    if not positions:
        raise ValueError("empty public smoke input")
    return f"{positions}\n{longitude}\n{latitude}\n".encode("ascii")


def main():
    arg = argparse.ArgumentParser(description=__doc__)
    arg.add_argument("--upstream", type=Path, required=True)
    arg.add_argument("--cp3c", required=True)
    arg.add_argument("--language", action="append", choices=("cp3","cpp","go","js","python"))
    arg.add_argument("--reps", type=int, default=3)
    arg.add_argument("--timeout", type=float, default=180)
    arg.add_argument("--output", type=Path)
    cfg = arg.parse_args()
    if not 1 <= cfg.reps <= 30:
        arg.error("repetitions must be between 1 and 30")
    if not 0 < cfg.timeout <= 600:
        arg.error("timeout must be positive and at most 600 seconds")
    c = shutil.which(cfg.cp3c)
    if not c:
        arg.error("CP3 compiler is missing")
    upstream = cfg.upstream.resolve()
    source = upstream/"data/canada.json"
    try:
        if run.git_rev(upstream) != run.PIN["commit"] or hashlib.sha256(source.read_bytes()).hexdigest() != run.PIN["sha256"]["data/canada.json"]:
            raise ValueError("Canada input does not match pinned upstream")
        if cfg.output:
            cfg.output.mkdir(parents=True, exist_ok=True)
        work = Path(tempfile.mkdtemp(prefix="cp3-nativejson-smoke-", dir=cfg.output)).resolve()
        print(f"Public CP3 smoke output: {work}", flush=True)
        case = run.HERE / "public-projection"
        corpus = work/"canada.json"
        shutil.copyfile(source, corpus)
        if hashlib.sha256(corpus.read_bytes()).hexdigest() != run.PIN["sha256"]["data/canada.json"]:
            raise ValueError("Canada input changed while staging")
        expected = projection(corpus)
        (work/"reference.stdout").write_bytes(expected)
        rows = []
        for language in cfg.language or ["cp3", *available_languages(case)]:
            project = work / language
            result = {"language":language,"status":"failed","median_ms":None,"best_ms":None,"p95_ms":None,"peak_rss_mb":None,"runs":0,"note":""}
            rows.append(result)
            try:
                if language == "cp3":
                    shutil.copytree(case/"cp3", project)
                    run.bounded([str(Path(c).resolve()), "build", "src/index.cp3", "--release"],
                                project, work/"cp3-build.log", cfg.timeout)
                    command=[str(project/(".cp3/out/index.exe" if os.name=="nt" else ".cp3/out/index"))]
                else:
                    vendor=run.ROOT/"vendor/third_party/simdjson"
                    flags=["-I"+str(vendor/"include"),str(vendor/"src/simdjson.cpp")] if language=="cpp" else []
                    def invoke(argv):
                        run.bounded(argv,project,work/f"{language}-build.log",cfg.timeout)
                    command=build_peer(language,case/language,project,invoke,cpp_flags=flags)
                times,memory=[],[]
                result["samples_ms"] = times
                for repetition in range(cfg.reps):
                    stdout=work/f"{language}-{repetition}.stdout";rss_file=work/f"{language}-{repetition}.rss"
                    timer=shutil.which("time") if os.name=="posix" else None
                    argv=[*command,str(corpus)]
                    if timer:argv=[timer,"-f","%M","-o",str(rss_file),*argv]
                    before=time.perf_counter()
                    rss=run.bounded(argv,project,stdout,cfg.timeout)
                    if rss is not None: memory.append(rss)
                    times.append((time.perf_counter()-before)*1000)
                    if normalized_text(stdout.read_bytes())!=expected:raise ValueError("typed projection differs from reference")
                    if timer and rss_file.is_file():memory.append(int(rss_file.read_text().strip())/1024)
                result.update(status="pass",median_ms=round(statistics.median(times),3),best_ms=round(min(times),3),
                              p95_ms=round(sorted(times)[max(0,(95*len(times)+99)//100-1)],3),
                              peak_rss_mb=round(max(memory),2) if memory else None,runs=len(times))
            except (OSError, ValueError, RuntimeError, subprocess.SubprocessError) as error:
                result["note"]=str(error)
            emit("public projection", result)
            print(language,result["status"],result["note"],flush=True)
        (work / "trials.json").write_text(json.dumps(rows, indent=2), encoding="utf-8")
        record_section("nativejson-public-projection", f"Host: {sys.platform}; repetitions: {cfg.reps}; verified positions: {expected.decode().splitlines()[0]}\n\n" + table(rows,
                       ("language","status","median_ms","best_ms","p95_ms","peak_rss_mb","runs","note")))
        return 0 if all(row["status"]=="pass" for row in rows) else 1
    except (OSError, ValueError, RuntimeError, subprocess.SubprocessError) as e:
        print(str(e), file=sys.stderr)
        return 2


if __name__ == "__main__":
    sys.exit(main())
