"""Child processes and environment settings shared by commands."""

import os
from pathlib import Path
import sys

from cp3dev import workspace as w


def run_python(relative, *args, **kwargs):
    return w.execute([sys.executable, w.ROOT / relative, *args], **kwargs)


def environment(compiler: Path | None = None) -> dict[str, str]:
    env = {
        **os.environ, "CP3_ROOT": str(w.ROOT), "CP3_NO_UPDATE_CHECK": "1",
        "PYTHONPYCACHEPREFIX": str(w.managed("cache", "python")), "PYTHONIOENCODING": "utf-8",
    }
    if compiler:
        binary = Path(compiler).resolve()
        env["CP3C"] = str(binary)
        env["PATH"] = os.pathsep.join((str(binary.parent), env.get("PATH", "")))
    return env
