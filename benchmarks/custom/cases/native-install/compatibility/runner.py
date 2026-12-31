"""Measure CP3's header importer and compare fixed ABI bindings separately."""

import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

import benchlib as bl
from headers import SDK, directory, install, profiles


def summarize(items, title):
    rows = [[name, entry["accepted"], entry["total"]] for name, entry in items.items()]
    if len(rows) > 1:
        rows.append(["all", *map(sum, zip(*(row[1:] for row in rows)))])
    return {"title": title,
            "columns": ["SDK", "accepted", "reported", "accepted %"],
            "values": [[name, accepted, total, f"{accepted / total:.2%}"]
                       for name, accepted, total in rows]}


def external_summary(headers, inventories):
    rows = []
    for name, item in inventories.items():
        reported = headers[name]
        external = set(item["fixed"]) | set(item["excluded"])
        bound = external.intersection(reported["accepted_names"])
        rejected = external.intersection(reported["rejected"])
        item["unreported"] = sorted(external - bound - rejected)
        rows.append([name, len(bound), len(rejected), len(item["unreported"]), len(external)])
    rows.append(["all", *map(sum, zip(*(row[1:] for row in rows)))])
    return {"title": "CP3 direct bindings against independent Clang external C names",
            "columns": ["SDK", "bound", "rejected", "unreported", "external", "bound %"],
            "values": [[*row, f"{row[1] / row[-1]:.2%}"] for row in rows]}


def match_prototypes(work, sdks, report):
    if not (os.environ.get("CP3_BENCH_CLANGXX") or shutil.which("clang++")):
        report["notes"].append("Skipped the matched prototype comparison. Set CP3_BENCH_CLANGXX.")
        return
    try:
        from signatures import inventory, compare
    except ImportError as exc:
        report["notes"].append(f"Skipped the matched prototype comparison. {exc}")
        return
    inventories = report["inventories"] = {}
    for sdk in sdks:
        if sdk.name not in report["headers"]:
            continue
        target = report["headers"][sdk.name]["target"]
        try:
            fixed, excluded = inventory(sdk, target)
            inventories[sdk.name] = {"fixed": fixed, "excluded": excluded}
        except (RuntimeError, OSError, ValueError, subprocess.SubprocessError) as exc:
            report["failures"].append(f"Failed to enumerate {sdk.name}. {exc}")
    if inventories:
        report["tables"].append(external_summary(report["headers"], inventories))
        here = Path(os.environ.get("BENCH_CASE_DIR", Path(__file__).resolve().parent))
        table, shapes, results = compare(work, bl.CP3C, inventories, here, report["notes"])
        report["shapes"] = shapes
        report["rejected_shapes"] = results
        report["tables"].append(table)
        report["notes"].append("Matched probes use generated symbols. They measure ABI binding construction only.")


def measure(work, report):
    if not bl.CP3C or not bl.CP3C.is_file():
        report["failures"].append("Missing cp3c")
        return
    (work / "config").mkdir(parents=True, exist_ok=True)
    (work / "config/package.json").write_text(
        '{"name":"native-compatibility","version":"0.1.0","main":"main.cp3"}')
    skipped = []
    sdks = list(profiles(skipped))
    for sdk in sdks:
        print(f"state:running-lang:cp3 / {sdk.name}", flush=True)
        try:
            report["headers"][sdk.name] = install(bl.CP3C, work, sdk)
        except (RuntimeError, OSError, ValueError, subprocess.SubprocessError) as exc:
            report["failures"].append(f"Failed to import {sdk.name}. {exc}")
    if report["headers"]:
        report["tables"].append(summarize(report["headers"],
            "CP3 native-install, distinct accepted or rejected public function names"))
    if path := directory("OPENCV"):
        print("state:running-lang:cp3 / opencv_cuda", flush=True)
        sdk = SDK("opencv_cuda", path, "opencv2/core/cuda.hpp", "cv::cuda::")
        try:
            report["cpp_headers"] = {sdk.name: install(bl.CP3C, work, sdk)}
            report["tables"].append(summarize(report["cpp_headers"],
                "C++ only, cv::cuda free function names (excluded from C totals)"))
        except (RuntimeError, OSError, ValueError, subprocess.SubprocessError) as exc:
            report["failures"].append(f"Failed to import {sdk.name}. {exc}")
    report["notes"].append("Header acceptance excludes unreported declarations. No SDK binaries are invoked.")
    if skipped:
        report["notes"].append("Unset optional SDK inputs (CP3_BENCH_*) include " + ", ".join(skipped))
    if report["failures"]:
        report["notes"].append("Incomplete survey. Check the failed imports before interpreting the totals.")
    print("state:running-lang:matched prototypes", flush=True)
    match_prototypes(work, sdks, report)


def main():
    bl._case_parser().parse_args()
    print("state:started", flush=True)
    report = {"table": "report", "header": "Native Install / C API compatibility",
              "tables": [], "notes": [], "headers": {}, "failures": []}
    bl.BUILD.mkdir(parents=True, exist_ok=True)
    try:
        with tempfile.TemporaryDirectory(dir=bl.BUILD) as folder:
            measure(Path(folder), report)
    except (RuntimeError, OSError, ValueError, subprocess.SubprocessError) as exc:
        report["failures"].append(str(exc))
    print("state:done", flush=True)
    print("RESULT " + json.dumps(report))
    return int(bool(report["failures"]))


if __name__ == "__main__":
    sys.exit(main())
