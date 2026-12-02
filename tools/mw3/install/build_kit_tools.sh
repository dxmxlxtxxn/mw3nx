#!/usr/bin/env bash
# The setup kit's tools, static x86-64 builds for Linux and Windows: <out>/linux/ and <out>/windows/ with
#   ff_unlzx              fastfile -> zone (LZX, tools/mw3/ff)
#   zone_containers_mw3   zone -> shader containers (tools/mw3/ff)
#   mw2_hlsl, mw2_pack    XenosRecomp's translator and the shader library packer (tools/xenosrecomp)
#   gsc-tool              xensik's GSC compiler (GPL-3.0), for the Bot Warfare mod
# and shader_common.h beside them. No game data.
#
# usage: tools/mw3/install/build_kit_tools.sh <out>
# Env: MINGW (llvm-mingw folder, default ~/tools/llvm-mingw-20251216-ucrt-ubuntu-22.04-x86_64),
#      GSC_TOOL (gsc-tool checkout, 1.6.2, default ~/tools/src/gsc-tool), JOBS.
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
ROOT="$(cd "$HERE/../../.." && pwd)"
OUT="$(mkdir -p "${1:?usage: build_kit_tools.sh <out>}" && cd "$1" && pwd)"
MINGW="${MINGW:-$HOME/tools/llvm-mingw-20251216-ucrt-ubuntu-22.04-x86_64}"
GSC="${GSC_TOOL:-$HOME/tools/src/gsc-tool}"
JOBS="${JOBS:-$(nproc)}"
XR="$ROOT/tools/xenosrecomp"
TR="$XR/translator"
TP="$ROOT/sdk/thirdparty"
RENDER="$ROOT/mw2mp/src/native/render"
M="$TP/libmspack/libmspack/mspack"
FF="$ROOT/tools/mw3/ff"

build() {  # <system> <cc> <cxx> <exe suffix>
  local sys=$1 cc=$2 cxx=$3 exe=$4 d="$OUT/$1" obj="$OUT/obj-$1"
  mkdir -p "$d" "$obj"
  local pids=()
  "$cc" -O2 -static -I "$M" -o "$d/ff_unlzx$exe" "$FF/ff_unlzx.c" "$FF/lzxd_xbox.c" "$M/system.c" & pids+=($!)
  "$cc" -O2 -static -I "$TP/xxHash" -o "$d/zone_containers_mw3$exe" "$FF/zone_containers_mw3.c" & pids+=($!)
  "$cxx" -std=c++23 -O1 -w -static "-I$TR" "-I$TP/fmt/include" "-I$TP/xxHash" \
    -include "$TR/pch_min.h" -include "$XR/assert_throw.h" \
    -DFMT_HEADER_ONLY -DXXH_INLINE_ALL -DMW2_RECOMP -D_CRT_SECURE_NO_WARNINGS \
    "$XR/mw2_hlsl.cpp" "$TR/shader_recompiler.cpp" -o "$d/mw2_hlsl$exe" & pids+=($!)
  "$cxx" -std=c++23 -O2 -w -static "-I$RENDER" "-I$TP/xxHash" "$XR/mw2_pack.cpp" \
    "$RENDER/mw2mp_shader_library.cpp" "$RENDER/mw2mp_shader_index.cpp" -o "$d/mw2_pack$exe" & pids+=($!)
  for p in "${pids[@]}"; do wait "$p"; done

  # gsc-tool: its premake project's sources and flags (C++20, zlib from deps/).
  local srcs=() objs=()
  while IFS= read -r f; do srcs+=("$f"); done < <(cd "$GSC" && find src -name '*.cpp' | sort; ls deps/zlib/*.c)
  printf '%s\n' "${srcs[@]}" | xargs -P "$JOBS" -I{} bash -c '
    f={}; o="'"$obj"'/$(echo "$f" | tr / _).o"
    [ "$o" -nt "'"$GSC"'/$f" ] && exit 0
    case $f in
      *.c) exec "'"$cc"'" -O2 -w -c "'"$GSC"'/$f" -o "$o" ;;
      *)   exec "'"$cxx"'" -std=c++20 -O2 -w -DNDEBUG -I"'"$GSC"'/include" -I"'"$GSC"'/deps/cxxopts/include" \
             -I"'"$GSC"'/deps/zlib" -c "'"$GSC"'/$f" -o "$o" ;;
    esac'
  for f in "${srcs[@]}"; do objs+=("$obj/$(echo "$f" | tr / _).o"); done
  "$cxx" -static -o "$d/gsc-tool$exe" "${objs[@]}"
  cp "$TR/shader_common.h" "$d/"
  echo "$sys: $(ls "$d" | tr '\n' ' ')"
}

build linux gcc g++ ""
PATH="$MINGW/bin:$PATH" build windows x86_64-w64-mingw32-clang x86_64-w64-mingw32-clang++ .exe
rm -rf "$OUT/obj-linux" "$OUT/obj-windows"
