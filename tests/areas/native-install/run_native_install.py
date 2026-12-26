#!/usr/bin/env python3
"""Build a native fixture, install its headers, and verify the consuming CP3 programs."""

from __future__ import annotations

import argparse
import ctypes
import difflib
import json
import os
from pathlib import Path
import shutil
import sys
import tempfile


ROOT = Path(__file__).resolve().parent
REPO_ROOT = ROOT.parents[2]
sys.path.insert(0, str(ROOT.parents[1] / "runner"))
from run_tests import _decode, _find_compiler, _run_bounded


LIBRARY = "cp3_native_install_fixture"
HEADERS = {
    "argument_lists": "argument_lists.h",
    "async_jobs": "async_jobs.h",
    "bare": "bare.h",
    "c_only": "c_only.h",
    "cpp_values": "cpp_values.hpp",
    "extensions": "extensions.h",
    "expression_macros": "expression_macros.h",
    "forward": "forward.h",
    "general_union": "general_union.h",
    "guarded": "guarded.h",
    "header_tree": "header_tree.h",
    "layout": "layout.h",
    "native_types": "native_types.h",
    "pointer_contracts": "pointer_contracts.h",
    "queued_callbacks": "queued_callbacks.h",
    "registrations": "registrations.h",
    "templates": "templates.hpp",
}
HEADER_ONLY_BINDINGS = {"cpp_values", "templates"}
MANIFEST = {"name": "native-install-consumer", "version": "0.1.0", "main": "main.cp3"}


class CaseFailure(Exception):
    """An unsuccessful build, install, or verification step."""


def executable(override: str | None, defaults: tuple[str, ...]) -> str:
    for name in (override,) if override else defaults:
        if found := shutil.which(name):
            return str(Path(found).resolve())
    options = override or ", ".join(defaults)
    raise ValueError(f"could not find an executable for {options}")


def command(argv: list[str], cwd: Path, timeout: float, stage: str,
            exit_code: int = 0) -> tuple[str, str]:
    rc, stdout, stderr = _run_bounded(argv, cwd, timeout)
    out, err = _decode(stdout), _decode(stderr)
    if rc != exit_code:
        result = f"timed out after {timeout:g}s" if rc is None else f"exited {rc}, expected {exit_code}"
        raise CaseFailure(f"{stage} {result}\n{argv!r}\n{out}{err}".rstrip())
    return out, err


def build_library(cc: str, ar: str, flags: list[str], root: Path, timeout: float,
                  standalone: bool) -> Path:
    sdk = root / "sdk"
    shutil.copytree(ROOT / "sdk", sdk)
    library_dir = sdk / "lib"
    library_dir.mkdir()
    objects = []
    for source in sorted((sdk / "src").glob("*.c")):
        object_path = library_dir / (source.stem + ".o")
        command([cc, "-std=c11", *flags, "-I", str(sdk / "include"),
                 "-c", str(source), "-o", str(object_path)],
                sdk, timeout, f"compile {source.name}")
        objects.append(str(object_path))
    archive = library_dir / f"lib{LIBRARY}.a"
    command([ar, "rcs", str(archive), *objects], sdk, timeout, "create the C archive")
    if standalone and os.name == "nt":
        command([cc, *flags, "-shared", str(library_dir / "bare.o"),
                 "-o", str(library_dir / "standalone.dll")], sdk, timeout, "create standalone DLL")
    return sdk


def verify_case(case: Path, cp3c: str, sdk: Path, root: Path,
                target: str | None, timeout: float) -> None:
    spec = json.loads((case / "output.json").read_text(encoding="utf-8"))
    binding = spec["binding"]
    work = root / case.name
    work.mkdir()
    shutil.copy2(case / "main.cp3", work / "main.cp3")
    consumer_source = case / "consumer.cp3"
    manifest = dict(MANIFEST)
    if consumer_source.is_file():
        manifest.update(name=case.name, type="package", version="1.0.0")
    (work / "package.json").write_text(json.dumps(manifest), encoding="utf-8")
    header = sdk / "include" / "native_cases" / HEADERS[binding]
    argv = [cp3c, "native-install", str(header), "--name", binding]
    library = "standalone" if spec.get("standaloneDll") and os.name == "nt" else LIBRARY
    if binding not in HEADER_ONLY_BINDINGS:
        argv += ["--lib-dir", str(sdk / "lib"), "--link", library]
    if spec.get("longDoubleAsF64"):
        argv += ["--long-double-as-f64"]
    for pointer_args in spec.get("pointerArgs", []):
        argv += ["--pointer-args", pointer_args]
    for handle_output in spec.get("handleOutputs", []):
        argv += ["--handle-output", handle_output]
    install_target = spec.get("installTarget", target)
    if install_target:
        argv += ["--target", install_target]
    install_out, install_err = command(argv, work, timeout, "native-install")

    # Verify that the installer produced a real binding to this build of the SDK.
    # The consumer then exercises it through import native rather than a shim.
    binding_dir = work / ".cp3" / "native" / binding
    if not (binding_dir / "index.cp3").is_file():
        raise CaseFailure(f"native-install did not write index.cp3\n{install_out}{install_err}")
    metadata = json.loads((binding_dir / "native.json").read_text(encoding="utf-8"))
    variant_dir = binding_dir
    if metadata.get("schema") == "cp3-native-binding/2":
        targets = list(metadata["targets"])
        if len(targets) != 1:
            raise CaseFailure(f"expected one installed target, got {targets}")
        variant_dir = binding_dir / "targets" / targets[0]
        metadata = json.loads((variant_dir / "bindings.json").read_text(encoding="utf-8"))
    if bool(metadata.get("cHeaders")) != (binding in ("bare", "c_only")):
        raise CaseFailure(f"native-install selected the wrong header mode for {header.name}")
    if binding == "c_only":
        facade = "cp3-native-c_only.hpp"
        include_dirs = [work / directory for directory in metadata.get("includeDirs", [])]
        if metadata.get("headers") != [facade] or not any((directory / facade).is_file() for directory in include_dirs):
            raise CaseFailure("native-install did not use the generated C-only facade")
    if binding not in HEADER_ONLY_BINDINGS and library not in metadata.get("linkNames", []):
        raise CaseFailure("native-install did not register the compiled C archive")

    if consumer_source.is_file():
        archive = root / f"{case.name}.cp3pak"
        command([cp3c, "publish", "--out", str(archive)], work, timeout, "publish native package")
        work = root / f"{case.name}-consumer"
        work.mkdir()
        (work / "package.json").write_text(json.dumps(MANIFEST), encoding="utf-8")
        shutil.copy2(consumer_source, work / "main.cp3")
        command([cp3c, "install", str(archive)], work, timeout, "install native package")

    out, err = command([cp3c, spec["mode"], "main.cp3"], work, timeout,
                       f"CP3 {spec['mode']}", spec["exitCode"])
    if "stdout" in spec and out != spec["stdout"]:
        diff = "".join(difflib.unified_diff(spec["stdout"].splitlines(keepends=True),
                                            out.splitlines(keepends=True),
                                            fromfile="expected stdout", tofile="actual stdout"))
        raise CaseFailure(f"CP3 stdout did not match:\n{diff}{err}".rstrip())
    for text in spec.get("error", {}).get("contains", []):
        if text not in err:
            raise CaseFailure(f"CP3 did not report {text!r}\n{err}".rstrip())
    if spec.get("standaloneDll") and os.name == "nt":
        dll = work / ".cp3" / "out" / "standalone.dll"
        loaded = ctypes.WinDLL(str(dll))
        free_library = ctypes.windll.kernel32.FreeLibrary
        free_library.argtypes = (ctypes.c_void_p,)
        try:
            command([cp3c, "build", "main.cp3", "--incremental"], work, timeout,
                    "rebuild with the runtime DLL already loaded")
        finally:
            free_library(loaded._handle)


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--cp3c", help="path to an already built CP3 compiler")
    parser.add_argument("--cc", help="C compiler executable, defaults to CC then clang/cc/gcc")
    parser.add_argument("--ar", help="static archiver executable, defaults to AR then llvm-ar/ar")
    parser.add_argument("--target", help="Clang target triple passed to the C compiler and native-install")
    parser.add_argument("--cflag", action="append", default=[], help="extra C compiler flag, repeatable")
    parser.add_argument("--filter", help="run only case names containing this string")
    parser.add_argument("--list-cases", action="store_true")
    parser.add_argument("--json", action="store_true", help="emit machine-readable results")
    parser.add_argument("--timeout", type=float, default=120.0, help="seconds per subprocess")
    parser.add_argument("--keep", action="store_true", help="retain successful work directories too")
    args = parser.parse_args()
    if args.timeout <= 0:
        parser.error("--timeout must be positive")
    filters = [part.strip() for part in (args.filter or "").split(",") if part.strip()]
    cases = [spec.parent for spec in sorted((ROOT / "cases").glob("*/output.json"))
             if not filters or any(part in spec.parent.name for part in filters)]
    if args.list_cases:
        names = [case.name for case in cases]
        print(json.dumps(names, indent=2) if args.json else "\n".join(names))
        return 0
    if not cases:
        parser.error("no native-install cases matched")
    try:
        default = _find_compiler() if not args.cp3c else None
        cp3c = executable(args.cp3c or (str(default) if default else None), ("cp3c",))
        cc = executable(args.cc or os.environ.get("CC"), ("clang",) if args.target else ("clang", "cc", "gcc"))
        ar = executable(args.ar or os.environ.get("AR"), ("llvm-ar", "ar"))
    except ValueError as error:
        parser.error(str(error))

    os.environ["CP3_NO_UPDATE_CHECK"] = "1"
    scratch = REPO_ROOT / "build" / "scratch" / "native-install-cases"
    scratch.mkdir(parents=True, exist_ok=True)
    scratch = scratch.resolve()
    root = Path(tempfile.mkdtemp(prefix="run-", dir=scratch))
    if not args.json:
        print(f"Native-install work directory: {root}", flush=True)
    flags = ([f"--target={args.target}"] if args.target else []) + args.cflag
    try:
        sdk = build_library(cc, ar, flags, root, args.timeout,
                            any(case.name == "standalone-library" for case in cases))
    except (OSError, CaseFailure) as error:
        if args.json:
            print(json.dumps({"workDirectory": str(root), "sdkError": str(error),
                              "results": []}, indent=2))
        else:
            print(f"FAIL SDK build: {error}", file=sys.stderr)
        return 1

    failed = 0
    results = []
    for case in cases:
        try:
            verify_case(case, cp3c, sdk, root, args.target, args.timeout)
            results.append({"case": case.name, "status": "passed"})
            if not args.json:
                print(f"PASS {case.name}", flush=True)
        except (OSError, ValueError, CaseFailure) as error:
            failed += 1
            results.append({"case": case.name, "status": "failed", "detail": str(error)})
            if not args.json:
                print(f"FAIL {case.name}: {error}", file=sys.stderr, flush=True)
    if args.json:
        print(json.dumps({"found": len(cases), "passed": len(cases) - failed,
                          "failed": failed, "results": results,
                          **({"workDirectory": str(root)} if failed or args.keep else {})}, indent=2))
    else:
        print(f"{len(cases) - failed}/{len(cases)} native-install cases passed")
    if not failed and not args.keep and root.resolve().parent == scratch:
        shutil.rmtree(root)
    return int(failed != 0)


if __name__ == "__main__":
    raise SystemExit(main())
