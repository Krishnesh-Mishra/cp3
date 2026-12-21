"""Run debugger integration checks."""

from pathlib import Path
import sys

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parents[1] / "runner"))
from area_checks import run_checks

if __name__ == "__main__":
    sys.exit(run_checks({"debugger": HERE / "cases/dap_check.py"}))
