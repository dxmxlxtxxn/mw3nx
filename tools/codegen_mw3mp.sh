#!/usr/bin/env bash
# Codegen of mw3mp/ (MW3 multiplayer, TU24, Linux host) and the fix-up steps, in order (as codegen_mw2mp.sh).
# Needs work/load_tu24 (default_mp.xex from the disc + default_mp.xexp from TU24) and sdk/out/linux-amd64/rexglue.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
GEN="$ROOT/mw3mp/generated/default_mp"
PY="${PYTHON:-python3}"

echo "== codegen"
(cd "$ROOT/mw3mp" && "$ROOT/sdk/out/linux-amd64/rexglue" codegen --ignore-stamp mw3mp_manifest.toml > codegen.log 2>&1) || {
  tail -n 8 "$ROOT/mw3mp/codegen.log" >&2
  echo "codegen failed, see mw3mp/codegen.log (unresolved branches go in mw3mp/overrides.toml)" >&2
  exit 1
}
tail -n 2 "$ROOT/mw3mp/codegen.log"
echo "== registers read before written"
"$PY" -I "$ROOT/tools/read_before_write.py" --gen "$GEN" --strict > "$ROOT/mw3mp/codegen_read_before_write.log"
head -n 1 "$ROOT/mw3mp/codegen_read_before_write.log"
echo "== setjmp sites"
"$PY" -I "$ROOT/tools/setjmp_locals.py" --gen "$GEN" --fix
echo "== guest memory barriers"
"$PY" -I "$ROOT/tools/guest_barriers.py" --gen "$GEN"
echo "== direct calls (unhooked functions inlinable)"
"$PY" -I "$ROOT/tools/direct_calls.py" --gen "$GEN"
echo "== stats"
"$PY" -I "$ROOT/tools/codegen_stats.py" "$GEN"
