"""Independent C declaration inventory and matched fixed-signature probes."""

import ctypes as ct
from functools import lru_cache
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys

from clang import cindex as ci

from headers import SDK, install

if os.environ.get("CP3_LIBCLANG"):
    ci.Config.set_library_file(os.environ["CP3_LIBCLANG"])


@lru_cache
def system_headers(target):
    # Use the same target and the clang++ driver's C++ include paths. Windows
    # libclang otherwise picks the MSVC headers even for a MinGW target.
    clang = os.environ.get("CP3_BENCH_CLANGXX", "clang++")
    command = [clang, "--target=" + target, "-E", "-x", "c++", "-v", "-"]
    result = subprocess.run(command, input="", text=True, capture_output=True, timeout=30, check=True)
    search = result.stderr.split("#include <...> search starts here:")[-1].split("End of search list.")[0]
    paths = [p.strip() for p in search.splitlines() if p.strip() and Path(p.strip()).is_dir()]
    if not paths:
        raise RuntimeError("Could not discover system headers for " + target)
    return ["--target=" + target, "-nostdinc", *["-isystem" + path for path in paths]]


def abi_type(value):
    value = value.get_canonical()
    k = ci.TypeKind
    if value.kind == k.ENUM:
        return abi_type(value.get_declaration().enum_type)
    if value.kind in (k.POINTER, k.CONSTANTARRAY, k.INCOMPLETEARRAY):
        return "ptr"
    if value.kind in (k.CHAR_S, k.SCHAR, k.SHORT, k.INT, k.LONG, k.LONGLONG):
        return f"i{8 * value.get_size()}"
    if value.kind in (k.CHAR_U, k.UCHAR, k.USHORT, k.UINT, k.ULONG, k.ULONGLONG):
        return f"u{8 * value.get_size()}"
    return {k.VOID: "void", k.BOOL: "bool", k.FLOAT: "f32", k.DOUBLE: "f64"}.get(value.kind)


def free_functions(scope):
    k = ci.CursorKind
    for child in scope.get_children():
        if child.kind in (k.UNEXPOSED_DECL, k.LINKAGE_SPEC):
            yield from free_functions(child)
        elif child.kind == k.FUNCTION_DECL and child.linkage == ci.LinkageKind.EXTERNAL:
            yield child


def inventory(sdk, target):
    args = ["-x", "c++", "-std=c++20", *system_headers(target),
            *["-I" + str(root) for root in (sdk.root, *sdk.extra)],
            *["-D" + define for define in sdk.defines]]
    try:
        unit = ci.Index.create().parse(str(sdk.path), args=args,
                                      options=ci.TranslationUnit.PARSE_SKIP_FUNCTION_BODIES)
    except (ci.LibclangError, ci.TranslationUnitLoadError) as exc:
        raise RuntimeError(str(exc)) from exc
    errors = [str(d) for d in unit.diagnostics if d.severity >= ci.Diagnostic.Error]
    if errors:
        raise ValueError("; ".join(errors[:3]))
    fixed, excluded = {}, {}
    for fn in free_functions(unit.cursor):
        name = fn.spelling
        if not sdk.selected(name) or not fn.location.file:
            continue
        if not Path(fn.location.file.name).is_relative_to(sdk.root):
            continue
        if fn.mangled_name not in (name, "_" + name):
            continue
        prototype = fn.type.get_canonical()
        if prototype.kind != ci.TypeKind.FUNCTIONPROTO:
            excluded[name] = "no prototype"
            continue
        if prototype.is_function_variadic():
            excluded[name] = "variadic"
            continue
        kinds = (abi_type(fn.result_type), *map(abi_type, prototype.argument_types()))
        if None in kinds:
            excluded[name] = fn.type.spelling
            continue
        fixed[name] = kinds
    if not (fixed or excluded):
        raise ValueError("no external C function declarations found")
    return fixed, excluded


C_TYPES = {"void": "void", "ptr": "void *", "bool": "bool", "f32": "float", "f64": "double"}
PY_TYPES = {"void": None, "ptr": ct.c_void_p, "bool": ct.c_bool, "f32": ct.c_float, "f64": ct.c_double}
for bits in (8, 16, 32, 64):
    for prefix, c_prefix in (("i", "int"), ("u", "uint")):
        C_TYPES[prefix + str(bits)] = f"{c_prefix}{bits}_t"
        PY_TYPES[prefix + str(bits)] = getattr(ct, f"c_{c_prefix}{bits}")


def write_probes(work, shapes):
    # No SDK code executes. Each distinct ABI signature gets a linkable
    # stand-in symbol for testing whether a language can create its binding.
    declarations, bodies = [], []
    for name, (result, *args) in shapes.items():
        params = ", ".join(f"{C_TYPES[t]} p{i}" for i, t in enumerate(args)) or "void"
        signature = f"{C_TYPES[result]} {name}({params})"
        declarations.append(signature + ";")
        body = "" if result == "void" else "return 0;"
        bodies.append(signature + " { " + body + " }")
    (work / "probes.h").write_text(
        '#include <stdint.h>\n#include <stdbool.h>\n#ifdef __cplusplus\nextern "C" {\n#endif\n' +
        "\n".join(declarations) + "\n#ifdef __cplusplus\n}\n#endif\n")
    source = work / "probes.c"
    source.write_text('#include "probes.h"\n' + "\n".join(bodies) + "\n")
    library = work / ("probes.dll" if os.name == "nt" else "libprobes.so")
    cc = os.environ.get("CC") or ("gcc" if shutil.which("gcc") else "cc")
    flags = [] if os.name == "nt" else ["-fPIC"]
    run(work, cc, "-shared", *flags, source, "-o", library)
    return library


def run(work, *argv, **env):
    result = subprocess.run(argv, cwd=work, env={**os.environ, **env}, timeout=240,
                            capture_output=True, text=True, errors="replace")
    if result.returncode:
        raise RuntimeError(f"{argv[0]} exited {result.returncode} " + (result.stderr or result.stdout)[:700])
    return result.stdout


def python_probe(library, shapes):
    # Run in a dedicated process so Windows unloads the DLL before cleanup.
    dll = ct.CDLL(str(library))
    rejected = {}
    for name, types in shapes.items():
        try:
            ct.CFUNCTYPE(*(PY_TYPES[t] for t in types))((name, dll))
        except (AttributeError, TypeError, ValueError) as exc:
            rejected[name] = str(exc)
    return rejected


def go_probe(work, shapes):
    source = ['package probes', '// #include "probes.h"', 'import "C"']
    for name, (_, *args) in shapes.items():
        values = ["nil" if t == "ptr" else "C.bool(false)" if t == "bool" else "0" for t in args]
        source.append(f"func bind_{name}() {{ C.{name}({', '.join(values)}) }}")
    (work / "probes.go").write_text("\n".join(source) + "\n")
    # Build a cgo package archive. The compiler validates all declarations
    # and call sites without running any generated calls.
    run(work, "go", "build", "-o", "probes.a", ".", CGO_ENABLED="1", GO111MODULE="off")
    return {}


def compare(work, compiler, inventories, here, notes):
    all_shapes = sorted({shape for item in inventories.values() for shape in item["fixed"].values()})
    shapes = {f"probe{i}": value for i, value in enumerate(all_shapes)}
    names = {value: name for name, value in shapes.items()}
    library = write_probes(work, shapes)
    (work / "shapes.json").write_text(json.dumps(shapes))
    probe = install(compiler, work, SDK("probes", work, "probes.h"))
    accepted = set(probe["accepted_names"])
    results = {"cp3": {name: probe["rejected"].get(name, "absent from binding")
                       for name in shapes if name not in accepted}}
    if shutil.which("go"):
        results["go"] = go_probe(work, shapes)
    else:
        notes.append("Go unavailable")
    if shutil.which("bun"):
        # Use the stable case folder as Bun's working directory. A temporary
        # cache directory can be unavailable to Bun's Windows cwd resolver.
        results["js"] = json.loads(run(here, "bun", here / "probes.js", library, work / "shapes.json"))
    else:
        notes.append("Bun unavailable")
    results["python"] = json.loads(run(work, sys.executable, here / "signatures.py", library))
    rows = []
    for name, item in inventories.items():
        signatures = [names[s] for s in item["fixed"].values()]
        counts = [sum(symbol not in failed for symbol in signatures) for failed in results.values()]
        rows.append([name, len(item["excluded"]), len(signatures), *counts])
    rows.append(["all", *map(sum, zip(*(row[1:] for row in rows)))])
    return {"title": f"Fixed ABI prototypes ({len(shapes)} distinct shapes, pointers treated as opaque)",
            "columns": ["SDK", "excluded", "tested", *results], "values": rows}, shapes, results


if __name__ == "__main__":
    print(json.dumps(python_probe(sys.argv[1], json.loads(Path("shapes.json").read_bytes()))))
