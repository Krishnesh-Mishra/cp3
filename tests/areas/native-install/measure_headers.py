#!/usr/bin/env python3
"""Measure distinct public function names accepted by native-install."""

import argparse
import json
from pathlib import Path
import re
import subprocess
import tempfile


REPO = Path(__file__).resolve().parents[3]
HEADERS = {
    "brotli": "brotli/decode.h",
    "libsodium": "sodium.h",
    "libuv": "uv.h",
    "mimalloc": "mimalloc.h",
    "openssl": "openssl/ssl.h",
    "pcre2": "pcre2.h",
    "xxhash": "xxhash.h",
    "zlib": "zlib.h",
}


def public_functions(metadata):
    # A forwarding macro can add another CP3 name for the same C symbol.
    # Count that symbol once, even if it also occurs in an included header.
    hidden = set(metadata.get("headerOnly", []))
    accepted = {
        fn["cppName"] for fn in metadata["functions"]
        if fn["name"] not in hidden
        and not fn.get("macroOperator") and not fn.get("functionTemplate")
    }
    rejected = {}
    for message in metadata.get("rejected", []):
        match = re.match(r"function '([^']+)': (.*)", message)
        if match and match[1] not in accepted:
            rejected[match[1]] = match[2]
    if not accepted and not rejected:
        raise ValueError("no public functions found in the selected header")
    return {"accepted": len(accepted), "total": len(accepted) + len(rejected),
            "rejected": rejected}


def measure(compiler, work, name, header):
    command = [str(compiler), "native-install", str(header), "--name", name, "--json"]
    if name in ("brotli", "openssl"):
        command += ["--include", str(header.parent.parent)]
    if name == "pcre2":
        command += ["--define", "PCRE2_CODE_UNIT_WIDTH=8"]
    result = subprocess.run(command, cwd=work, capture_output=True, timeout=180)
    if result.returncode:
        raise RuntimeError(f"{name} installation failed\n" +
                           (result.stderr + result.stdout).decode(errors="replace"))
    metadata = Path(json.loads(result.stdout)["metadata"])
    return public_functions(json.loads(metadata.read_bytes()))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--cp3c", type=Path, required=True)
    parser.add_argument("--libpq-header", type=Path, help="also check this libpq-fe.h")
    parser.add_argument("--json", action="store_true", help="include each rejection reason")
    args = parser.parse_args()
    compiler = args.cp3c.resolve(strict=True)
    headers = {name: REPO / "vendor" / "third_party" / name / "include" / path
               for name, path in HEADERS.items()}
    if args.libpq_header:
        headers["libpq"] = args.libpq_header.resolve(strict=True)
    with tempfile.TemporaryDirectory(prefix="cp3-native-measure-") as temp:
        work = Path(temp)
        # Keep all generated bindings inside this fresh project.
        (work / "config").mkdir(parents=True, exist_ok=True)
        (work / "config/package.json").write_text(
            '{"name":"native-measure","version":"0.1.0","main":"main.cp3"}', encoding="utf-8")
        results = {name: measure(compiler, work, name, header)
                   for name, header in sorted(headers.items())}
    results["total"] = {key: sum(row[key] for row in results.values())
                        for key in ("accepted", "total")}
    if args.json:
        print(json.dumps(results, indent=2))
        return
    for name, row in results.items():
        fraction = row["accepted"] / row["total"]
        print(f"{name:12} {row['accepted']:5}/{row['total']:<5} {fraction:7.2%}")


if __name__ == "__main__":
    main()
