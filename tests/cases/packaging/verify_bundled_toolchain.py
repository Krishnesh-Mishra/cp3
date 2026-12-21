"""Compatibility entry point used by the Linux packaging script."""

from pathlib import Path
import runpy

if __name__ == "__main__":
    runpy.run_path(
        str(Path(__file__).resolve().parents[2] / "areas/packaging/cases/verify_bundled_toolchain.py"),
        run_name="__main__",
    )
