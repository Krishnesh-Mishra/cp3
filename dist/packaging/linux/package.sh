#!/usr/bin/env bash
# =============================================================================
# dist/packaging/linux/package.sh - stage a relocatable Linux cp3 distribution.
#
# Inputs: a natively built compiler (<build-dir>/bin/cp3c) plus the repository's
# header trees, runtime translation units, vendored libraries, the examples/
# template tree and (optionally) the VS Code extension. Output:
#
#   <out-dir>/cp3/                         relocatable install tree
#   <out-dir>/install.sh                   per-user installer (no root)
#   <out-dir>/cp3-<version>-linux-<arch>.tar.gz
#   <out-dir>/SHA256SUMS.txt
#
# The default out-dir is <repo>/build/out/linux-<arch>. Run vendor/tools/build.sh to build
# and package in one command.
#
# Usage:
#   dist/packaging/linux/package.sh
#   dist/packaging/linux/package.sh --build-dir build --out-dir build/out/linux-x64
#   dist/packaging/linux/package.sh --skip-smoke
#
# Third-party archives: the checked-in vendor/third_party/*/lib/*.a files are the
# Windows (MinGW/COFF) vendor builds. A Linux package needs Linux-built
# archives; pass --third-party-dir <tree> after rebuilding them on Linux. The
# script warns when it detects COFF archives instead of silently producing a
# package whose std/network or std/crypto rows cannot link.
# =============================================================================
set -euo pipefail

ROOT=$(CDPATH= cd -- "$(dirname -- "${BASH_SOURCE[0]}")/../../.." && pwd)
VERSION=""
BUILD_DIR="$ROOT/build"
OUT_DIR=""
THIRD_PARTY="$ROOT/vendor/third_party"
TOOLCHAIN_DIR=""
SYSTEM_TOOLCHAIN=0
NO_VSIX=0
SKIP_SMOKE=0
CLEAN=0
NO_RUN=0
UNTESTED=0
# Command prefix used to run the staged compiler when it is not for this host's
# architecture (e.g. "qemu-aarch64-static -L /usr/aarch64-linux-gnu"). Empty =
# run it directly. Word splitting on purpose: the user passes a prefix.
RUNNER="${CP3_PACKAGE_RUNNER:-}"

# Oldest glibc the public download supports, for every glibc-based distro
# alike (Debian, Ubuntu, Arch, Kali, Fedora, ...; the distro name is
# irrelevant, this version is the contract). 2.38 matches the pinned
# Clang 21 libraries' own floor. v0.4.0 copied Ubuntu 26.04 libedit.so.2 /
# libtinfo.so.6 (GLIBC_2.42) into the bundle, which then failed to load on
# Debian 13 (glibc 2.41); packaging now refuses such a bundle. Raise the
# floor only by consciously dropping older-glibc distros (CP3_MAX_GLIBC).
MAX_GLIBC="${CP3_MAX_GLIBC:-2.38}"

ARCH=$(uname -m)
case "$ARCH" in
    x86_64|amd64) ARCH=x64 ;;
    aarch64|arm64) ARCH=arm64 ;;
    i386|i686) ARCH=x86 ;;
esac

usage() {
    cat <<'EOF'
Usage: dist/packaging/linux/package.sh [options]

  --build-dir <dir>       build tree containing bin/cp3c (default: build)
  --out-dir <dir>         output directory (default: build/out/linux-<arch>)
  --third-party-dir <dir> vendored trees to stage (default: vendor/third_party)
  --toolchain-dir <dir>   private toolchain (default: build/toolchains/linux-<arch>)
  --system-toolchain     stage a development package using system Clang
  --version <version>     product version (default: version.txt)
  --arch <arch>           package architecture label (default: uname -m)
  --no-vsix               do not stage dist/extensions/cp3-vscode/dist/*.vsix
  --skip-smoke            do not compile/run the staged smoke program or the
                          exact-tarball smoke test
  --no-run                do not execute the staged compiler at all (foreign
                          architecture with no emulator): the manifest records
                          compiler_version as unverified and the smoke is skipped
  --untested              mark this package UNTESTED: stage UNTESTED.txt, record
                          compiler_version as unverified, add "untested": true to
                          manifest.json, and rename the archive with a -untested
                          suffix
  --clean                 remove the output directory before staging
  -h, --help              show this help

Environment:
  CP3_PACKAGE_RUNNER      prefix used to run the staged compiler, e.g.
                          "qemu-aarch64-static -L /usr/aarch64-linux-gnu"
EOF
}

while [ "$#" -gt 0 ]; do
    case "$1" in
        --build-dir)       BUILD_DIR=$2; shift 2 ;;
        --out-dir)         OUT_DIR=$2; shift 2 ;;
        --third-party-dir) THIRD_PARTY=$2; shift 2 ;;
        --toolchain-dir)   TOOLCHAIN_DIR=$2; shift 2 ;;
        --system-toolchain) SYSTEM_TOOLCHAIN=1; shift ;;
        --version)         VERSION=$2; shift 2 ;;
        --arch)            ARCH=$2; shift 2 ;;
        --no-vsix)         NO_VSIX=1; shift ;;
        --skip-smoke)      SKIP_SMOKE=1; shift ;;
        --no-run)          NO_RUN=1; SKIP_SMOKE=1; shift ;;
        --untested)        UNTESTED=1; shift ;;
        --clean)           CLEAN=1; shift ;;
        -h|--help)         usage; exit 0 ;;
        *) echo "package.sh: unknown option '$1'" >&2; usage >&2; exit 2 ;;
    esac
done

fail() { echo "package.sh: $*" >&2; exit 1; }
info() { echo "package: $*"; }
warn() { echo "package: warning: $*" >&2; }

absolute_path() {
    case "$1" in
        /*) printf '%s\n' "$1" ;;
        *)  printf '%s\n' "$ROOT/$1" ;;
    esac
}

BUILD_DIR=$(absolute_path "$BUILD_DIR")
THIRD_PARTY=$(absolute_path "$THIRD_PARTY")
if [ -z "$OUT_DIR" ]; then
    OUT_DIR="$ROOT/build/out/linux-$ARCH"
else
    OUT_DIR=$(absolute_path "$OUT_DIR")
fi
TOOLCHAIN_DIR=$(absolute_path "${TOOLCHAIN_DIR:-build/toolchains/linux-$ARCH}")

if [ -z "$VERSION" ]; then
    [ -f "$ROOT/version.txt" ] || fail "version.txt is missing at the repository root"
    VERSION=$(tr -d '[:space:]' < "$ROOT/version.txt")
fi
case "$VERSION" in
    [0-9]*.[0-9]*.[0-9]*) ;;
    *) fail "version '$VERSION' is not <major>.<minor>.<patch>[-pre]" ;;
esac

CP3C="$BUILD_DIR/bin/cp3c"
[ -x "$CP3C" ] || fail "no executable compiler at '$CP3C'; build it first (vendor/tools/build.sh)"
[ -d "$THIRD_PARTY" ] || fail "missing third-party tree '$THIRD_PARTY'"

if [ "$CLEAN" -eq 1 ] && [ -d "$OUT_DIR" ]; then
    info "cleaning $OUT_DIR"
    rm -rf "$OUT_DIR"
fi

STAGE="$OUT_DIR/cp3"
if [ -d "$STAGE" ]; then
    info "removing previous stage $STAGE"
    rm -rf "$STAGE"
fi
mkdir -p "$STAGE"/bin "$STAGE"/include "$STAGE"/src "$STAGE"/vendor/third_party "$STAGE"/share/vscode "$STAGE"/examples

# --- bin ---------------------------------------------------------------------
run_staged() {
    if [ "$NO_RUN" -eq 1 ]; then
        return 0
    fi
    # shellcheck disable=SC2086
    $RUNNER "$@"
}

cp -p "$CP3C" "$STAGE/bin/cp3c"
chmod +x "$STAGE/bin/cp3c"
cp -p "$ROOT/dist/packaging/linux/cp3.sh" "$STAGE/bin/cp3"
chmod +x "$STAGE/bin/cp3"
if [ "$NO_RUN" -eq 1 ]; then
    info "compiler: <not executed - foreign arch> (--no-run)"
else
    info "compiler: $(run_staged "$STAGE/bin/cp3c" --version 2>/dev/null | head -n 1 || echo unknown)"
fi

# --- include: every header tree user programs need ---------------------------
copy_tree() {
    local from=$1
    local to=$2
    local what=$3
    [ -d "$from" ] || fail "$what is missing: '$from'"
    mkdir -p "$to"
    cp -R "$from/." "$to/"
}

toolchain_version=""
if [ "$SYSTEM_TOOLCHAIN" -eq 0 ]; then
    for item in bin/clang++ bin/ld.lld lib/libclang.so sysroot version.txt; do
        [ -e "$TOOLCHAIN_DIR/$item" ] ||
            fail "incomplete toolchain at '$TOOLCHAIN_DIR' (missing $item). Run vendor/tools/bundle-toolchain.py."
    done
    copy_tree "$TOOLCHAIN_DIR" "$STAGE/toolchain" "private Clang toolchain"
    toolchain_version=$(tr -d '[:space:]' < "$STAGE/toolchain/version.txt")
    info "bundled Clang $toolchain_version"
    toolchain_prerequisite="Clang $toolchain_version and its target development files are included."
else
    toolchain_prerequisite="This development package uses system Clang and Linux C++ development files."
fi

# --- glibc floor gate ----------------------------------------------------------
# Refuse to stage a bundle whose binaries/libraries need a newer glibc than
# the oldest supported one (see MAX_GLIBC above). A same-host smoke test
# cannot catch this class of breakage - the build host's glibc satisfies
# its own libraries - so check the ELF version requirements directly.
glibc_mode=system
if [ "$SYSTEM_TOOLCHAIN" -eq 0 ]; then
    glibc_mode=bundled
fi
info "glibc: checking staged binaries against oldest supported glibc $MAX_GLIBC"
glibc_gate_status=0
python3 - "$STAGE" "$MAX_GLIBC" "$glibc_mode" <<'PY' || glibc_gate_status=$?
import re
import shutil
import subprocess
import sys
from pathlib import Path

stage = Path(sys.argv[1])
raw_max = sys.argv[2].strip() or "2.38"
mode = sys.argv[3]
match = re.fullmatch(r"(\d+)\.(\d+)", raw_max)
if not match:
    print(f"package: CP3_MAX_GLIBC must be <major>.<minor>, got {raw_max!r}", file=sys.stderr)
    sys.exit(2)
limit = (int(match.group(1)), int(match.group(2)))


def elf_floor(path):
    if shutil.which("readelf"):
        try:
            text = subprocess.check_output(
                ["readelf", "-V", str(path)], text=True, stderr=subprocess.STDOUT
            )
        except (OSError, subprocess.CalledProcessError):
            text = ""
        versions = [(int(a), int(b)) for a, b in re.findall(r"GLIBC_(\d+)\.(\d+)", text)]
        if versions:
            return max(versions)
    try:
        data = path.read_bytes()
    except OSError:
        return None
    versions = [(int(a), int(b)) for a, b in re.findall(rb"GLIBC_(\d+)\.(\d+)", data)]
    return max(versions) if versions else None


candidates = [
    stage / "bin" / "cp3c",
    stage / "toolchain" / "bin" / "clang++",
    stage / "toolchain" / "bin" / "ld.lld",
]
candidates += sorted((stage / "toolchain" / "lib").glob("*.so*"))
floor = None
offenders = []
for candidate in candidates:
    if not candidate.is_file() or candidate.is_symlink():
        continue
    version = elf_floor(candidate)
    if version is None:
        continue
    floor = version if floor is None or version > floor else floor
    if version > limit:
        offenders.append((candidate.relative_to(stage).as_posix(), version))
if floor is not None:
    print(
        f"package: staged binaries require glibc >= {floor[0]}.{floor[1]} "
        f"(oldest supported {limit[0]}.{limit[1]})"
    )
else:
    print(
        "package: warning: could not determine the glibc floor of the "
        "staged binaries (no readelf, no GLIBC strings found)",
        file=sys.stderr,
    )
for name, version in offenders:
    print(f"package: {name} needs GLIBC_{version[0]}.{version[1]}", file=sys.stderr)
if offenders and mode == "bundled":
    sys.exit(1)
if offenders:
    print(
        "package: warning: system-toolchain development package exceeds "
        "the glibc floor; not failing it (bundled release packages fail)",
        file=sys.stderr,
    )
PY
if [ "$glibc_gate_status" -ne 0 ]; then
    fail "staged binaries exceed the oldest supported glibc $MAX_GLIBC; rebuild or replace the named libraries against glibc $MAX_GLIBC, or set CP3_MAX_GLIBC deliberately to raise the floor"
fi

copy_tree "$ROOT/src/runtime/include" "$STAGE/include/runtime" "runtime header tree"
copy_tree "$ROOT/src/common/include" "$STAGE/include/common" "common header tree"
# The JS-compat typed-array ABI header is emitted by every generated prologue
# (needsTypedArray_), so the installer places it under include/language/typed-arrays,
# matching the `src/language/typed-arrays/include` -> `include/language/typed-arrays`
# mapping resolveIncludeRoot() applies.
copy_tree "$ROOT/src/language/typed-arrays/include" "$STAGE/include/language/typed-arrays" "typed-arrays header tree"

for family in "$ROOT"/src/std/*; do
    [ -d "$family" ] || continue
    if [ -d "$family/include" ]; then
        copy_tree "$family/include" "$STAGE/include/std/$(basename "$family")" \
            "std/$(basename "$family") header tree"
    fi
done
info "headers staged under include/"

# --- src: runtime translation units compiled into every program --------------
copy_tree "$ROOT/src/runtime/src" "$STAGE/src/runtime/src" "runtime sources"

third_party_trees=""
family_source_count=0
for family in "$ROOT"/src/std/*; do
    [ -d "$family" ] || continue
    rows=()
    while IFS= read -r -d '' row; do
        rows+=("$row")
    done < <(find "$family" -type f -name native.hpp -print0 | sort -z)
    [ "${#rows[@]}" -gt 0 ] || continue

    for row in "${rows[@]}"; do
        refs=$(grep -oE '"(src|vendor/third_party)/[^"]+"' "$row" | tr -d '"' | sort -u || true)
        for ref in $refs; do
            case "$ref" in
                vendor/third_party/linux-*)
                    platform=${ref#vendor/third_party/}
                    platform=${platform%%/*}
                    [ "$platform" = "linux-$ARCH" ] || continue
                    ;;
                src/*/include)
                    include_key=${ref#src/}
                    include_key=${include_key%/include}
                    if [ ! -d "$STAGE/include/$include_key" ]; then
                        copy_tree "$ROOT/$ref" "$STAGE/include/$include_key" \
                            "native include tree $ref"
                    fi
                    continue
                    ;;
                vendor/third_party/*)
                    lib=${ref#vendor/third_party/}
                    lib=${lib%%/*}
                    third_party_trees="$third_party_trees $lib"
                    continue
                    ;;
            esac
            source_path="$ROOT/$ref"
            [ -e "$source_path" ] || fail "native row $row references missing '$ref'"
            mkdir -p "$STAGE/$(dirname "$ref")"
            cp -R "$source_path" "$STAGE/$ref"
            family_source_count=$((family_source_count + 1))
        done
    done

    # Support headers next to the copied units (pump.hpp, runtime_loop.hpp,
    # etc.). The public and native-row include trees are already staged under
    # include/; native.hpp is compiler-side and never shipped.
    while IFS= read -r -d '' header; do
        rel=${header#"$ROOT/"}
        case "$rel" in
            src/std/*/include/*) continue ;;
        esac
        [ "$(basename "$header")" = "native.hpp" ] && continue
        mkdir -p "$STAGE/$(dirname "$rel")"
        cp -p "$header" "$STAGE/$rel"
    done < <(find "$family" -type f \( -name '*.hpp' -o -name '*.h' -o -name '*.inc' \) -print0 | sort -z)
done
info "std runtime units: $family_source_count files"

# Core-language backends live in the CLI tree, not src/std: native_regex.hpp
# selects PCRE2, native_parallel.hpp selects oneTBB, and native_allocator.hpp
# selects mimalloc. Runtime units are already staged with src/runtime/src
# above. Collect the vendored trees the backend rows link.
core_rows=(
    "$ROOT/src/cli/src/detail/native/native_regex.hpp"
    "$ROOT/src/cli/src/detail/native/native_parallel.hpp"
    "$ROOT/src/cli/src/detail/native/native_allocator.hpp"
)
for core_row in "${core_rows[@]}"; do
    [ -f "$core_row" ] || fail "missing core native row '$core_row'"
    while IFS= read -r ref; do
        case "$ref" in
            vendor/third_party/*)
                lib=${ref#vendor/third_party/}
                lib=${lib%%/*}
                third_party_trees="$third_party_trees $lib"
                ;;
        esac
    done < <(grep -oE '"vendor/third_party/[^"]+"' "$core_row" | tr -d '"' | sort -u)
done

# --- third_party -------------------------------------------------------------
if [ -z "$third_party_trees" ]; then
    fail "no third_party tree referenced by any native row; the rows were probably not read"
fi
third_party_trees="$third_party_trees function2"
for lib in $(printf '%s\n' $third_party_trees | sort -u); do
    copy_tree "$THIRD_PARTY/$lib" "$STAGE/vendor/third_party/$lib" "vendored tree vendor/third_party/$lib"
    info "vendored: vendor/third_party/$lib"
done

# A Linux release must carry native archives for this exact architecture.
# The root vendor/third_party/*.a files are Windows COFF artifacts and are retained
# for Windows builds; Linux variants live in linux-<arch>/.
if [ "$ARCH" = x64 ] || [ "$ARCH" = arm64 ]; then
    allocator_archive="$THIRD_PARTY/mimalloc/lib/linux-$ARCH/libmimalloc.a"
    [ -f "$allocator_archive" ] || fail "missing Linux $ARCH allocator archive: $allocator_archive"
fi
missing_vendor=0
for archive in \
    "$THIRD_PARTY/libsodium/lib/linux-$ARCH/libsodium.a" \
    "$THIRD_PARTY/libuv/lib/linux-$ARCH/libuv.a" \
    "$THIRD_PARTY/uWebSockets/lib/linux-$ARCH/libuSockets.a" \
    "$THIRD_PARTY/xxhash/lib/linux-$ARCH/libxxhash.a" \
    "$THIRD_PARTY/simdutf/lib/linux-$ARCH/libsimdutf.a" \
    "$THIRD_PARTY/pcre2/lib/linux-$ARCH/libpcre2-8.a" \
    "$THIRD_PARTY/oneTBB/lib/linux-$ARCH/libtbb.a" \
    "$THIRD_PARTY/openssl/lib/linux-$ARCH/libssl.a" \
    "$THIRD_PARTY/openssl/lib/linux-$ARCH/libcrypto.a"; do
    if [ ! -f "$archive" ]; then
        warn "missing Linux $ARCH native archive: $archive"
        missing_vendor=1
    fi
done
# Drop every other platform's archives (and the Windows COFF archives kept at
# the vendor lib root for Windows builds): the package is for linux-$ARCH only.
for vendor in libsodium libuv uWebSockets xxhash simdutf pcre2 oneTBB openssl mimalloc zlib brotli; do
    libdir="$STAGE/vendor/third_party/$vendor/lib"
    [ -d "$libdir" ] || continue
    find "$libdir" -mindepth 1 -maxdepth 1 -type d \
        ! -name "linux-$ARCH" -exec rm -rf {} +
    find "$libdir" -mindepth 1 -maxdepth 1 -type f -name '*.a' -delete
done
if [ "$missing_vendor" -ne 0 ]; then
    warn "programs using the affected std modules will not link in this package."
    warn "Build the archives with: bash vendor/third_party/build-linux.sh --arch $ARCH"
    warn "(PCRE2: see vendor/third_party/pcre2/build-linux.sh once added)"
fi

# --- examples: the `cp3 create` template source ------------------------------
# Staged verbatim at the install root (sibling of bin/, include/, src/) so an
# installed `cp3 create <example> <name>` resolves
# <install-root>/examples/<example>: create anchors its lookup to the
# repository/install root (cmdCreate in src/cli/src/commands/build/create.cpp).
# The exclusions MUST stay in sync with create's copy exclusions
# (isSkippedEntryName in create.cpp): .cp3, node_modules, build, dist, out,
# target, bin, obj, __pycache__, .git - skipped at every depth, for files and
# directories alike, so build artifacts already present in a checkout's
# examples/ tree are never shipped.
examples_src="$ROOT/examples"
[ -d "$examples_src" ] || fail "examples tree is missing: '$examples_src'"
examples_stage="$STAGE/examples"
mkdir -p "$examples_stage"
examples_count=0
while IFS= read -r -d '' entry; do
    rel=${entry#"$examples_src"/}
    if [ -d "$entry" ]; then
        mkdir -p "$examples_stage/$rel"
    else
        mkdir -p "$examples_stage/$(dirname "$rel")"
        cp -p "$entry" "$examples_stage/$rel"
        examples_count=$((examples_count + 1))
    fi
done < <(find "$examples_src" -mindepth 1 \
    \( -name .cp3 -o -name node_modules -o -name build -o -name dist \
       -o -name out -o -name target -o -name bin -o -name obj \
       -o -name __pycache__ -o -name .git \) -prune -o -print0 | sort -z)
info "examples: $examples_count files -> examples/"

# --- optional VS Code extension ----------------------------------------------
if [ "$NO_VSIX" -eq 1 ]; then
    info "vsix: skipped (--no-vsix)"
else
    vsix=""
    if [ -d "$ROOT/dist/extensions/cp3-vscode/dist" ]; then
        # Prefer the extension build of the product being packaged; a stale
        # older .vsix sits beside it in a long-lived checkout.
        preferred="$ROOT/dist/extensions/cp3-vscode/dist/cp3-vscode-$VERSION.vsix"
        if [ -f "$preferred" ]; then
            vsix="$preferred"
        else
            vsix=$(find "$ROOT/dist/extensions/cp3-vscode/dist" -maxdepth 1 -type f -name '*.vsix' | sort | head -n 1 || true)
        fi
    fi
    if [ -n "$vsix" ]; then
        cp -p "$vsix" "$STAGE/share/vscode/$(basename "$vsix")"
        info "vsix: $(basename "$vsix")"
    else
        info "vsix: none found (continuing without it)"
    fi
fi

mkdir -p "$STAGE/share/openssl"
if [ -f "$THIRD_PARTY/openssl/cacert.pem" ]; then
    cp -p "$THIRD_PARTY/openssl/cacert.pem" "$STAGE/share/openssl/cacert.pem"
    info "CA bundle -> share/openssl/cacert.pem"
fi

# --- README ------------------------------------------------------------------
cat > "$STAGE/README.txt" <<EOF
cp3 $VERSION - C+++ compiler, runtime and tooling
=================================================

Layout
  bin/cp3c        the compiler (also serves the editor LSP via "cp3c lsp")
  bin/cp3         the cp3 command: run, build, check, init, doctor, ...
  include/        header trees the compiler passes to Clang
  src/            runtime units compiled into every cp3 program
  toolchain/      private Clang, LLD, libclang and target development files (full package)
  vendor/third_party/    vendored static libraries (std/network, std/crypto, std/hash, std/text, regex)
  examples/       example projects for "cp3 create <example> <name>"
  share/openssl/  Mozilla CA bundle (curl) used for TLS verification on Windows
  share/vscode/   bundled VS Code extension, when present
  manifest.json   every component with its SHA-256

Prerequisites
  $toolchain_prerequisite
  Run "cp3 doctor" to see what the compiler will use. VS Code is optional.

Getting started
  cp3 doctor                  check the installation
  cp3 init my-app             scaffold a project
  cd my-app
  cp3 run                     build and run it

Install (no root)
  ./install.sh                copies to \$HOME/.local/lib/cp3 and links
                              \$HOME/.local/bin/cp3
  ./install.sh --prefix /opt/cp3 --force
EOF

# --- manifest.json -----------------------------------------------------------
compiler_version=""
expected_compiler_version="cp3c $VERSION"
if [ "$NO_RUN" -eq 1 ]; then
    compiler_version="$expected_compiler_version (unverified - foreign arch)"
    info "compiler version: unverified on this host (--no-run); recording as such"
else
    compiler_version=$(run_staged "$STAGE/bin/cp3c" --version 2>/dev/null | head -n 1 || true)
    [ -n "$compiler_version" ] || fail "the staged bin/cp3c does not run (set CP3_PACKAGE_RUNNER to an emulator prefix, or pass --no-run)"
    [ "$compiler_version" = "$expected_compiler_version" ] || \
        fail "the staged compiler reports '$compiler_version' but version.txt is '$VERSION'; run vendor/tools/update-version.sh and rebuild cp3c"
fi
if [ "$UNTESTED" -eq 1 ]; then
    cat > "$STAGE/UNTESTED.txt" <<'EOF'
cp3 for this target was NOT verified on this build host.

The artifacts in this archive are built for the target architecture, but the
build host cannot execute them (no emulator/device/native runtime for the
arch). Expect compile issues and reduced functionality until someone runs the
test corpus on the target hardware.
EOF
    info "untested: UNTESTED.txt staged"
fi

built_at=$(date -u +%Y-%m-%dT%H:%M:%SZ)

# Hash in one process. A bundled SDK adds thousands of small header files.
python3 - "$STAGE" "$VERSION" "$compiler_version" "$toolchain_version" "$built_at" "$UNTESTED" <<'PY'
import hashlib
import json
from pathlib import Path
import sys

stage = Path(sys.argv[1])
version, compiler, toolchain, built_at, untested = sys.argv[2:]
manifest = {"name": "cp3", "version": version, "compiler_version": compiler,
            "built_at": built_at, "components": []}
if toolchain:
    manifest["toolchain_version"] = toolchain
if untested == "1":
    manifest["untested"] = True
for path in sorted(stage.rglob("*")):
    if not path.is_file() or path.is_symlink():
        continue
    digest = hashlib.sha256()
    with path.open("rb") as file:
        for chunk in iter(lambda: file.read(1024 * 1024), b""):
            digest.update(chunk)
    manifest["components"].append({"path": path.relative_to(stage).as_posix(),
                                   "bytes": path.stat().st_size, "sha256": digest.hexdigest()})
(stage / "manifest.json").write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8")
PY

# --- smoke -------------------------------------------------------------------
if [ "$SKIP_SMOKE" -eq 1 ]; then
    if [ "$NO_RUN" -eq 1 ]; then
        info "smoke: skipped (--no-run; staged compiler not executed)"
    else
        info "smoke: skipped (--skip-smoke)"
    fi
else
    smoke=$(mktemp -d "${TMPDIR:-/tmp}/cp3-package-smoke-XXXXXX")
    trap 'rm -rf "$smoke"' EXIT
    cat > "$smoke/main.cp3" <<'EOF'
import console from "std/console";
import { createServer } from "std/network";

const a = [1, 2, 3];
const server = createServer();
server.close();
console.log(`package smoke ${a.length}`);
EOF
    output=""
    status=0
    if [ -n "$RUNNER" ]; then
        # shellcheck disable=SC2086
        output=$(CP3_ROOT="$STAGE" $RUNNER "$STAGE/bin/cp3c" run "$smoke/main.cp3" 2>&1) || status=$?
    elif [ -n "$toolchain_version" ]; then
        selection=$(
            cd "$smoke"
            unset CP3_TOOLCHAIN CP3_LIBCLANG
            PATH="$STAGE/bin" CP3_CONFIG_DIR="$smoke/config" CP3_ROOT="$STAGE" "$STAGE/bin/cp3c" toolchain current
        )
        printf '%s\n' "$selection" | grep -q "from bundled toolchain" ||
            fail "staged compiler did not select its bundled toolchain: $selection"
        output=$(
            cd "$smoke"
            unset CP3_TOOLCHAIN CP3_LIBCLANG
            PATH="$STAGE/bin" CP3_CONFIG_DIR="$smoke/config" CP3_ROOT="$STAGE" "$STAGE/bin/cp3c" run main.cp3 2>&1
        ) || status=$?
    else
        output=$(CP3_ROOT="$STAGE" "$STAGE/bin/cp3c" run "$smoke/main.cp3" 2>&1) || status=$?
    fi
    if [ "$status" -ne 0 ] || ! printf '%s' "$output" | grep -q "package smoke 3"; then
        printf '%s\n' "$output" >&2
        fail "staged smoke build failed (exit $status)"
    fi
    info "smoke: staged compiler built and ran a networking program"
    rm -rf "$smoke"
    trap - EXIT
fi

# --- installer + archive -----------------------------------------------------
cp -p "$ROOT/dist/packaging/linux/install.sh" "$OUT_DIR/install.sh"
chmod +x "$OUT_DIR/install.sh"

suffix=""
if [ "$UNTESTED" -eq 1 ]; then
    suffix="-untested"
fi

archive="$OUT_DIR/cp3-$VERSION-linux-$ARCH$suffix.tar.gz"
rm -f "$archive"
tar -C "$OUT_DIR" -czf "$archive" cp3 install.sh

# --- exact-tarball smoke -------------------------------------------------------
# Exercise the archive that is about to be published, not just the staged
# tree: extract it fresh and run Hello World from the extracted install
# (`cp3 run`, `build --release`, then execute the built program with no
# CP3 on PATH, via tests/areas/cli/cases/distribution/verify_bundled_toolchain.py for
# bundled packages). On failure the archive and any checksums are removed,
# so nothing publishable is left behind. The glibc gate above catches the
# version mismatch a same-host run cannot see; this catches tarball,
# layout and install breakage in the exact bytes being shipped.
if [ "$SKIP_SMOKE" -eq 1 ] || [ "$NO_RUN" -eq 1 ]; then
    if [ "$NO_RUN" -eq 1 ]; then
        info "tarball-smoke: skipped (--no-run; staged compiler not executed)"
    else
        info "tarball-smoke: skipped (--skip-smoke)"
    fi
else
    tarball_tmp=$(mktemp -d "${TMPDIR:-/tmp}/cp3-tarball-smoke-XXXXXX")
    tar -xzf "$archive" -C "$tarball_tmp"
    extracted="$tarball_tmp/cp3"
    tarball_ok=1
    if [ ! -x "$extracted/bin/cp3c" ]; then
        printf '%s\n' "package: extracted tarball has no executable bin/cp3c" >&2
        tarball_ok=0
    elif [ -n "$RUNNER" ]; then
        mkdir -p "$tarball_tmp/hello"
        printf '%s\n' 'import console from "std/console";' \
            'console.log("hello from tarball");' > "$tarball_tmp/hello/main.cp3"
        hello_status=0
        # shellcheck disable=SC2086
        hello_output=$(CP3_ROOT="$extracted" $RUNNER "$extracted/bin/cp3c" run "$tarball_tmp/hello/main.cp3" 2>&1) || hello_status=$?
        if [ "$hello_status" -ne 0 ] || ! printf '%s' "$hello_output" | grep -q "hello from tarball"; then
            printf '%s\n' "$hello_output" >&2
            tarball_ok=0
        fi
    elif [ -n "$toolchain_version" ]; then
        doctor_output=""
        doctor_status=0
        doctor_output=$("$extracted/bin/cp3" doctor 2>&1) || doctor_status=$?
        if [ "$doctor_status" -ne 0 ]; then
            printf '%s\n' "$doctor_output" >&2
            tarball_ok=0
        else
            printf '%s\n' "$doctor_output"
            verify_output=""
            if ! verify_output=$(python3 "$ROOT/tests/areas/cli/cases/distribution/verify_bundled_toolchain.py" "$extracted" 2>&1); then
                printf '%s\n' "$verify_output" >&2
                tarball_ok=0
            else
                info "tarball-smoke: $verify_output"
            fi
        fi
    else
        mkdir -p "$tarball_tmp/hello"
        printf '%s\n' 'import console from "std/console";' \
            'console.log("hello from tarball");' > "$tarball_tmp/hello/main.cp3"
        hello_status=0
        hello_output=$(
            cd "$tarball_tmp/hello"
            CP3_ROOT="$extracted" "$extracted/bin/cp3c" run main.cp3 2>&1
        ) || hello_status=$?
        if [ "$hello_status" -ne 0 ] || ! printf '%s' "$hello_output" | grep -q "hello from tarball"; then
            printf '%s\n' "$hello_output" >&2
            tarball_ok=0
        fi
        if [ "$tarball_ok" -eq 1 ]; then
            build_status=0
            build_output=$(
                cd "$tarball_tmp/hello"
                CP3_ROOT="$extracted" "$extracted/bin/cp3c" build main.cp3 --release 2>&1
            ) || build_status=$?
            exe_output=""
            exe_status=0
            if [ "$build_status" -eq 0 ]; then
                exe_output=$("$tarball_tmp/hello/.cp3/out/main" 2>&1) || exe_status=$?
            fi
            if [ "$build_status" -ne 0 ] || [ "$exe_status" -ne 0 ] || ! printf '%s' "$exe_output" | grep -q "hello from tarball"; then
                printf '%s\n' "$build_output" "$exe_output" >&2
                tarball_ok=0
            fi
        fi
    fi
    rm -rf "$tarball_tmp"
    if [ "$tarball_ok" -ne 1 ]; then
        rm -f "$archive" "$OUT_DIR/SHA256SUMS.txt"
        fail "exact-tarball smoke failed; archive and checksums removed (nothing publishable was produced)"
    fi
    info "tarball-smoke: extracted archive built and ran Hello World"
fi

archive_hash=$(sha256sum "$archive" | cut -d' ' -f1)
printf '%s  %s\n' "$archive_hash" "$(basename "$archive")" > "$OUT_DIR/SHA256SUMS.txt"

total_bytes=$(du -sk "$STAGE" | awk '{print $1}')
info "staged $(find "$STAGE" -type f | wc -l | tr -d '[:space:]') components, ${total_bytes} KB -> $STAGE"
info "archive: $archive"
info "checksums: $OUT_DIR/SHA256SUMS.txt"
info "install: ./install.sh (or unpack cp3/ and add cp3/bin to PATH)"
