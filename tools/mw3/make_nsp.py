"""Packs the installable mw3nx NSP: one application, title ID 01F2D6C0A9E50000, with no game data.

The same layout as tools/make_nsp.py (mw2nx), whose helpers it uses:
  Program NCA, index 0   the Campaign and Special Ops (mw3sp) + RomFS pipelines/sp_*.bin   01F2D6C0A9E50000
  Program NCA, index 1   Multiplayer (mw3mp)                 + RomFS pipelines/mp_*.bin   01F2D6C0A9E50001
  Control NCAs, a Meta NCA naming both. The menus switch programs with appletExecuteProgram (mw2mp_launch.cpp).

Players' files go in sdmc:/atmosphere/contents/01F2D6C0A9E50000/ (tools/install/mw3nx_setup.py, --layout nsp).

usage: python3 -I tools/mw3/make_nsp.py --keys K --icon I [--version 0.1.0] [--dev] [--hacbrewpack H] [--out DIR]
"""
import argparse
import os
import shutil
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, os.path.join(ROOT, "tools"))
import make_nsp as base  # noqa: E402

base.TITLE_ID = 0x01F2D6C0A9E50000  # patch_nacp and make_exefs read it
NAME = "Call of Duty: Modern Warfare 3"
AUTHOR = "mw3nx"


def romfs(stage, name, prefix):
    """A RomFS with the pipeline lists of one program's maps (data/pipelines/<prefix>*.bin)."""
    folder = os.path.join(stage, name)
    os.makedirs(os.path.join(folder, "pipelines"))
    src = os.path.join(ROOT, "data", "pipelines")
    n = 0
    for f in sorted(os.listdir(src)) if os.path.isdir(src) else ():
        if f.startswith(prefix) and f.endswith(".bin"):
            shutil.copy2(os.path.join(src, f), os.path.join(folder, "pipelines", f))
            n += 1
    print(f"{name}: {n} pipeline lists")
    return folder


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--keys", required=True)
    ap.add_argument("--icon", required=True, help="baseline 256x256 JPEG")
    ap.add_argument("--version", default="0.1.0")
    ap.add_argument("--sp-elf", default=os.path.join(ROOT, "mw3sp", "out", "switch", "mw3sp.stripped.elf"))
    ap.add_argument("--mp-elf", default=os.path.join(ROOT, "mw3mp", "out", "switch", "mw3mp.stripped.elf"))
    ap.add_argument("--hacbrewpack", default=os.path.expanduser("~/tools/src/hbp-rlaphoenix/hacbrewpack"))
    ap.add_argument("--out", default=os.path.join(ROOT, "data", "nsp"))
    ap.add_argument("--dev", action="store_true", help="test pack of an untagged build")
    args = ap.parse_args()
    args.out = os.path.abspath(args.out)
    for what, path in (("keys", args.keys), ("icon", args.icon), ("Campaign ELF", args.sp_elf),
                       ("Multiplayer ELF", args.mp_elf), ("hacbrewpack", args.hacbrewpack)):
        if not os.path.isfile(path):
            sys.exit(f"{what} not found: {path}")
    if not args.dev:
        for elf in (args.sp_elf, args.mp_elf):
            with open(elf, "rb") as f:
                if f"rexglue-v{args.version}-".encode() not in f.read():
                    sys.exit(f"{elf} is not a build of tag v{args.version} (--dev for a test pack)")
    usage = subprocess.run([args.hacbrewpack, "--help"], capture_output=True)
    if b"--extraprogram" not in usage.stdout + usage.stderr:
        sys.exit(f"{args.hacbrewpack} lacks --extraprogram: apply patches/hacbrewpack-extraprogram.patch")
    devkitpro = os.environ.get("DEVKITPRO", os.path.expanduser("~/devkitpro"))
    env = dict(os.environ, DEVKITPRO=devkitpro,
               PATH=os.pathsep.join([os.path.join(devkitpro, "tools", "bin"), os.environ["PATH"]]))

    tid = base.TITLE_ID
    stage = os.path.join(args.out, "stage")
    shutil.rmtree(stage, ignore_errors=True)
    os.makedirs(stage)
    exefs_sp = os.path.join(stage, "exefs_campaign")
    exefs_mp = os.path.join(stage, "exefs_multiplayer")
    base.make_exefs(exefs_sp, args.sp_elf, tid, env)
    base.make_exefs(exefs_mp, args.mp_elf, tid + 1, env)

    control = os.path.join(stage, "control")
    os.makedirs(control)
    nacp = os.path.join(control, "control.nacp")
    base.run(["nacptool", "--create", NAME, AUTHOR, args.version, nacp], env=env)
    with open(nacp, "rb") as f:
        patched = base.patch_nacp(f.read())
    with open(nacp, "wb") as f:
        f.write(patched)
    with open(args.icon, "rb") as f:
        icon = base.strip_jpeg(f.read())
    with open(os.path.join(control, "icon_AmericanEnglish.dat"), "wb") as f:
        f.write(icon)
    control_mp = os.path.join(stage, "control_multiplayer")
    shutil.copytree(control, control_mp)

    romfs_mp = romfs(stage, "romfs_multiplayer", "mp_")
    romfs_sp = romfs(stage, "romfs_campaign", "sp_")
    _, program_mp, control_nca_mp = base.hacbrewpack(
        args, os.path.join(stage, "pack_multiplayer"), tid + 1, exefs_mp, control_mp,
        ["--romfsdir", romfs_mp, "--nacptitleid", f"{tid:016x}"])
    nsp, _, _ = base.hacbrewpack(
        args, os.path.join(stage, "pack_application"), tid, exefs_sp, control,
        ["--romfsdir", romfs_sp, "--extraprogram", program_mp, "--extracontrol", control_nca_mp])
    final = os.path.join(args.out, f"mw3nx-{args.version}-{tid:016X}.nsp")
    os.replace(nsp, final)
    shutil.rmtree(stage)  # NCAs encrypted with the builder's keys: only the NSP is kept
    print(f"{final}: {os.path.getsize(final) / (1 << 20):.1f} MB")


if __name__ == "__main__":
    main()
