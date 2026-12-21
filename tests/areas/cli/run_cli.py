"""Run CLI, package resolution, and native-project checks."""

from pathlib import Path
import sys

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parents[1] / "runner"))
from area_checks import run_checks

if __name__ == "__main__":
    sys.exit(run_checks({
        "declarative-cli": HERE / "cli_tests.py",
        "native-projects": HERE / "native_projects_check.py",
        "native-only": HERE / "native_only_check.py",
        "scoped-github": HERE / "scoped_github_check.py",
        "scoped-packages": HERE / "scoped_packages_check.py",
    }))
