"""Run historical development and package scenarios."""

from pathlib import Path
import sys

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parents[1] / "runner"))
from area_checks import run_checks

if __name__ == "__main__":
    package_runner = HERE / "cases/v0.2.5/package-test/runner.py"
    sys.exit(run_checks({
        "development-scenarios": HERE / "cases/v0.2.5/runner.py",
        "package-scenarios": package_runner,
        "v0.2.6-package-scenarios": (
            package_runner, "--cases", HERE / "cases/v0-2-6/package-e2e",
        ),
        "v0.3.0-package-scenarios": (
            package_runner, "--cases", HERE / "cases/v0-3-0/package-e2e",
        ),
    }))
