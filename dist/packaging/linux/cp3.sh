#!/usr/bin/env sh
# =============================================================================
# cp3.sh - the user-facing `cp3` command shipped as <install>/bin/cp3.
#
# A thin shim around bin/cp3c. It exports CP3_ROOT so the compiler finds the
# shipped include/, src/ and vendor/third_party/ trees even when this file is reached
# through PATH. Only `cp3 doctor` is owned here; every other command -
# including `cp3 init` - is forwarded verbatim to bin/cp3c with the exit code
# preserved.
# =============================================================================
set -eu

CP3_BIN=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
CP3_ROOT=$(CDPATH= cd -- "$CP3_BIN/.." && pwd)
CP3C="$CP3_BIN/cp3c"
export CP3_ROOT

if [ "$#" -eq 0 ]; then
    exec "$CP3C"
fi

case "$1" in
    doctor)
        shift
        doctor_status=0
        echo "cp3 doctor"
        echo "  install root : $CP3_ROOT"
        echo "  shim         : $CP3_BIN/cp3"
        if [ -x "$CP3C" ]; then
            version=$("$CP3C" --version 2>/dev/null | head -n 1 || true)
            echo "  cp3c         : $CP3C"
            echo "  cp3c version : ${version:-unknown}"
        else
            echo "  cp3c         : MISSING ($CP3C)"
        fi
        # Ask cp3c itself: it owns the resolution order (--toolchain >
        # CP3_TOOLCHAIN > project package.json > global toolchain.conf >
        # auto-detect). Fall back to PATH discovery only when cp3c is
        # missing or cannot answer (older cp3c without `toolchain current`).
        tc=""
        if [ -x "$CP3C" ]; then
            tc=$("$CP3C" toolchain current 2>/dev/null || true)
        fi
        if [ -z "$tc" ]; then
            if command -v clang++ >/dev/null 2>&1; then
                tc="Clang ($(command -v clang++))"
            else
                tc="(none found - run 'cp3 toolchain' to select one, or put clang++ on PATH)"
            fi
        fi
        echo "  toolchain    : $tc"
        # The bundled shared libraries (toolchain/lib, bin/cp3c) are
        # copied from the packaging host, whose glibc may be newer than
        # this host's: a bundled libedit.so.2 built against GLIBC_2.42
        # fails to load on a glibc 2.41 host (Debian 13) with
        # "version GLIBC_2.42 not found" at first use. Flag that here
        # instead of mid-build. The floor is recorded in
        # toolchain/glibc-min.txt by bundle-toolchain.py; older bundles
        # are scanned via readelf/objdump when available.
        host_glibc=$(getconf GNU_LIBC_VERSION 2>/dev/null | awk '{print $2}' || true)
        if [ -z "$host_glibc" ]; then
            host_glibc=$(ldd --version 2>/dev/null | head -n 1 | awk '{for (i = 1; i <= NF; i++) if ($i ~ /^[0-9]+\.[0-9]+$/) v = $i} END {print v}' || true)
        fi
        case $host_glibc in
            ''|*[!0-9.]*) host_glibc="" ;;
        esac
        required_glibc=""
        required_by=""
        if [ -f "$CP3_ROOT/toolchain/glibc-min.txt" ]; then
            required_glibc=$(tr -d ' \t\r\n' < "$CP3_ROOT/toolchain/glibc-min.txt" || true)
        fi
        if [ -z "$required_glibc" ]; then
            for candidate in "$CP3_BIN/cp3c" "$CP3_ROOT"/toolchain/lib/*.so*; do
                [ -f "$candidate" ] || continue
                tokens=""
                if command -v readelf >/dev/null 2>&1; then
                    tokens=$(readelf -V "$candidate" 2>/dev/null | grep -o 'GLIBC_[0-9][0-9.]*' | sed 's/^GLIBC_//' || true)
                elif command -v objdump >/dev/null 2>&1; then
                    tokens=$(objdump -T "$candidate" 2>/dev/null | grep -o 'GLIBC_[0-9][0-9.]*' | sed 's/^GLIBC_//' || true)
                fi
                for v in $tokens; do
                    v_maj=${v%%.*}
                    v_min=${v##*.}
                    case $v_maj in ''|*[!0-9]*) continue ;; esac
                    case $v_min in ''|*[!0-9]*) continue ;; esac
                    if [ -z "$required_glibc" ]; then
                        required_glibc=$v
                        required_by=$candidate
                    else
                        r_maj=${required_glibc%%.*}
                        r_min=${required_glibc##*.}
                        if [ "$v_maj" -gt "$r_maj" ] || { [ "$v_maj" -eq "$r_maj" ] && [ "$v_min" -gt "$r_min" ]; }; then
                            required_glibc=$v
                            required_by=$candidate
                        fi
                    fi
                done
            done
        fi
        if [ -z "$host_glibc" ]; then
            echo "  glibc        : unknown (could not detect this host's glibc version)"
        elif [ -z "$required_glibc" ]; then
            echo "  glibc        : host $host_glibc (bundled requirement unknown; install binutils to check)"
        else
            h_maj=${host_glibc%%.*}
            h_min=${host_glibc##*.}
            r_maj=${required_glibc%%.*}
            r_min=${required_glibc##*.}
            glibc_ok=1
            if [ "$h_maj" -lt "$r_maj" ] || { [ "$h_maj" -eq "$r_maj" ] && [ "$h_min" -lt "$r_min" ]; }; then
                glibc_ok=0
            fi
            if [ "$glibc_ok" -eq 0 ]; then
                echo "  glibc        : INCOMPATIBLE - host $host_glibc < bundled floor $required_glibc"
                case $required_by in
                    */toolchain/lib/*)
                        echo "  glibc fix    : upgrade glibc to >= $required_glibc, or replace the bundled ${required_by##*/} (and peers) in toolchain/lib with this system's copies"
                        ;;
                    */cp3c)
                        echo "  glibc fix    : upgrade glibc to >= $required_glibc (bin/cp3c itself needs it)"
                        ;;
                    *)
                        echo "  glibc fix    : upgrade glibc to >= $required_glibc, or replace the bundled libraries in toolchain/lib with this system's copies"
                        ;;
                esac
                doctor_status=1
            else
                echo "  glibc        : host $host_glibc >= bundled floor $required_glibc"
            fi
        fi
        if command -v ccache >/dev/null 2>&1; then
            echo "  ccache       : $(command -v ccache)"
        else
            echo "  ccache       : not found (optional)"
        fi
        if command -v code >/dev/null 2>&1; then
            echo "  VS Code CLI  : $(command -v code)"
        else
            echo "  VS Code CLI  : not found (optional)"
        fi
        if [ -d "$CP3_ROOT/include" ]; then inc=yes; else inc=no; fi
        if [ -d "$CP3_ROOT/src" ]; then src=yes; else src=no; fi
        if [ -d "$CP3_ROOT/vendor/third_party" ]; then tp=yes; else tp=no; fi
        echo "  shipped trees: include=$inc src=$src vendor_third_party=$tp"
        echo "  note         : Full packages include a private Clang toolchain."
        echo "                  VS Code is optional."
        if [ -x "$CP3C" ] && [ "$doctor_status" -eq 0 ]; then exit 0; fi
        exit 1
        ;;
    *)
        exec "$CP3C" "$@"
        ;;
esac
