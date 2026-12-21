"""Compatibility entry point for the native header benchmark."""

from pathlib import Path
import runpy

_module = runpy.run_path(
    str(Path(__file__).resolve().parents[1] / "areas/native-install/measure_headers.py"),
    run_name="__main__" if __name__ == "__main__" else "_native_header_measurement",
)
HEADERS = _module["HEADERS"]
public_functions = _module["public_functions"]
