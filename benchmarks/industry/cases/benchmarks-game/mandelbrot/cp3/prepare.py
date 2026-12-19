"""Build the native adapter that preserves binary PBM output on Windows."""
import argparse
import os
from pathlib import Path
import shlex
import subprocess


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--project", type=Path, required=True)
    parser.add_argument("--cp3c", type=Path, required=True)
    args = parser.parse_args()
    project = args.project.resolve()
    sdk = project / "local-sdk"
    sdk.mkdir()
    compiler = shlex.split(os.environ.get("CC", "gcc" if os.name == "nt" else "cc"))
    archiver = shlex.split(os.environ.get("AR", "ar"))
    obj = sdk / "stdout.o"
    subprocess.run([*compiler, "-std=c11", "-O2", "-c", str(project / "src/stdout.c"), "-o", str(obj)], check=True)
    subprocess.run([*archiver, "rcs", str(sdk / "libpbm_stdout.a"), str(obj)], check=True)
    subprocess.run([str(args.cp3c), "native-install", str(project / "src/stdout.h"),
                    "--name", "pbm-stdout", "--lib-dir", str(sdk), "--link", "pbm_stdout"],
                   cwd=project, check=True)


if __name__ == "__main__":
    main()
