"""Build the static HTTP response encoders for one CP3 target."""
import argparse
import hashlib
from pathlib import Path
import shutil
import subprocess
import tarfile
import urllib.request

ROOT = Path(__file__).resolve().parents[2]
PINS = {
    "zlib-1.4": (
        "https://zlib.net/zlib-1.4.tar.gz",
        "02dd159783677a749c04adbdd02b55b8a2bcc7e054f51b76b549199a916ad584",
    ),
    "brotli-1.2.0": (
        "https://codeload.github.com/google/brotli/tar.gz/refs/tags/v1.2.0",
        "816c96e8e8f193b40151dad7e8ff37b1221d019dbcb9c35cd3fadbfe6477dfec",
    ),
}


def unpack(name, scratch):
    url, digest = PINS[name]
    archive = scratch / (name + ".tar.gz")
    if not archive.exists():
        urllib.request.urlretrieve(url, archive)
    if hashlib.sha256(archive.read_bytes()).hexdigest() != digest:
        raise ValueError(f"Checksum mismatch for {archive}")
    with tarfile.open(archive) as source:
        source.extractall(scratch, filter="data")
    return scratch / name


def build(source, output, cmake_options, targets, jobs):
    subprocess.run(
        ["cmake", "-S", str(source), "-B", str(output), "-G", "Ninja",
         "-DCMAKE_BUILD_TYPE=Release", "-DCMAKE_POSITION_INDEPENDENT_CODE=ON",
         *cmake_options],
        check=True,
    )
    subprocess.run(
        ["cmake", "--build", str(output), "--parallel", str(jobs), "--target", *targets],
        check=True,
    )


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("target", choices=["windows-x64", "windows-arm64", "linux-x64", "linux-arm64"])
    parser.add_argument("--cc", required=True, help="C compiler for the selected target")
    parser.add_argument("--cross", action="store_true", help="Configure CMake for cross compilation")
    parser.add_argument("--scratch", type=Path, default=ROOT / "build/scratch/http-compression")
    parser.add_argument("--jobs", type=int, default=4)
    args = parser.parse_args()
    scratch = args.scratch.resolve()
    scratch.mkdir(parents=True, exist_ok=True)

    platform, arch = args.target.split("-")
    options = [f"-DCMAKE_C_COMPILER={args.cc}"]
    if args.cross:
        processor = "aarch64" if arch == "arm64" else "x86_64"
        options.extend([f"-DCMAKE_SYSTEM_NAME={platform.title()}", f"-DCMAKE_SYSTEM_PROCESSOR={processor}"])

    for name in PINS:
        source = unpack(name, scratch)
        directory = scratch / args.target / name
        vendor = ROOT / "vendor/third_party" / name.split("-")[0]
        includes = vendor / "include"
        archives = vendor / "lib" / args.target
        includes.mkdir(parents=True, exist_ok=True)
        archives.mkdir(parents=True, exist_ok=True)
        shutil.copy(source / "LICENSE", vendor / "LICENSE")

        if name.startswith("zlib"):
            build(source, directory, options + ["-DZLIB_BUILD_SHARED=OFF", "-DZLIB_BUILD_TESTING=OFF"],
                  ["zlibstatic"], args.jobs)
            shutil.copy(next(directory.glob("libz*.a")), archives / "libcp3z.a")
            shutil.copy(source / "zlib.h", includes)
            shutil.copy(directory / "zconf.h", includes)
        else:
            build(source, directory, options + ["-DBUILD_SHARED_LIBS=OFF", "-DBROTLI_BUILD_TOOLS=OFF"],
                  ["brotlienc", "brotlicommon"], args.jobs)
            for library in ("libbrotlienc.a", "libbrotlicommon.a"):
                shutil.copy(directory / library, archives)
            shutil.copytree(source / "c/include/brotli", includes / "brotli", dirs_exist_ok=True)


if __name__ == "__main__":
    main()
