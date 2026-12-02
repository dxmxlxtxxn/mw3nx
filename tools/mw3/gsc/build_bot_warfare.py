"""Builds the Bot Warfare mod for mw3nx (MW3 Xbox 360 TU24) as compiled scripts, on the user's machine, from:
  - the user's own zones (common_mp, patch_mp): the stock scripts, whose names the compiler resolves includes against,
    and the gametype scripts, decompiled and given Bot Warfare's start (patch_gametype.py);
  - IW5 Bot Warfare's sources (github.com/ineedbots/iw5_bot_warfare, free to use with credit);
  - mw3nx's adapter and start (tools/mw3/gsc/bot_warfare/scripts/mp/).
Output: <out>/<path>.gscbin, the folder mods/bot_warfare/ beside mw3mp.nro. Everything in it that came from the
game (the patched gametype scripts) is the user's own and must not be shared.

usage: python -I build_bot_warfare.py <gsc-tool> <iw5_xb_token.cpp> <bot warfare checkout> <work dir> <out dir> <zone>...
"""
import os
import shutil
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
MAPS = ["alpha", "bootleg", "bravo", "carbon", "dome", "exchange", "hardhat", "interchange", "lambeth", "mogadishu",
        "paris", "plaza2", "radar", "seatown", "underground", "village"]


def run(args, cwd=None):
    return subprocess.run(args, cwd=cwd, capture_output=True, text=True)


def main():
    tool, table, bw, work, out = (os.path.abspath(p) for p in sys.argv[1:6])
    zones = [os.path.abspath(p) for p in sys.argv[6:]]
    tree = os.path.join(work, "tree")
    shutil.rmtree(work, ignore_errors=True)
    os.makedirs(tree)
    # 1. The stock scripts, named.
    r = run([sys.executable, "-I", os.path.join(HERE, "extract_scripts.py"), table, tree] + zones)
    print(r.stdout.strip() or r.stderr.strip())
    # 2. The gametype scripts: decompiled, then given the start.
    sources = []
    gametypes = os.path.join(tree, "maps", "mp", "gametypes")
    for f in sorted(os.listdir(gametypes)):
        if not f.endswith(".gscbin") or f.startswith("_"):
            continue
        dec = os.path.join(work, "decomp")
        os.makedirs(dec, exist_ok=True)
        shutil.copy(os.path.join(gametypes, f), os.path.join(dec, f))
        r = run([tool, "-m", "decomp", "-g", "iw5", "-s", "xb2", f], cwd=dec)
        produced = os.path.join(dec, "decompiled", "iw5", f[:-7] + ".gsc")
        if not os.path.exists(produced):
            print(f"{f}: decompile failed: {r.stdout.strip()[-200:]}")
            continue
        dst = os.path.join(gametypes, f[:-7] + ".gsc")
        shutil.copy(produced, dst)
        subprocess.run([sys.executable, "-I", os.path.join(HERE, "patch_gametype.py"), dst], check=True)
        sources.append(os.path.relpath(dst, tree).replace(os.sep, "/"))  # "/" on Windows too
    # 3. Bot Warfare and mw3nx's own scripts.
    # Not the bot chat (left out to save script memory) nor the waypoint editor (PC only).
    shutil.copytree(os.path.join(bw, "maps", "mp", "bots"), os.path.join(tree, "maps", "mp", "bots"),
                    ignore=shutil.ignore_patterns("_bot_chat.gsc", "_wp_editor.gsc"))
    # The menu on a controller: Bot Warfare moves its cursor with the movement keys (+moveleft/+moveright in the
    # horizontal main menu, +forward/+back in the vertical submenus), which a stick never sends. The D-pad instead:
    # left = previous and right = next in either (each handler only acts in its own kind of menu), up still opens,
    # goes back and closes (+actionslot 1), A selects (+gostand).
    menu = os.path.join(tree, "maps", "mp", "bots", "_menu.gsc")
    text = open(menu, encoding="utf-8").read()
    for old, new in (('"bots_left", "+moveleft"', '"bots_left", "+actionslot 3"'),
                     ('"bots_right", "+moveright"', '"bots_right", "+actionslot 4"'),
                     ('"bots_up", "+forward"', '"bots_up", "+actionslot 3"'),
                     ('"bots_down", "+back"', '"bots_down", "+actionslot 4"')):
        if old not in text:
            raise SystemExit(f"_menu.gsc: {old} not found")
        text = text.replace(old, new)
    open(menu, "w", encoding="utf-8").write(text)
    for f in ("bots.gsc", "bots_menu.gsc"):
        shutil.copy(os.path.join(bw, "scripts", "mp", f), os.path.join(tree, "scripts", "mp", f)
                    if os.path.isdir(os.path.join(tree, "scripts", "mp")) else _mk(tree, "scripts/mp", f))
    for m in MAPS:
        shutil.copytree(os.path.join(bw, "scripts", "mp", "mp_" + m), os.path.join(tree, "scripts", "mp", "mp_" + m))
    for f in os.listdir(os.path.join(HERE, "bot_warfare", "scripts", "mp")):
        shutil.copy(os.path.join(HERE, "bot_warfare", "scripts", "mp", f), os.path.join(tree, "scripts", "mp", f))
    for root, _, files in os.walk(tree):
        for f in files:
            p = os.path.relpath(os.path.join(root, f), tree).replace(os.sep, "/")
            if f.endswith(".gsc") and p not in sources and (p.startswith("maps/mp/bots") or p.startswith("scripts")):
                sources.append(p)
    # 4. Compile until nothing more compiles: a script's includes must be compiled first.
    pending, errors = sorted(sources), {}
    while pending:
        progress = []
        for src in pending:
            comp = os.path.join(tree, "compiled")
            shutil.rmtree(comp, ignore_errors=True)
            r = run([tool, "-m", "comp", "-g", "iw5", "-s", "xb2", "-w", ".", src], cwd=tree)
            found = [os.path.join(dp, f) for dp, _, fs in os.walk(comp) for f in fs if f.endswith(".gscbin")]
            if len(found) == 1:
                rel = src[:-4] + ".gscbin"
                for dst in (os.path.join(tree, rel), os.path.join(out, rel)):
                    os.makedirs(os.path.dirname(dst), exist_ok=True)
                    shutil.copy(found[0], dst)
                progress.append(src)
            else:
                errors[src] = (r.stdout + r.stderr).strip().splitlines()[-1:]
        pending = [s for s in pending if s not in progress]
        if not progress:
            break
    # 5. Each map's waypoints as waypoints/<map>.gscbin: the runtime loads only the current map's, under the name
    #    scripts/mp/bots_waypoints (mw3mp/src/mw3mp_gsc.cpp).
    for m in MAPS:
        folder = os.path.join(out, "scripts", "mp", "mp_" + m)
        bins = [f for f in os.listdir(folder)] if os.path.isdir(folder) else []
        if len(bins) == 1:
            os.makedirs(os.path.join(out, "waypoints"), exist_ok=True)
            shutil.move(os.path.join(folder, bins[0]), os.path.join(out, "waypoints", "mp_" + m + ".gscbin"))
        shutil.rmtree(folder, ignore_errors=True)
    for src in pending:
        print(f"not compiled: {src}: {errors.get(src)}")
    print(f"{len(sources) - len(pending)} of {len(sources)} scripts compiled into {out}")
    return 1 if pending else 0


def _mk(tree, sub, f):
    os.makedirs(os.path.join(tree, sub), exist_ok=True)
    return os.path.join(tree, sub, f)


if __name__ == "__main__":
    sys.exit(main())
