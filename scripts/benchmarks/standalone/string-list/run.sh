#!/usr/bin/env bash
set -euo pipefail
here=$(cd -- "$(dirname -- "$0")/../../../../benchmarks/standalone/string-list" && pwd)
[[ $# == 2 && "$2" = /* && "$(getconf LONG_BIT)" == 64 ]] || { echo "usage: bash run.sh {fresh|named|cpp|go|rust|python|java} NEW_ABSOLUTE_WORKDIR" >&2; exit 2; }
if [[ ${WORDS_WATCHED:-} != yes ]]; then
  exec env WORDS_WATCHED=yes timeout --kill-after=5s 595s bash "$0" "$@"
fi
mkdir -- "$2"
cd -- "$2"
cc -std=c11 -O3 -fPIC -shared -Wl,-soname,libwords.so "$here/words.c" -o "$2/libwords.so"
export LD_LIBRARY_PATH="$2${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
case "$1" in
  fresh|named)
    cp "$here/$1.cp3" main.cp3
    mkdir -p config
    printf '%s\n' '{"name":"string-list","version":"1.0.0","main":"main.cp3"}' > config/package.json
    export CP3_NO_UPDATE_CHECK=1
    "${CP3C:-cp3c}" native-install "$here/words.h" --name words --lib-dir "$2" --link words
    "${CP3C:-cp3c}" build main.cp3 --release
    apps=(./.cp3/out/main);;
  cpp)
    c++ -std=c++20 -O3 "$here/cpp.cpp" -L"$2" -lwords -o app
    apps=(./app);;
  python) apps=(python3 "$here/python.py" "$2/libwords.so");;
  go)
    cp "$here/go.go" "$here/words.h" .
    env CGO_ENABLED=1 CGO_LDFLAGS="-L$2" go build -o app go.go
    apps=(./app);;
  rust)
    rustc -C opt-level=3 -L "native=$2" "$here/rust.rs" -o app
    apps=(./app);;
  java)
    javac --enable-preview --source 21 -d . "$here/Words.java"
    apps=(java --enable-preview --enable-native-access=ALL-UNNAMED -cp . Words "$2/libwords.so");;
  *) exit 2;;
esac
python3 "$here/oracle.py" > expected
"${apps[@]}" > actual 2> stderr
test ! -s stderr
cmp expected actual
cat actual
