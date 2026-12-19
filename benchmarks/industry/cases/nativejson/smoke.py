#!/usr/bin/env python3
"""Check the public CP3 typed Canada projection against the same real input."""
import argparse
import hashlib
import json
import math
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

import run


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
    arg.add_argument("--timeout", type=float, default=180)
    arg.add_argument("--output", type=Path)
    cfg = arg.parse_args()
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
        project = work/"project"
        shutil.copytree(run.HERE/"public-cp3", project)
        corpus = work/"canada.json"
        shutil.copyfile(source, corpus)
        if hashlib.sha256(corpus.read_bytes()).hexdigest() != run.PIN["sha256"]["data/canada.json"]:
            raise ValueError("Canada input changed while staging")
        expected = projection(corpus)
        (work/"reference.stdout").write_bytes(expected)
        run.bounded([str(Path(c).resolve()), "build", "src/index.cp3", "--incremental"],
                    project, work/"build.log", cfg.timeout)
        run.bounded([str(project/".cp3/out/index"), str(corpus)], project, work/"cp3.stdout", cfg.timeout)
        if expected != (work/"cp3.stdout").read_bytes():
            raise ValueError(f"public typed projection differs from reference; inspect {work}")
        positions, longitude, latitude = map(int, expected.decode("ascii").splitlines())
        run.record_receipt("nativejson-public-cp3", {"status": "pass", "positions": positions,
            "longitude_sum": longitude, "latitude_sum": latitude, "timings": "not measured"})
        print(expected.decode("ascii"), end="")
        print("Public typed projection matches the reference; no performance timing.")
        return 0
    except (OSError, ValueError, RuntimeError, subprocess.SubprocessError) as e:
        print(str(e), file=sys.stderr)
        return 2


if __name__ == "__main__":
    sys.exit(main())
