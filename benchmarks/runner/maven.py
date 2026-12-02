"""Find Maven or install the pinned distribution in the benchmark cache."""
from __future__ import annotations

import hashlib
import os
from pathlib import Path
import shutil
import tempfile
import urllib.request
import zipfile


_VERSION = "3.9.11"
_ARCHIVE = f"apache-maven-{_VERSION}-bin.zip"
_URL = f"https://repo.maven.apache.org/maven2/org/apache/maven/apache-maven/{_VERSION}/{_ARCHIVE}"
_SHA512 = (
    "03e2d65d4483a3396980629f260e25cac0d8b6f7f2791e4dc20bc83f9514db8d0f"
    "05b0479e699a5f34679250c49c8e52e961262ded468a20de0be254d8207076"
)


def is_spring_boot_jar(path: Path) -> bool:
    try:
        with zipfile.ZipFile(path) as jar:
            manifest = jar.read("META-INF/MANIFEST.MF").splitlines()
            return (b"Main-Class: org.springframework.boot.loader.launch.JarLauncher" in manifest
                    and any(line.startswith(b"Start-Class: ") for line in manifest))
    except (OSError, zipfile.BadZipFile, KeyError):
        return False


def maven_command(deps: Path) -> str:
    installed = shutil.which("mvn.cmd" if os.name == "nt" else "mvn")
    if installed:
        return installed
    cache = deps / "maven"
    name = f"apache-maven-{_VERSION}"
    launcher = Path("bin") / ("mvn.cmd" if os.name == "nt" else "mvn")
    target = cache / name / launcher
    if target.is_file():
        return str(target)

    cache.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=cache) as temporary:
        work = Path(temporary)
        archive = work / _ARCHIVE
        with urllib.request.urlopen(_URL, timeout=30) as source, archive.open("wb") as out:
            shutil.copyfileobj(source, out)
        with archive.open("rb") as payload:
            if hashlib.file_digest(payload, "sha512").hexdigest() != _SHA512:
                raise ValueError("Maven distribution checksum did not match")
        with zipfile.ZipFile(archive) as package:
            package.extractall(work)
        if os.name != "nt":
            (work / name / launcher).chmod(0o755)
        try:
            (work / name).rename(cache / name)
        except OSError:
            if not target.is_file():
                raise
    return str(target)
