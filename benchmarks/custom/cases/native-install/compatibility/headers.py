"""C API profiles. Additional SDKs are local benchmark inputs only."""

from dataclasses import dataclass
import json
import os
from pathlib import Path
import re
import subprocess
import sys

import benchlib as bl

sys.path.insert(0, str(bl.ROOT / "tests/areas/native-install"))
from measure_headers import HEADERS, public_functions


@dataclass(frozen=True)
class SDK:
    name: str
    root: Path
    header: str
    prefix: str = ""
    extra: tuple = ()
    defines: tuple = ()

    @property
    def path(self):
        return self.root / self.header

    def selected(self, name):
        return not self.prefix or re.match(self.prefix, name)


def directory(key):
    if value := os.environ.get("CP3_BENCH_" + key):
        path = Path(value)
        if not path.is_absolute():
            path = bl.ROOT / path
        return path.resolve()


def profiles(skipped):
    for name, header in sorted(HEADERS.items()):
        defines = ("PCRE2_CODE_UNIT_WIDTH=8",) if name == "pcre2" else ()
        yield SDK(name, bl.ROOT / "vendor/third_party" / name / "include", header, defines=defines)
    if path := directory("LIBPQ"):
        yield SDK("libpq", path, "libpq-fe.h")
    else:
        skipped.append("LIBPQ")
    if cuda := directory("CUDA"):
        extra = tuple(filter(None, [directory("CUDA_CRT"), directory("CUDA_CCCL")]))
        yield SDK("cuda_driver", cuda, "cuda.h", "cu[A-Z]", extra)
        yield SDK("cuda_runtime", cuda, "cuda_runtime_api.h", "cuda[A-Z]", extra)
    else:
        skipped.append("CUDA")
    if nvidia := directory("NVIDIA"):
        yield SDK("nvrtc", nvidia / "cuda_nvrtc/include", "nvrtc.h", "nvrtc")
        if cuda:
            yield SDK("cublas", nvidia / "cublas/include", "cublas_v2.h", "cublas", (cuda, *extra))
            yield SDK("cudnn", nvidia / "cudnn/include", "cudnn.h", "cudnn", (cuda, *extra))
    else:
        skipped.append("NVIDIA")
    if path := directory("OPENCV"):
        yield SDK("opencv", path, "opencv2/imgproc/imgproc_c.h", "cv[A-Z]")
    else:
        skipped.append("OPENCV")
    if path := directory("TORCH"):
        yield SDK("torch", path, "torch/csrc/inductor/aoti_torch/generated/c_shim_cpu.h", "aoti_torch_")
    else:
        skipped.append("TORCH")
    python = directory("CPYTHON")
    if python:
        yield SDK("cpython", python, "Python.h", "Py[A-Z_]")
    else:
        skipped.append("CPYTHON")
    if numpy := directory("NUMPY"):
        if not python:
            raise ValueError("CP3_BENCH_NUMPY requires CP3_BENCH_CPYTHON")
        yield SDK("numpy_random", numpy, "numpy/random/distributions.h", "random_", (python,))
    else:
        skipped.append("NUMPY")


def install(compiler, work, sdk):
    command = [compiler, "native-install", sdk.path.resolve(strict=True), "--name", sdk.name, "--json"]
    for path in (sdk.root, *sdk.extra):
        command.extend(["--include", path])
    for define in sdk.defines:
        command.extend(["--define", define])
    proc = subprocess.run(command, cwd=work, capture_output=True, timeout=300)
    if proc.returncode:
        raise RuntimeError((proc.stderr + proc.stdout).decode(errors="replace")[:1200])
    metadata = json.loads(Path(json.loads(proc.stdout)["metadata"]).read_bytes())
    # Re-open the installed binding through the compiler. A readable JSON
    # file alone does not show that the metadata can be consumed by CP3.
    consumer = work / "main.cp3"
    consumer.write_text(f'import native "{sdk.name}" as sdk;\n', encoding="utf-8")
    check = subprocess.run([compiler, "check", consumer.name], cwd=work, capture_output=True, timeout=300)
    if check.returncode:
        raise RuntimeError("CP3 could not load the installed binding. " +
                           (check.stderr + check.stdout).decode(errors="replace")[:1200])
    # Keep dependency libraries in their own rows. For example cuDNN
    # includes CUDA runtime declarations, which are already counted.
    metadata["functions"] = [f for f in metadata["functions"] if sdk.selected(f["cppName"])]
    metadata["rejected"] = [r for r in metadata["rejected"]
                            if (match := re.match(r"function '([^']+)'", r)) and sdk.selected(match[1])]
    result = public_functions(metadata)
    hidden = set(metadata.get("headerOnly", []))
    names = sorted({f["cppName"] for f in metadata["functions"]
                    if f["name"] not in hidden and not f.get("macroOperator") and not f.get("functionTemplate")})
    if len(names) != result["accepted"]:
        raise ValueError("inconsistent public function inventory")
    return dict(result, accepted_names=names, header=sdk.header, target=metadata["target"],
                hash=metadata["contentHash"], libclang=metadata["libclangVersion"])
