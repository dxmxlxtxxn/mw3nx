"""Makes the setup kit players run on their PC: <out>/mw3nx-setup-<version>.zip. No game data goes in it.

  mw3nx_setup.py, xiso.py, stfs_extract.py   the setup script and what it imports
  bin/linux/, bin/windows/                   static x86-64 tools (tools/mw3/install/build_kit_tools.sh)
  pipelines/                                 per-map pipeline lists (data/pipelines), when present
  gsc/                                       the Bot Warfare build: tools/mw3/gsc's scripts and mw3nx's own .gsc,
                                             gsc-tool's iw5 Xbox 360 name table, IW5 Bot Warfare's sources (pinned)
  README.txt, LICENSE, THIRD_PARTY_NOTICES.md

usage: python3 -I tools/mw3/install/make_setup_zip.py --version 0.1.0 --tools <build_kit_tools.sh output> --out DIR
Env: GSC_TOOL (gsc-tool 1.6.2 checkout), BOT_WARFARE (ineedbots/iw5_bot_warfare checkout at BOT_WARFARE_COMMIT).
"""
import argparse
import os
import pathlib
import shutil
import subprocess

ROOT = pathlib.Path(__file__).resolve().parents[3]
BOT_WARFARE_COMMIT = "1ca1cab3de1278a114b73715490e93873e65647e"
MAPS = ["alpha", "bootleg", "bravo", "carbon", "dome", "exchange", "hardhat", "interchange", "lambeth", "mogadishu",
        "paris", "plaza2", "radar", "seatown", "underground", "village"]

README = """mw3nx {version} - PC installer

1. Put your Modern Warfare 3 disc ISO (Xbox 360, USA) and the file tu00000002_00000000
   (Title Update 24, from your console) in this folder.
2. Run:  python mw3nx_setup.py      (on Windows you can also double-click it)
   You need Python 3.11 or later. It takes 20 to 60 minutes depending on the PC.
3. Copy the sd/atmosphere folder to the root of your SD card (merge it with the existing one).
4. Install the mw3nx NSP and open Call of Duty: Modern Warfare 3 from the HOME menu.

For the development .nro files:  python mw3nx_setup.py --layout nro   (and copy sd/switch to the SD card).

Everything it generates comes from your copy of the game: do not share it.
"""


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--version", required=True)
    ap.add_argument("--tools", required=True, help="the folder tools/mw3/install/build_kit_tools.sh made")
    ap.add_argument("--out", required=True)
    a = ap.parse_args()
    gsc_tool = pathlib.Path(os.environ.get("GSC_TOOL", pathlib.Path.home() / "tools/src/gsc-tool"))
    bw = pathlib.Path(os.environ.get("BOT_WARFARE", pathlib.Path.home() / "tools/src/iw5_bot_warfare"))
    head = subprocess.run(["git", "-C", str(bw), "rev-parse", "HEAD"], capture_output=True, text=True).stdout.strip()
    if head != BOT_WARFARE_COMMIT:
        raise SystemExit(f"{bw} is at {head or '?'}, not {BOT_WARFARE_COMMIT}")
    tools = pathlib.Path(a.tools)
    for sysname, exe in (("linux", ""), ("windows", ".exe")):
        for t in ("ff_unlzx", "zone_containers_mw3", "mw2_hlsl", "mw2_pack", "gsc-tool"):
            if not (tools / sysname / (t + exe)).is_file():
                raise SystemExit(f"missing {tools / sysname / (t + exe)}: run build_kit_tools.sh")

    name = f"mw3nx-setup-{a.version}"
    out = pathlib.Path(a.out).resolve()
    kit = out / name
    shutil.rmtree(kit, ignore_errors=True)
    kit.mkdir(parents=True)
    shutil.copy2(ROOT / "tools/install/mw3nx_setup.py", kit)
    shutil.copy2(ROOT / "tools/install/xiso.py", kit)
    shutil.copy2(ROOT / "tools/inspect/stfs_extract.py", kit)
    shutil.copytree(tools / "linux", kit / "bin/linux")
    shutil.copytree(tools / "windows", kit / "bin/windows")
    gsc = kit / "gsc"
    gsc.mkdir()
    for f in ("build_bot_warfare.py", "extract_scripts.py", "patch_gametype.py"):
        shutil.copy2(ROOT / "tools/mw3/gsc" / f, gsc)
    shutil.copytree(ROOT / "tools/mw3/gsc/bot_warfare", gsc / "bot_warfare")
    shutil.copy2(gsc_tool / "src/gsc/engine/iw5_xb_token.cpp", gsc)
    # Only what build_bot_warfare.py reads from Bot Warfare, with its README (credits and terms).
    dst = gsc / "iw5_bot_warfare"
    shutil.copytree(bw / "maps/mp/bots", dst / "maps/mp/bots")
    for f in ("bots.gsc", "bots_menu.gsc"):
        (dst / "scripts/mp").mkdir(parents=True, exist_ok=True)
        shutil.copy2(bw / "scripts/mp" / f, dst / "scripts/mp")
    for m in MAPS:
        shutil.copytree(bw / "scripts/mp" / f"mp_{m}", dst / "scripts/mp" / f"mp_{m}")
    shutil.copy2(bw / "README.md", dst)
    # The pipeline lists recorded on the console (mw2mp_native_record_map_lists): which pipelines each map draws, so
    # the game compiles them while the map loads instead of in play. Hashes and render states, no game data.
    if (ROOT / "data/pipelines").is_dir():
        shutil.copytree(ROOT / "data/pipelines", kit / "pipelines")
    shutil.copy2(ROOT / "LICENSE", kit)
    shutil.copy2(ROOT / "THIRD_PARTY_NOTICES.md", kit)
    (kit / "README.txt").write_text(README.format(version=a.version), newline="\r\n")
    for p in kit.rglob("__pycache__"):
        shutil.rmtree(p)
    archive = shutil.make_archive(str(out / name), "zip", out, name)
    print(f"{archive} ({os.path.getsize(archive) >> 20} MB)")


if __name__ == "__main__":
    main()
