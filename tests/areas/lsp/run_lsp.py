"""Run the language-server integration checks."""

from pathlib import Path
import sys

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parents[1] / "runner"))
from area_checks import run_checks

if __name__ == "__main__":
    sys.exit(run_checks({
        "intelligence": HERE / "cases/intelligence.py",
        "defect-regressions": HERE / "cases/language/regressions.py",
        "completion-visibility": HERE / "cases/completion/visibility.py",
        "cross-module": HERE / "cases/navigation/cross_module.py",
        "generic-intelligence": HERE / "cases/language/generics.py",
        "same-file-definition": HERE / "cases/navigation/same_file.py",
        "hierarchy-parser": HERE / "cases/language/hierarchy.py",
        "native-hover": HERE / "cases/language/native_hover.py",
        "type-position-references": HERE / "cases/navigation/type_references.py",
        "rename": HERE / "cases/navigation/rename.py",
    }))
