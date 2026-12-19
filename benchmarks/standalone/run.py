#!/usr/bin/env python3
"""Build and check one of the native ABI benchmark clients on Windows or Linux."""

import argparse
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import time


ROOT = Path(__file__).resolve().parent
WINDOWS = os.name == "nt"
PEERS = ("cpp", "go", "rust", "python", "java")


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("case", choices=("pcm-gain", "string-list"))
    parser.add_argument("language", help="cp3 (PCM), fresh/named (string list), or " + ", ".join(PEERS))
    parser.add_argument("workdir", type=Path, help="new directory for the SDK and client build")
    parser.add_argument("--cp3c", default=os.environ.get("CP3C", "cp3c"), help="CP3 compiler executable")
    parser.add_argument("--build-only", action="store_true", help="prepare the application without executing it")
    args = parser.parse_args()
    cp3_clients = ("cp3",) if args.case == "pcm-gain" else ("fresh", "named")
    if args.language not in (*cp3_clients, *PEERS):
        parser.error(f"{args.case}: choose from {', '.join((*cp3_clients, *PEERS))}")

    source = ROOT / args.case
    work = args.workdir.resolve()
    work.mkdir(parents=True, exist_ok=False)
    library = "pcm" if args.case == "pcm-gain" else "words"
    shared = work / (f"{library}.dll" if WINDOWS else f"lib{library}.so")
    app = work / ("app.exe" if WINDOWS else "app")
    env = os.environ.copy()
    loader_path = "PATH" if WINDOWS else "LD_LIBRARY_PATH"
    env[loader_path] = str(work) + os.pathsep + env.get(loader_path, "")
    env["CP3_NO_UPDATE_CHECK"] = "1"
    deadline = time.monotonic() + 600

    def invoke(argv: list[str], capture: bool = False) -> str:
        result = subprocess.run(argv, cwd=work, env=env, text=True, encoding="utf-8",
                                stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                                timeout=max(1, deadline - time.monotonic()))
        if result.returncode or (capture and result.stderr):
            raise RuntimeError(f"{argv[0]} failed ({result.returncode})\n{result.stdout}{result.stderr}")
        return result.stdout

    cc = env.get("CC") or ("gcc" if WINDOWS else "cc")
    cxx = env.get("CXX") or ("g++" if WINDOWS else "c++")
    shared_flags = ([f"-Wl,--out-implib,{work / f'lib{library}.a'}"] if WINDOWS
                    else ["-fPIC", f"-Wl,-soname,lib{library}.so"])
    invoke([cc, "-std=c11", "-O3", "-shared", *shared_flags,
            str(source / f"{library}.c"), "-o", str(shared)])

    language = args.language
    if language in cp3_clients:
        entry = "main.cp3" if language == "cp3" else f"{language}.cp3"
        shutil.copy2(source / entry, work / "main.cp3")
        (work / "package.json").write_text(json.dumps({"name": args.case, "version": "1.0.0",
                                                      "main": "main.cp3"}), encoding="utf-8")
        compiler = shutil.which(args.cp3c) or str(Path(args.cp3c).resolve())
        invoke([compiler, "native-install", str(source / f"{library}.h"), "--name", library,
                "--lib-dir", str(work), "--link", library])
        toolchain = env.get("CP3_TOOLCHAIN")
        invoke([compiler, "build", "main.cp3", "--release", *([f"--toolchain={toolchain}"] if toolchain else [])])
        command = [str(work / ".cp3" / "out" / ("main.exe" if WINDOWS else "main"))]
    elif language == "cpp":
        invoke([cxx, "-std=c++20", "-O3", str(source / "cpp.cpp"), f"-L{work}", f"-l{library}", "-o", str(app)])
        command = [str(app)]
    elif language == "go":
        shutil.copy2(source / "go.go", work)
        shutil.copy2(source / f"{library}.h", work)
        env["CGO_ENABLED"] = "1"
        invoke(["go", "build", "-o", str(app), "go.go"])
        command = [str(app)]
    elif language == "rust":
        target = ["--target", "x86_64-pc-windows-gnu"] if WINDOWS else []
        invoke(["rustc", *target, "-C", "opt-level=3", "-L", f"native={work}",
                str(source / "rust.rs"), "-o", str(app)])
        command = [str(app)]
    elif language == "java":
        class_name = "Pcm" if library == "pcm" else "Words"
        invoke(["javac", "-encoding", "UTF-8", "--enable-preview", "--source", "21", "-d", str(work),
                str(source / f"{class_name}.java")])
        command = ["java", "--enable-preview", "--enable-native-access=ALL-UNNAMED", "-cp", str(work),
                   class_name, str(shared)]
    else:
        command = [sys.executable, str(source / "python.py"), str(shared)]

    expected = invoke([sys.executable, str(source / "oracle.py")], capture=True)
    (work / "expected.txt").write_text(expected, encoding="utf-8")
    if not args.build_only:
        actual = invoke(command, capture=True)
        (work / "actual.txt").write_text(actual, encoding="utf-8")
        if actual != expected:
            raise RuntimeError(f"expected {expected!r}, got {actual!r}")
        print(actual, end="")
    else:
        print(json.dumps(command))
    return 0


if __name__ == "__main__":
    try:
        raise SystemExit(main())
    except (OSError, RuntimeError, subprocess.TimeoutExpired) as error:
        print(error, file=sys.stderr)
        raise SystemExit(1)
