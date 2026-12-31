#!/usr/bin/env bash
# Linux LP64. Select exactly one language; outer watchdog may bound multiple cases.
set -euo pipefail
here=$(cd -- "$(dirname -- "$0")/../../../../benchmarks/standalone/pcm-gain" && pwd)
[[ $# == 2 && "$(getconf LONG_BIT)" == 64 ]] || { echo "usage: bash run.sh {cp3|cpp|python|go|rust|java} NEW_ABSOLUTE_WORKDIR" >&2; exit 2; }
[[ $2 = /* ]] || exit 2
if [[ ${PCM_WATCHED:-} != yes ]]; then
  exec env PCM_WATCHED=yes timeout --kill-after=5s 595s bash "$0" "$@"
fi
mkdir -- "$2"
cd -- "$2"
cc -std=c11 -O3 -fPIC -shared -Wl,-soname,libpcm.so "$here/pcm.c" -o "$2/libpcm.so"
export LD_LIBRARY_PATH="$2${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
case "$1" in
  cp3)
    cp "$here/main.cp3" .
    mkdir -p config
    printf '%s\n' '{"name":"pcm-gain","version":"1.0.0","main":"main.cp3"}' > config/package.json
    export CP3_NO_UPDATE_CHECK=1
    "${CP3C:-cp3c}" native-install "$here/pcm.h" --name pcm --lib-dir "$2" --link pcm
    "${CP3C:-cp3c}" build main.cp3 --release
    apps=(./.cp3/out/main);;
  cpp)
    c++ -std=c++20 -O3 "$here/cpp.cpp" -L"$2" -lpcm -o app
    apps=(./app);;
  python) apps=(python3 "$here/python.py" "$2/libpcm.so");;
  go)
    cp "$here/go.go" "$here/pcm.h" .
    env CGO_ENABLED=1 CGO_LDFLAGS="-L$2" go build -o app go.go
    apps=(./app);;
  rust)
    rustc -C opt-level=3 -L "native=$2" "$here/rust.rs" -o app
    apps=(./app);;
  java)
    javac --enable-preview --source 21 -d . "$here/Pcm.java"
    apps=(java --enable-preview --enable-native-access=ALL-UNNAMED -cp . Pcm "$2/libpcm.so");;
  *) echo "unknown language: $1" >&2; exit 2;;
esac
python3 "$here/oracle.py" > expected
"${apps[@]}" > actual 2> stderr
test ! -s stderr
cmp expected actual
cat actual
