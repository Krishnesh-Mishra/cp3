"""Build standalone language peers for matched industry workloads."""
from pathlib import Path
import os
import shlex
import signal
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
    if os.environ.get("GMP_ROOT"):
        root = Path(os.environ["GMP_ROOT"]).resolve()
        return ["-I" + str(root / "include"), "-DGMP_STATICLIB", str(root / "lib" / "libgmp.a")] if os.name == "nt" else ["-I" + str(root / "include"), "-L" + str(root / "lib"), "-lgmp"]
    return shlex.split(subprocess.check_output(
        [*shlex.split(os.environ.get("PKG_CONFIG", "pkg-config")),
         "--cflags", "--libs", "gmp"], text=True))


def kill_process_tree(process):
    """Terminate only the child process group created by a benchmark."""
    if os.name == "nt":
        subprocess.run(["taskkill", "/PID", str(process.pid), "/T", "/F"],
                       stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, check=False)
        if process.poll() is None:
            process.kill()
    else:
        try:
            os.killpg(process.pid, signal.SIGKILL)
        except ProcessLookupError:
            pass


def windows_peak_rss(process):
    """Read the kernel peak from the existing process handle, including fast exits."""
    if os.name != "nt":
        return None
    import ctypes
    from ctypes import wintypes
    class Counters(ctypes.Structure):
        _fields_ = [("cb", wintypes.DWORD), ("faults", wintypes.DWORD),
                    *[(name, ctypes.c_size_t) for name in (
                        "peak", "working", "quota_peak_paged", "quota_paged",
                        "quota_peak_nonpaged", "quota_nonpaged", "pagefile", "peak_pagefile")]]
    counters = Counters()
    counters.cb = ctypes.sizeof(counters)
    get_info = ctypes.windll.psapi.GetProcessMemoryInfo
    get_info.argtypes = [wintypes.HANDLE, ctypes.POINTER(Counters), wintypes.DWORD]
    if get_info(wintypes.HANDLE(int(process._handle)), ctypes.byref(counters), counters.cb):
        return counters.peak / 1048576
    return None


def normalized_text(data):
    return data.replace(b"\r\n", b"\n") if os.name == "nt" else data


def build_portable(case, languages, work, compiler, env, redis_package=None):
    """Build independent peers. Keep a failed build visible and run the rest."""
    commands, failures = {}, {}
    for language in dict.fromkeys(languages):
        project = work / language
        print(f"Building {case.name}/{language}", flush=True)
        try:
            with (work / f"{language}-build.log").open("wb") as log:
                def invoke(command):
                    subprocess.run(command, cwd=project, env=env, check=True,
                                   timeout=300, stdout=log, stderr=subprocess.STDOUT)
                if language == "cp3":
                    shutil.copytree(case / language, project, ignore=shutil.ignore_patterns(".cp3"))
                    if redis_package is not None:
                        # The explicit override replaces the reference in this
                        # disposable copy only. Keep the source lock intact.
                        invoke([str(compiler.resolve()), "install", str(redis_package.resolve()), "--force"])
                    elif (project / "config/lock.json").is_file():
                        invoke([str(compiler.resolve()), "install"])
                    invoke([str(compiler.resolve()), "build", "src/index.cp3", "--release"])
                    exe = "index.exe" if os.name == "nt" else "index"
                    commands[language] = [str(project / ".cp3/out" / exe)]
                else:
                    flags = ["-lws2_32"] if language == "cpp" and os.name == "nt" else []
                    commands[language] = build_peer(language, case / language, project, invoke, cpp_flags=flags)
        except (OSError, subprocess.SubprocessError, ValueError) as error:
            failures[language] = f"{type(error).__name__}, see {language}-build.log"
            print(f"{language}: {failures[language]}", flush=True)
    return commands, failures
