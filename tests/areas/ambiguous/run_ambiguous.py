"""Report the existing spec-question fixtures."""

from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "runner"))
from run_tests import main

if __name__ == "__main__":
    sys.exit(main(area="_ambiguous"))
