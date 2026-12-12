#!/usr/bin/env python3
"""Assemble the private Clang installation consumed by CP3 release packaging."""

import argparse
import os
from pathlib import Path
import platform
import re
import shutil
import subprocess
import tempfile

NOTICES = Path(__file__).resolve().parents[1] / "third_party" / "toolchain-notices"


def output(*args):
    return subprocess.check_output(args, text=True, stderr=subprocess.STDOUT).strip()


def copy(source, destination):
    destination.parent.mkdir(parents=True, exist_ok=True)
    shutil.copy2(source, destination)


def require_version(program, version):
    if not re.search(rf"\b{re.escape(version)}\b", output(program, "--version")):
        raise ValueError(f"{program} must be version {version}")


def copy_resources(driver, root, architecture):
    source = Path(output(driver, "--no-default-config", "-print-resource-dir"))
    resource = root / "lib" / "clang" / source.name
    shutil.copytree(source / "include", resource / "include")
    for library in source.glob("lib/*/*"):
        if library.is_file() and architecture in library.name and (
            "builtins" in library.name or "profile" in library.name
        ):
            copy(library, resource / "lib" / library.parent.name / library.name)


def bundle_windows(args, root):
    version = "23.1.4"
    gcc_version = "16.1.0"
    triple = "x86_64-w64-mingw32"
    llvm = args.llvm / "bin"
    gcc = args.gcc.parent.parent
    driver = llvm / "clang++.exe"
    linker = args.lld or llvm / "ld.lld.exe"
    require_version(driver, version)
    require_version(linker, version)
    if output(args.gcc, "-dumpfullversion") != gcc_version:
        raise ValueError(f"{args.gcc} must be WinLibs GCC {gcc_version}")
    winlibs = (gcc / "version_info.txt").read_text(encoding="utf-8")
    if "gcc-16.1.0-mingw-w64ucrt-14.0.0-r2" not in winlibs:
        raise ValueError("expected WinLibs GCC 16.1.0 / MinGW-w64 14.0.0 UCRT r2")

    for source, name in ((driver, "clang++.exe"), (linker, "ld.lld.exe"),
                         (llvm / "libclang.dll", "libclang.dll")):
        copy(source, root / "bin" / name)
    copy_resources(driver, root, "x86_64")
    sysroot = root / "sysroot"
    shutil.copytree(gcc / "include" / "c++" / gcc_version,
                    sysroot / "include" / "c++" / gcc_version)
    shutil.copytree(gcc / triple / "include", sysroot / triple / "include")
    for library in (gcc / triple / "lib").iterdir():
        if library.suffix in (".a", ".o") and library.is_file():
            copy(library, sysroot / triple / "lib" / library.name)
    gcc_lib = Path("lib") / "gcc" / triple / gcc_version
    for name in ("libgcc.a", "libgcc_eh.a", "crtbegin.o", "crtend.o", "crtfastmath.o"):
        copy(gcc / gcc_lib / name, sysroot / gcc_lib / name)
    for name in ("libstdc++.a", "libstdc++exp.a", "libstdc++fs.a", "libsupc++.a",
                 "libatomic.a", "libssp.a", "libssp_nonshared.a"):
        copy(gcc / "lib" / name, sysroot / "lib" / name)
    copy(gcc / "version_info.txt", root / "notices" / "WinLibs.txt")
    shutil.copytree(NOTICES, root / "notices", dirs_exist_ok=True)
    (root / "sysroot-version.txt").write_text(winlibs.splitlines()[0] + "\n",
                                             encoding="utf-8")
    return version


# These shared libraries are supplied by the consumer's glibc runtime. Keep
# them together with its dynamic loader. Development inputs used to *link*
# generated programs are copied separately into the sysroot.
GLIBC_LIBRARIES = re.compile(
    r"^(?:ld-linux.*|lib(?:c|m|mvec|pthread|dl|rt|util|resolv|anl)\.so(?:\..*)?)$"
)

GLIBC_REQUIREMENT = re.compile(r"GLIBC_(\d+)\.(\d+)")


def glibc_floor(text):
    """Highest GLIBC_x.y version requirement in `readelf -V` output."""
    floor = None
    for major, minor in GLIBC_REQUIREMENT.findall(text):
        version = (int(major), int(minor))
        if floor is None or version > floor:
            floor = version
    return floor


def record_glibc_floor(root):
    """Record the oldest glibc the bundled binaries/libraries can run on.

    The shared libraries copied by copy_shared_dependencies come from
    this build host, so they may require GLIBC versions newer than a
    user's host provides (Debian 13 ships glibc 2.41; a libedit.so.2
    built against GLIBC_2.42 then fails to load with "version
    GLIBC_2.42 not found"). `cp3 doctor` compares this floor against
    the host glibc and flags the mismatch before it bites mid-build.
    """
    floor = None
    candidates = [root / "bin" / name for name in ("clang++", "ld.lld")]
    candidates += sorted((root / "lib").glob("*.so*"))
    for candidate in candidates:
        if not candidate.is_file():
            continue
        try:
            text = output("readelf", "-V", str(candidate))
        except (OSError, subprocess.CalledProcessError):
            continue
        version = glibc_floor(text)
        if version is not None and (floor is None or version > floor):
            floor = version
    if floor is None:
        raise ValueError(
            "no GLIBC version requirements found in bundled binaries "
            "(is readelf available on this host?)"
        )
    (root / "glibc-min.txt").write_text(f"{floor[0]}.{floor[1]}\n", encoding="ascii")
    print(f"Bundled binaries require glibc >= {floor[0]}.{floor[1]}")


def copy_shared_dependencies(binaries, root, patchelf):
    libraries = root / "lib"
    copied = set()
    packages = set()
    for binary in binaries:
        for line in output("ldd", binary).splitlines():
            if "=> not found" in line:
                raise ValueError(f"{binary} has an unresolved dependency: {line.strip()}")
            match = re.match(r"\s*(\S+)\s+=>\s+(\S+)\s+\(", line)
            if not match:
                continue
            name, source = match.groups()
            if GLIBC_LIBRARIES.fullmatch(name) or name in copied:
                continue
            dependency = Path(source).resolve()
            copy(dependency, libraries / name)
            copied.add(name)
            owner = output("dpkg-query", "-S", dependency).split(": ", 1)[0]
            packages.add(owner.split(":", 1)[0])
    for package in packages:
        notice = Path("/usr/share/doc") / package / "copyright"
        copy(notice, root / "notices" / f"{package}.txt")
    for name in copied | {"libclang.so"}:
        subprocess.run([patchelf, "--set-rpath", "$ORIGIN", libraries / name],
                       check=True)
    for name in ("clang++", "ld.lld"):
        subprocess.run([patchelf, "--set-rpath", "$ORIGIN/../lib", root / "bin" / name],
                       check=True)


def bundle_linux(args, root):
    version = "21.1.8"
    gcc_version = "15.2.0"
    driver = args.llvm / "bin" / "clang++"
    linker = args.lld or args.llvm / "bin" / "ld.lld"
    libclang = args.llvm / "lib" / "libclang-21.so.21"
    require_version(driver, version)
    require_version(linker, version)
    if output(args.gcc, "-dumpfullversion") != gcc_version:
        raise ValueError(f"{args.gcc} must be GCC {gcc_version}")
    triple = output(args.gcc, "-print-multiarch")
    expected = {"x86_64": "x86_64-linux-gnu", "aarch64": "aarch64-linux-gnu"}
    if triple != expected.get(platform.machine()):
        raise ValueError(f"unsupported Linux target {triple!r}")
    architecture = triple.split("-")[0]
    copy(driver, root / "bin" / "clang++")
    copy(linker, root / "bin" / "ld.lld")
    copy(libclang, root / "lib" / "libclang.so")
    copy_shared_dependencies((driver, linker, libclang), root, args.patchelf)
    record_glibc_floor(root)
    copy_resources(driver, root, architecture)

    sysroot = root / "sysroot"
    sysroot_packages = ("libc6-dev", "linux-libc-dev", "libc6", "libstdc++-15-dev")
    for package in sysroot_packages:
        for path in map(Path, output("dpkg-query", "-L", package).splitlines()):
            if not path.is_file():
                continue
            if str(path).startswith("/usr/include/") or (
                path.parent.name in (triple, "lib64")
                and (path.name.endswith(".o") or GLIBC_LIBRARIES.fullmatch(path.name)
                     or path.name.startswith(("libc_nonshared", "libpthread",
                                              "libdl.", "librt.")))
            ):
                copy(path, sysroot / path.relative_to("/"))
    gcc_lib = Path(output(args.gcc, "-print-libgcc-file-name")).parent
    for name in ("crtbegin.o", "crtbeginS.o", "crtbeginT.o", "crtend.o", "crtendS.o",
                 "crtfastmath.o", "libgcc.a", "libgcc_eh.a", "libgcc_s.so",
                 "libstdc++.a", "libstdc++fs.a", "libstdc++exp.a", "libatomic.a"):
        copy(gcc_lib / name, sysroot / gcc_lib.relative_to("/") / name)
    for name in ("libgcc_s.so.1", "libstdc++.so.6"):
        copy(root / "lib" / name, sysroot / "usr" / "lib" / triple / name)
    # The glibc linker scripts can name files under /lib or /lib64. The
    # distribution merges those directories with their /usr counterparts.
    for path in (sysroot / "usr" / "lib" / triple).iterdir():
        if GLIBC_LIBRARIES.fullmatch(path.name):
            copy(path, sysroot / "lib" / triple / path.name)
        if path.name.startswith("ld-linux"):
            copy(path, sysroot / "lib64" / path.name)
    for package in ("clang-21", "lld-21", "libc6", "linux-libc-dev", "libstdc++-15-dev"):
        notice = Path("/usr/share/doc") / package / "copyright"
        if not notice.is_file() and package == "lld-21":
            # LLD can be supplied as an extracted package on the build host.
            notice = linker.resolve().parents[3] / "share" / "doc" / package / "copyright"
        copy(notice, root / "notices" / f"{package}.txt")
    pins = output("dpkg-query", "-W", *sysroot_packages)
    (root / "sysroot-version.txt").write_text(pins + "\n", encoding="utf-8")
    return version


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--llvm", type=Path, required=True, help="LLVM installation root")
    parser.add_argument("--gcc", type=Path, required=True, help="GCC or g++ executable")
    parser.add_argument("--lld", type=Path, help="override the LLD executable")
    parser.add_argument("--patchelf", default="patchelf", help="Linux patchelf executable")
    parser.add_argument("--out", type=Path, required=True, help="new bundle directory")
    args = parser.parse_args()
    args.llvm = args.llvm.resolve()
    args.gcc = args.gcc.absolute()
    if args.lld:
        args.lld = args.lld.absolute()
    if args.out.exists():
        parser.error(f"output already exists: {args.out}")
    args.out.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix="cp3-toolchain-", dir=args.out.parent) as work:
        root = Path(work) / "toolchain"
        try:
            if os.name == "nt" and platform.machine().lower() in ("amd64", "x86_64"):
                version = bundle_windows(args, root)
            elif platform.system() == "Linux":
                version = bundle_linux(args, root)
            else:
                parser.error("build the bundle on Windows x64 or a Linux target host")
        except (ValueError, OSError, subprocess.CalledProcessError) as exc:
            parser.exit(1, f"cannot assemble toolchain: {exc}\n")
        (root / "version.txt").write_text(version + "\n", encoding="ascii")
        shutil.move(root, args.out)
    print(f"Bundled Clang {version} in {args.out}")


if __name__ == "__main__":
    main()
