#!/usr/bin/env bash
# Builds ff_unlzx (tools/mw3/ff/ff_unlzx.c) with the SDK's libmspack. usage: build.sh <output folder>
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
M="$HERE/../../../sdk/thirdparty/libmspack/libmspack/mspack"
OUT="${1:?usage: build.sh <output folder>}"; mkdir -p "$OUT"
cc -O2 -I "$M" -o "$OUT/ff_unlzx" "$HERE/ff_unlzx.c" "$HERE/lzxd_xbox.c" "$M/system.c"
