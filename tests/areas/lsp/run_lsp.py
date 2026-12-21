"""Run the language-server integration checks."""

from pathlib import Path
import sys

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parents[1] / "runner"))
from area_checks import run_checks

if __name__ == "__main__":
    sys.exit(run_checks({
        "intelligence": HERE / "cases/intel_check.py",
        "defect-regressions": HERE / "cases/defects_check.py",
        "completion-visibility": HERE / "cases/completion_visibility_check.py",
        "cross-module": HERE / "cases/cross_module_check.py",
        "generic-intelligence": HERE / "cases/generic_intel_check.py",
        "same-file-definition": HERE / "cases/goto_same_file_check.py",
        "hierarchy-parser": HERE / "cases/hierarchy_parser_check.py",
        "native-hover": HERE / "cases/native_hover_check.py",
        "type-position-references": HERE / "cases/refs_type_positions_check.py",
        "rename": HERE / "cases/rename_check.py",
    }))
