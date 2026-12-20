# Native Install / Compatibility

```sh
python benchmarks/custom/runner/run_benchmark.py --only native-install/compatibility --results build/native-report
```

The benchmark reads local SDK headers once per run. It creates temporary
projects and writes the detailed report to `build/native-report/compatibility.json`.
The benchmark never installs vendor libraries in the compiler. You can run
it without a GPU or an active database.

## Reading the tables

**Direct imports.** For each entry header the runner calls
`cp3c native-install --json`, then checks a CP3 file that imports the
resulting binding. This verifies that the compiler can load the generated
metadata. Individual calls still require type, link and runtime checks. The survey uses
the same counting rule as the [native fixture survey](../../../../../tests/native-install-cases/measure_headers.py).
A C name is counted once per SDK, even if several aliases refer to it. An
accepted overload counts as an accepted name. The denominator includes
accepted names and explicit function rejections. Header-only dependencies,
templates, macro operators and silently omitted declarations are outside
this count. Static helpers in public headers can contribute. This answers
how much of the surface reported by this importer it could represent.

**C++ names.** When the OpenCV SDK is supplied, a separate row measures
the free function names under `cv::cuda::` in `opencv2/core/cuda.hpp`.
The C totals exclude this row. It does not exercise class methods,
device memory or a CUDA-enabled OpenCV build.

**External C names.** The optional independent inventory asks Clang to
enumerate external C functions in the SDK include tree. The denominator
includes external functions that CP3 omitted, plus those it rejected.
This inventory uses C++20, the importer's target triple and the selected
headers and definitions. It considers file-scope declarations and
linkage blocks with C symbol names. Consequently, static inline functions,
C++ overloads and declarations hidden under different preprocessor
conditions may differ from the direct-import table.

**Matched signatures.** The optional cross-language comparison uses that
independent inventory to group equal, fixed-arity signatures. Each distinct
signature gets a C stand-in symbol. The CP3 probe imports the generated
declarations, Go compiles a cgo package containing a call site for every
shape, Bun constructs typed `dlopen` bindings, and Python constructs
`ctypes.CFUNCTYPE` bindings. A successful signature contributes once for
each matching SDK function. A failed cgo compilation fails the probe as
a whole. Unsupported or unavailable probes never contribute a zero score.

For example, `int read_frame(Camera *c, unsigned char *data);` becomes
`int32_t probe(void *, void *);` on a target with 32-bit `int`. Pointer
arguments, including callbacks and output slots, are opaque addresses.
Enums use their underlying integer representation. Variadic calls,
records passed by value and other types outside this common scalar and
pointer subset are listed as excluded. This comparison measures the
ability to construct those bindings. It cannot establish how each
language handles pointer lifetimes, callback scheduling, overloads,
struct layout or individual SDK APIs.

The report preserves accepted names, rejection reasons, target, header
hash, matching declarations, excluded types and per-shape failures.
A missing explicitly selected header, failed import or unsuccessful
probe build fails the run. Unconfigured SDKs and missing optional tools
are reported separately. None of these percentages measures real GPU
execution or overall library compatibility. Use the [speed case](../speed/README.md)
for calls into a real shared fixture and the
[native integration suite](../../../../../tests/native-install-cases/README.md)
for behavior.

## Selecting headers

The default set uses the repository's Brotli, libsodium, libuv, mimalloc,
OpenSSL, PCRE2 (8-bit configuration), xxHash and zlib headers. It requires
a CP3 compiler with libclang. Set any of the following environment variables
to add SDKs. Paths may be absolute or relative to the repository root.

| Variable | Path and selected surface |
| --- | --- |
| `CP3_BENCH_LIBPQ` | PostgreSQL include directory with `libpq-fe.h` and its dependencies. |
| `CP3_BENCH_CUDA` | CUDA include directory with `cuda.h` (`cu[A-Z]`) and `cuda_runtime_api.h` (`cuda[A-Z]`). |
| `CP3_BENCH_CUDA_CRT` | Separate include directory with `crt/host_defines.h` if the runtime package omits it. |
| `CP3_BENCH_CUDA_CCCL` | Separate CCCL include directory with `nv/target` if required. |
| `CP3_BENCH_NVIDIA` | Directory containing `cuda_nvrtc/include/nvrtc.h`. With CUDA also reads `cublas/include/cublas_v2.h` and `cudnn/include/cudnn.h`. Each uses its library's name prefix. |
| `CP3_BENCH_OPENCV` | OpenCV 4 include directory containing `opencv2/imgproc/imgproc_c.h`, core headers and generated configuration. The C profile counts `cv[A-Z]` names. |
| `CP3_BENCH_TORCH` | LibTorch include directory containing `torch/csrc/inductor/aoti_torch/generated/c_shim_cpu.h`. Counts `aoti_torch_` functions in this CPU shim and its includes. |
| `CP3_BENCH_CPYTHON` | Python include directory containing `Python.h`. Counts `Py[A-Z_]` names. |
| `CP3_BENCH_NUMPY` | NumPy include root containing `numpy/random/distributions.h` (`random_`). Also set `CP3_BENCH_CPYTHON`. |

The profile prefixes keep transitive APIs out of unrelated rows. The
Torch and NumPy rows describe specific C interfaces. The wider Python
package surfaces, including pandas and NumPy's function-table macros,
are outside this survey.

## Reproducing an expanded run

For the independent tables, use a native 64-bit host with a C compiler,
`clang++`, a matching libclang installation and its Python bindings.
Specify the library with `CP3_LIBCLANG` and the driver with
`CP3_BENCH_CLANGXX` if needed. Go and Bun are optional. The benchmark
uses no network access. To prepare test inputs separately on Windows,
a PowerShell session can use an ignored directory for local packages.

```powershell
python -m pip install --no-deps --target build/native-inputs clang==21.1.7
$env:PYTHONPATH = (Resolve-Path build/native-inputs).Path
$env:CP3_LIBCLANG = 'C:\Program Files\LLVM\bin\libclang.dll'
$env:CP3_BENCH_CLANGXX = 'C:\Program Files\LLVM\bin\clang++.exe'
$env:CP3_BENCH_CPYTHON = python -c "import sysconfig; print(sysconfig.get_paths()['include'])"
$env:CP3_BENCH_NUMPY = python -c "import numpy; print(numpy.get_include())"
$env:CP3_BENCH_TORCH = python -c "from importlib.util import find_spec; from pathlib import Path; print(Path(find_spec('torch').origin).parent / 'include')"
```

Use an environment with NumPy and Torch installed for their two commands.
The Windows setup used NumPy 2.5.2 and Torch 2.12.1 CPU. For CUDA, use an
existing toolkit, or extract only the include trees from NVIDIA wheels
into a temporary directory. The runtime, NVCC and CCCL wheels provide
separate header roots. Their Python packages are unnecessary at runtime.

```powershell
python -m pip download --only-binary=:all: --no-deps -d build/native-wheels nvidia-cuda-runtime-cu12==12.9.79 nvidia-cuda-nvcc-cu12==12.9.86 nvidia-cuda-cccl-cu12==12.9.27
@'
from pathlib import Path
from zipfile import ZipFile
for wheel in Path('build/native-wheels').glob('nvidia_*.whl'):
    with ZipFile(wheel) as archive:
        headers = [s for s in archive.namelist() if s.startswith('nvidia/') and '/include/' in s]
        archive.extractall('build/native-inputs', members=headers)
'@ | python -
$env:CP3_BENCH_CUDA = 'build/native-inputs/nvidia/cuda_runtime/include'
$env:CP3_BENCH_CUDA_CRT = 'build/native-inputs/nvidia/cuda_nvcc/include'
$env:CP3_BENCH_CUDA_CCCL = 'build/native-inputs/nvidia/cuda_cccl/include'
```

For NVRTC, cuBLAS and cuDNN, set `CP3_BENCH_NVIDIA` to the installed
`nvidia` directory or add their wheels to the same extraction step.
The Windows setup used `nvidia-cuda-nvrtc-cu12==12.9.86`,
`nvidia-cublas-cu12==12.9.2.10` and `nvidia-cudnn-cu12==9.24.0.43`.
The latter two wheels can be large.

For OpenCV, an installed OpenCV 4 SDK works. To use OpenCV 4.11.0
sources for a header-only probe, merge the contents of
`modules/core/include` and `modules/imgproc/include` into
`build/native-inputs/opencv/include`. In this temporary tree, write
`opencv2/opencv_modules.hpp` as follows.

```cpp
#pragma once
#define HAVE_OPENCV_CORE
#define HAVE_OPENCV_IMGPROC
```

Set `CP3_BENCH_OPENCV` to that include root. The probes consume only the
header configuration. The compiler distribution remains unchanged.
