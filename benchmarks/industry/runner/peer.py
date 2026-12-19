"""Build standalone language peers for matched industry workloads."""
from pathlib import Path
import os
import shlex
import shutil
import subprocess
import sys

SOURCES = {
    "cpp": "main.cpp", "go": "main.go", "rust": "main.rs",
    "js": "main.mjs", "python": "main.py", "java": "Main.java",
}


def available_languages(case):
    return [lang for lang, filename in SOURCES.items() if (case / lang / filename).is_file()]


def build_peer(lang, source, project, invoke, *, cpp_flags=()):
    """Return the command for a built peer. Build invocations use the caller's deadline."""
    project.mkdir(parents=True, exist_ok=True)
    source = source.resolve()
    entry = source / SOURCES[lang]
    binary = project / ("program.exe" if os.name == "nt" else "program")
    if lang == "cpp":
        invoke(["g++", "-std=c++23", "-O3", "-ffp-contract=off", str(entry),
                "-o", str(binary), *cpp_flags])
    elif lang == "go":
        invoke(["go", "build", "-o", str(binary), str(entry)])
    elif lang == "rust":
        if (source / "Cargo.toml").is_file():
            # Cargo sources can use a pinned external library for workloads such as regex.
            target = project / "target"
            invoke(["cargo", "build", "--release", "--locked", "--manifest-path",
                    str(source / "Cargo.toml"), "--target-dir", str(target)])
            binary = target / "release" / ("program.exe" if os.name == "nt" else "program")
        else:
            invoke(["rustc", "--edition=2021", "-O", str(entry), "-o", str(binary)])
    elif lang == "js":
        return ["node", str(entry)]
    elif lang == "python":
        return [sys.executable, str(entry)]
    elif lang == "java":
        invoke(["javac", "-d", str(project), str(entry)])
        return ["java", "-cp", str(project), "Main"]
    else:
        raise ValueError(f"unsupported peer: {lang}")
    return [str(binary)]


def gmp_flags():
    return shlex.split(subprocess.check_output(
        [*shlex.split(os.environ.get("PKG_CONFIG", "pkg-config")),
         "--cflags", "--libs", "gmp"], text=True))
