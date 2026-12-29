from pathlib import Path
import sys

# Support both the repository launchers and python -m cp3dev.
if not __package__:
    sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from cp3dev.cli import main

if __name__ == "__main__":
    # Result tables use Unicode even when PowerShell redirects the output.
    if sys.platform == "win32":
        sys.stdout.reconfigure(encoding="utf-8")
        sys.stderr.reconfigure(encoding="utf-8")
    raise SystemExit(main())
