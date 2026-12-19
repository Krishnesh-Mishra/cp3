"""Build the standalone GMP adapter and install its local CP3 SDK declaration."""
import argparse
import os
from pathlib import Path
import shlex
import subprocess


def tool(key, name):
    return shlex.split(os.environ.get(key, name))


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--project", type=Path, required=True)
    p.add_argument("--cp3c", type=Path, required=True)
    args = p.parse_args()
    root = args.project.resolve()
    here = root / "src"
    sdk = root / "local-sdk"
    sdk.mkdir()
    if os.environ.get("GMP_ROOT"):
        gmp = Path(os.environ["GMP_ROOT"]).resolve()
        cflags = ["-I" + str(gmp / "include")]
        if os.name == "nt": cflags.append("-DGMP_STATICLIB")
        libdir = str(gmp / "lib")
    else:
        cflags = shlex.split(subprocess.check_output(
            [*tool("PKG_CONFIG", "pkg-config"), "--cflags", "gmp"], text=True))
        libdir = subprocess.check_output(
            [*tool("PKG_CONFIG", "pkg-config"), "--variable=libdir", "gmp"], text=True).strip()
    if not libdir:
        raise RuntimeError("GMP development SDK has no library directory")
    subprocess.run([*tool("CC", "gcc" if os.name == "nt" else "cc"), "-std=c11", "-O3", "-Wall", "-Wextra",
                    "-Werror", *([] if os.name == "nt" else ["-fPIC"]), *cflags, "-c", str(here / "integers.c"),
                    "-o", str(sdk / "integers.o")], check=True)
    subprocess.run([*tool("AR", "ar"), "rcs", str(sdk / "libclbg_integers.a"), str(sdk / "integers.o")],
                   check=True)
    subprocess.run([str(args.cp3c), "native-install", str(here / "integers.h"),
                    "--name", "clbg-integers", "--lib-dir", str(sdk), "--lib-dir", libdir,
                    "--link", "clbg_integers", "--link", "gmp"], cwd=root, check=True)


if __name__ == "__main__":
    main()
