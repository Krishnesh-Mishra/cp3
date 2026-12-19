#!/usr/bin/env bash
# Download and build the exact wrk2 source in a new caller-chosen local directory.
set -euo pipefail

if [[ $# != 1 ]]; then
    printf 'usage: bash build-wrk2.sh NEW_EXTERNAL_BUILD_DIRECTORY\n' >&2
    exit 2
fi

rev=44a94c17d8e6a0bac8559b53da76848e430cb7a7
archive_sha=40fb577303ae83bfc211855880696b6e14daf1eaea2a684fe8cf2252c735b47e
license_sha=0d542e0c8804e39aa7f37eb00da5a762149dc682d7829451287e11b938e94594
notice_sha=1568cef2c413d71a4d16c3de4ceaf6f2ae53d1df1119c3f8cb926bdfb9ce9dd2
mkdir -- "$1"
cd -- "$1"
curl --fail --silent --show-error --location --max-time 60 \
    "https://codeload.github.com/giltene/wrk2/tar.gz/$rev" --output source.tar.gz
printf '%s  %s\n' "$archive_sha" source.tar.gz | sha256sum -c -
python3 - <<'PY'
import tarfile
with tarfile.open('source.tar.gz') as f:
    f.extractall(filter='data')
PY
source_dir="wrk2-$rev"
printf '%s  %s\n' "$license_sha" "$source_dir/LICENSE" "$notice_sha" "$source_dir/NOTICE" | sha256sum -c -
timeout --kill-after=5s 180s make -C "$source_dir" -j2 > build.log 2>&1 || { tail -45 build.log >&2; exit 1; }
# The bundled LuaJIT's legacy ELF writer can truncate the dynamic bytecode
# symbol on modern binutils. Regenerate the same bytecode as C and let cc
# package the object without modifying any upstream code or benchmarking logic.
nm -D "$source_dir/wrk" > client-symbols.txt
if ! grep -q ' luaJIT_BC_wrk$' client-symbols.txt; then
    absolute="$PWD/$source_dir"
    (cd "$absolute/deps/luajit/src"; ./luajit -b "$absolute/src/wrk.lua" "$absolute/obj/bytecode.compat.c")
    cc -std=c99 -O2 -c "$absolute/obj/bytecode.compat.c" -o "$absolute/obj/bytecode.o"
    timeout --kill-after=5s 30s make -C "$source_dir" >> build.log 2>&1
    nm -D "$source_dir/wrk" > client-symbols.txt
fi
grep -q ' luaJIT_BC_wrk$' client-symbols.txt
{ "$source_dir/wrk" --help 2>&1 || true; } > client-help.txt
grep -q -- '--rate' client-help.txt
printf 'Client: %s/%s/wrk\n' "$PWD" "$source_dir"
sha256sum "$source_dir/wrk"
