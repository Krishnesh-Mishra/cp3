"""Run the execution fixtures with the shared CP3 harness."""

from pathlib import Path
import sys


sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "runner"))

from run_tests import main


if __name__ == "__main__":
    try:
        sys.exit(main(execution_area=True))
    except KeyboardInterrupt:
        sys.exit(130)
