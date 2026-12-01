#!/usr/bin/env bash
# Builds mw3mp_shaders.spvpack (+ .spvidx), the native renderer's shader library for MW3 multiplayer, from your own
# disc's fastfiles (as tools/mw2shaders/build_mw2mp_shaders.sh for MW2):
#   1. ff_unlzx: each fastfile to its zone (MW3 compresses with LZX, not zlib);
#   2. zone_containers_mw3.py: every shader as container + physical part;
#   3. mw2_hlsl (XenosRecomp) to HLSL; 4. dxc to SPIR-V, spirv-val; 5. mw2_pack.
# Game-derived output: never commit or share it. Copy both files next to mw3mp.nro.
#
# usage: tools/mw3/build_mw3mp_shaders.sh <work folder> <fastfile>...
# Env: DXC (default ~/tools/dxc/bin/dxc), SPIRV_VAL, CLANG_DIR (for the shader tools), JOBS.
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
ROOT="$(cd "$HERE/../.." && pwd)"
WORK="$(mkdir -p "${1:?usage: build_mw3mp_shaders.sh <work folder> <fastfile>...}" && cd "$1" && pwd)"; shift
DXC="${DXC:-$HOME/tools/dxc/bin/dxc}"
SPIRV_VAL="${SPIRV_VAL:-$(command -v spirv-val || echo "$HOME/tools/hostroot/bin/spirv-val")}"
JOBS="${JOBS:-$(nproc)}"
PACK=mw3mp_shaders
export LD_LIBRARY_PATH="$(dirname "$DXC")/../lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
for t in "$DXC" "$SPIRV_VAL"; do [ -x "$t" ] || { echo "missing $t" >&2; exit 1; }; done
bash "$ROOT/tools/xenosrecomp/build_tools.sh" "$WORK/tools" > /dev/null
bash "$HERE/ff/build.sh" "$WORK/tools"
rm -rf "$WORK/zones" "$WORK/containers" "$WORK/hlsl" "$WORK/spirv"
mkdir -p "$WORK/zones" "$WORK/spirv"
for ff in "$@"; do
  "$WORK/tools/ff_unlzx" "$ff" "$WORK/zones/$(basename "$ff" .ff).zone" || echo "skipped $(basename "$ff")"
done
python3 -I "$HERE/ff/zone_containers_mw3.py" "$WORK/containers" "$WORK"/zones/*.zone | tail -1
"$WORK/tools/mw2_hlsl.exe" "$WORK/containers" "$WORK/hlsl" "$ROOT/tools/xenosrecomp/translator/shader_common.h" | tail -1
export DXC SPIRV_VAL WORK
find "$WORK/hlsl" -name '*.hlsl' -printf '%f\n' | xargs -P "$JOBS" -I{} bash -c '
  f={}; b=${f%.hlsl}
  case $b in v_*) set -- -T vs_6_6 -fvk-invert-y ;; *) set -- -T ps_6_6 ;; esac
  if "$DXC" -spirv "$@" -E main -HV 2021 -fspv-target-env=vulkan1.2 -fvk-use-dx-layout \
       -Fo "$WORK/spirv/$b.spv" "$WORK/hlsl/$f" > "$WORK/spirv/$b.log" 2>&1 &&
     "$SPIRV_VAL" --target-env vulkan1.2 --scalar-block-layout "$WORK/spirv/$b.spv" >> "$WORK/spirv/$b.log" 2>&1; then
    rm -f "$WORK/spirv/$b.log"
  else
    rm -f "$WORK/spirv/$b.spv"; echo "$b"
  fi' > "$WORK/compile_failed.txt" || true
echo "dxc: $(find "$WORK/spirv" -name '*.spv' | wc -l) compiled, $(wc -l < "$WORK/compile_failed.txt") failed (compile_failed.txt)"
rm -f "$WORK/$PACK.spvpack" "$WORK/$PACK.spvidx"
"$WORK/tools/mw2_pack.exe" "$WORK/containers" "$WORK/spirv" "$WORK/$PACK.spvpack" > "$WORK/pack.log"
"$WORK/tools/mw2_pack.exe" --index "$WORK/$PACK.spvpack" "$WORK/$PACK.spvidx" >> "$WORK/pack.log"
tail -2 "$WORK/pack.log"
ls -la "$WORK/$PACK.spvpack" "$WORK/$PACK.spvidx"
