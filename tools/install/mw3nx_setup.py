"""mw3nx setup: makes everything the game needs on the SD card, from your own Modern Warfare 3 disc and Title Update 24.

One run, on Windows or Linux, Python 3.11 or later and nothing else to install:
  1. checks your disc image (Xbox 360, USA) and your Title Update 24 file (tu00000002_00000000);
  2. extracts the disc and the update;
  3. downloads Microsoft's shader compiler (dxc) and builds both shader libraries (multiplayer, campaign + Special
     Ops) from your own fastfiles;
  4. builds the Bot Warfare mod (bots in multiplayer) from your own game scripts;
  5. lays it all out in
       <out>/atmosphere/contents/01F2D6C0A9E50000/     for the NSP (default), or
       <out>/switch/mw3mp/                             for the development .nro files (--layout nro)
     Copy the folder inside <out> to the root of the SD card.

Nothing it makes may be shared: it is derived from your disc. A second run redoes only the shader libraries and the
mod that are missing (or all of them with --redo).

usage: python mw3nx_setup.py [--iso DISC.iso] [--tu tu00000002_00000000] [--out FOLDER] [--layout nsp|nro]
                             [--jobs N] [--no-shaders] [--no-bots] [--redo]
(on Windows, double-clicking it works too: it finds an .iso and the update placed beside it, or asks for them)
"""
import argparse
import concurrent.futures
import hashlib
import os
import platform
import shutil
import subprocess
import sys
import tarfile
import urllib.request
import zipfile

# Runs from the setup kit (tools/mw3/install/make_setup_zip.py), which has everything beside this script.
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import xiso  # noqa: E402
from stfs_extract import Stfs  # noqa: E402

TITLE_ID = 0x415608CB
APP_ID = "01F2D6C0A9E50000"
TU_NAME = "tu00000002_00000000"
TU_XEXP = ("default_mp.xexp", "default.xexp")
# The files TU24 patches (SHA-1 of the whole file, from the USA disc) and TU24 itself. Another disc's executables
# take the patch to the wrong image: the game starts to a black screen or not at all.
DISC_SHA1 = {"default.xex": "934cc0d342104ea94660468c6767802ff7439df2",
             "default_mp.xex": "b9c8917d5c4bf1d62ec03d3b0e06110347dbceca"}
TU_SHA1 = "dbe8b529bafbc066a53e54d9d118176a7be18304"
# DXC v1.9.2609, the version mw3nx's shader libraries are built and tested with.
DXC = {
    "windows": ("https://github.com/microsoft/DirectXShaderCompiler/releases/download/v1.9.2609/dxc_2026_09_29.zip",
                "ad31b1fc8443175d204f77a611fdb3ef2ec42759bdc2f1167368de24a4a7e7f1", "bin/x64/dxc.exe"),
    "linux": ("https://github.com/microsoft/DirectXShaderCompiler/releases/download/v1.9.2609/"
              "linux_dxc_2026_09_28.x86_x64.tar.gz",
              "96faadc7f5c282d2ffda49804beb4c3ee38127bc252b723234e3c5cdf7aa39a1", "bin/dxc"),
}
EXE = ".exe" if os.name == "nt" else ""


def say(text=""):
    print(text, flush=True)


def system():
    name = {"Windows": "windows", "Linux": "linux"}.get(platform.system())
    if not name or platform.machine().lower() not in ("amd64", "x86_64"):
        sys.exit(f"this PC ({platform.system()} {platform.machine()}) is not supported: Windows or Linux on x86-64")
    return name


def download(url, dst, sha256=None, tries=4):
    """url to dst through dst.part, with a progress line; checks sha256 when given."""
    part = dst + ".part"
    for attempt in range(1, tries + 1):
        digest = hashlib.sha256()
        try:
            with urllib.request.urlopen(url, timeout=60) as r, open(part, "wb") as f:
                total, done = int(r.headers.get("Content-Length") or 0), 0
                while chunk := r.read(1 << 20):
                    f.write(chunk)
                    digest.update(chunk)
                    done += len(chunk)
                    print(f"\r  {done >> 20} MB" + (f" of {total >> 20} MB" if total else ""), end="", flush=True)
            print()
            break
        except OSError as e:
            print()
            if attempt == tries:
                sys.exit(f"cannot download {url}: {e}\ncheck the internet connection and run this again")
            say(f"  the download stopped ({e}), trying again ({attempt + 1} of {tries})")
    if sha256 and digest.hexdigest() != sha256:
        os.remove(part)
        sys.exit(f"{os.path.basename(dst)}: the download is not the expected file (checksum differs)")
    os.replace(part, dst)


def ask(prompt):
    try:
        return input(prompt).strip().strip('"')
    except EOFError:
        sys.exit("\nnothing given: pass it on the command line (python mw3nx_setup.py --help)")


def perf_reports_answer(given):
    """The player's choice about anonymous performance reports (mw2mp/src/mw2mp_perf_reports.cpp, PRIVACY.md)."""
    if given:
        return given
    if not sys.stdin.isatty():
        return "no"
    say()
    say("Help make mw3nx faster? The game can send anonymous performance reports when a level ends:")
    say("  frames per second, long frames, the map, the console's clocks, dock or handheld, the console model.")
    say("  Nothing personal: no user name, no serial number, no IP kept, no game files. It never sends while you play")
    say("  a level and does not slow the game down. Details: PRIVACY.md on the project's GitHub page.")
    while True:
        try:
            answer = input("Send anonymous performance reports? [y/N]: ").strip().lower()
        except EOFError:
            return "no"
        if answer in ("", "n", "no"):
            return "no"
        if answer in ("y", "yes", "s", "si", "sí"):
            return "yes"


def find_iso(given):
    if given:
        return given
    for folder in (HERE, os.path.join(HERE, "iso"), os.getcwd()):
        if os.path.isdir(folder):
            for name in sorted(os.listdir(folder)):
                if name.lower().endswith(".iso"):
                    return os.path.join(folder, name)
    return ask("Path to your Modern Warfare 3 disc image (.iso): ")


def find_tu(given, iso):
    if given:
        return given
    for folder in (os.path.dirname(os.path.abspath(iso)), HERE, os.getcwd()):
        for name in (TU_NAME, TU_NAME.upper()):
            if os.path.isfile(os.path.join(folder, name)):
                return os.path.join(folder, name)
    return ask(f"Path to your Title Update 24 file ({TU_NAME}): ")


def sha1_file(path):
    h = hashlib.sha1()
    with open(path, "rb") as f:
        while chunk := f.read(1 << 20):
            h.update(chunk)
    return h.hexdigest()


def check_disc(iso, any_disc):
    try:
        with xiso.Xiso(iso) as x:
            root = {name.lower(): (start, size) for name, _, start, size in x.root()}
            if "default_mp.xex" not in root or "default.xex" not in root:
                sys.exit(f"{iso}: no default.xex and default_mp.xex on it: it is not a Modern Warfare 3 disc")
            wrong = [n for n, want in DISC_SHA1.items() if hashlib.sha1(x._read(*root[n])).hexdigest() != want]
    except (xiso.XisoError, OSError) as e:
        sys.exit(f"cannot read the disc {iso}: {e}")
    if wrong and not any_disc:
        sys.exit(f"{iso}: {' and '.join(wrong)} on this disc are not the ones Title Update 24 patches (USA disc). "
                 "mw3nx is built for that disc only; another one starts to a black screen.\n"
                 "To try it anyway: --any-disc")
    if wrong:
        say(f"  warning: {' and '.join(wrong)} differ from the USA disc's (--any-disc)")


def title_update(tu):
    if not os.path.isfile(tu):
        sys.exit(f"no Title Update 24 at {tu}")
    s = Stfs(tu)
    entries = {e["name"].lower(): e for e in s.entries() if not e["dir"]}
    if s.title_id != TITLE_ID or any(n not in entries for n in TU_XEXP):
        sys.exit(f"{tu} is not Modern Warfare 3's Title Update 24")
    if sha1_file(tu) != TU_SHA1:
        say("  warning: this update is not byte for byte the one mw3nx was tested with (it may still work)")
    return s, entries


def extract(iso, dst):
    game = os.path.join(dst, "game")
    say(f"Extracting the disc to {game}")
    last = [-1]

    def progress(done, total, rel):
        pct = done * 100 // total
        if pct != last[0]:
            last[0] = pct
            print(f"\r  {pct:3d} %  {rel[:60]:<60}", end="", flush=True)
    with xiso.Xiso(iso) as x:
        n = x.extract(game, skip=lambda rel: rel.lower().startswith("$systemupdate/"), progress=progress)
    say(f"\n  {n} files")


def dxc(cache, name):
    url, sha, exe = DXC[name]
    folder = os.path.join(cache, "dxc-1.9.2609")
    path = os.path.join(folder, *exe.split("/"))
    if os.path.isfile(path):
        return path
    archive = os.path.join(cache, url.rsplit("/", 1)[1])
    if not os.path.isfile(archive):
        say("Downloading the shader compiler (Microsoft's dxc)")
        download(url, archive, sha)
    say("Unpacking the shader compiler")
    if archive.endswith(".zip"):
        with zipfile.ZipFile(archive) as z:
            z.extractall(folder)
    else:
        with tarfile.open(archive) as t:
            t.extractall(folder, **({"filter": "data"} if hasattr(tarfile, "data_filter") else {}))
    os.chmod(path, 0o755)
    os.remove(archive)
    return path


def run(*cmd, cwd=None):
    r = subprocess.run(cmd, capture_output=True, text=True, cwd=cwd)
    if r.returncode:
        sys.exit(f"{os.path.basename(cmd[0])} failed ({r.returncode}):\n{r.stdout[-2000:]}{r.stderr[-2000:]}")
    return r.stdout


def is_mp(name):
    """A multiplayer fastfile: the maps (mp_*), the shared zones (*_mp) and their update patches (patch_mp*)."""
    n = name.lower()
    return n.startswith("mp_") or n.endswith("_mp.ff") or n.startswith("patch_mp")


def fastfiles(dst, pack):
    game, update = os.path.join(dst, "game"), os.path.join(dst, "update")
    found = [os.path.join(d, f) for d in (game, update) for f in sorted(os.listdir(d)) if f.lower().endswith(".ff")]
    return [p for p in found if is_mp(os.path.basename(p)) == (pack == "mw3mp_shaders")]


def unzone(tools, ff, zones):
    zone = os.path.join(zones, os.path.basename(ff)[:-3] + ".zone")
    r = subprocess.run([os.path.join(tools, "ff_unlzx" + EXE), ff, zone], capture_output=True, text=True)
    return zone if r.returncode == 0 and os.path.isfile(zone) else None


def compile_one(dxc_exe, hlsl, spv):
    stage = ["-T", "vs_6_6", "-fvk-invert-y"] if os.path.basename(hlsl).startswith("v_") else ["-T", "ps_6_6"]
    r = subprocess.run([dxc_exe, "-spirv", *stage, "-E", "main", "-HV", "2021", "-fspv-target-env=vulkan1.2",
                        "-fvk-use-dx-layout", "-Fo", spv, hlsl], capture_output=True)
    return r.returncode == 0


def shaders(pack, dst, work, tools, dxc_exe, jobs):
    """dst/<pack>.spvpack and .spvidx from the fastfiles, as tools/mw3/build_mw3mp_shaders.sh builds them: each
    fastfile to its zone (LZX), its shaders out, the zone deleted (they are large); then XenosRecomp, dxc, the packer."""
    zones = fastfiles(dst, pack)
    say(f"Building {pack} from {len(zones)} fastfiles")
    shutil.rmtree(work, ignore_errors=True)
    dirs = {k: os.path.join(work, k) for k in ("zones", "containers", "hlsl", "spirv")}
    for d in ("zones", "containers", "spirv"):
        os.makedirs(dirs[d])
    os.makedirs(dirs["containers"] + "_parts")
    skipped, done = [], 0

    def one(ff):
        zone = unzone(tools, ff, dirs["zones"])
        if not zone:
            return os.path.basename(ff)
        # Each zone into its own folder: two zones with a shader in common never write the same file at once.
        own = os.path.join(dirs["containers"] + "_parts", os.path.basename(ff))
        r = subprocess.run([os.path.join(tools, "zone_containers_mw3" + EXE), own, zone],
                           capture_output=True, text=True)
        os.remove(zone)
        if r.returncode:
            return os.path.basename(ff)
        for f in os.listdir(own):
            target = os.path.join(dirs["containers"], f)
            if not os.path.exists(target):
                os.replace(os.path.join(own, f), target)
        shutil.rmtree(own)
        return None
    with concurrent.futures.ThreadPoolExecutor(max(1, min(jobs, 4))) as pool:  # each zone can take ~1 GB of RAM
        for bad in pool.map(one, zones):
            done += 1
            if bad:
                skipped.append(bad)
            print(f"\r  fastfiles: {done} of {len(zones)}", end="", flush=True)
    shutil.rmtree(dirs["containers"] + "_parts", ignore_errors=True)
    say(f"\n  {len(os.listdir(dirs['containers']))} distinct shaders"
        + (f"; not readable: {', '.join(skipped)}" if skipped else ""))
    say("  translating the shaders (several minutes with no progress shown: do not close this window)")
    say("  " + run(os.path.join(tools, "mw2_hlsl" + EXE), dirs["containers"], dirs["hlsl"],
                   os.path.join(tools, "shader_common.h")).strip().splitlines()[-1])
    hlsl = sorted(os.path.join(r, f) for r, _, fs in os.walk(dirs["hlsl"]) for f in fs if f.endswith(".hlsl"))
    failed, done = [], 0
    with concurrent.futures.ThreadPoolExecutor(jobs) as pool:
        futures = {pool.submit(compile_one, dxc_exe, h,
                               os.path.join(dirs["spirv"], os.path.basename(h)[:-5] + ".spv")): h for h in hlsl}
        for f in concurrent.futures.as_completed(futures):
            done += 1
            if not f.result():
                failed.append(os.path.basename(futures[f])[:-5])
            if done % 100 == 0 or done == len(hlsl):
                print(f"\r  dxc: {done} of {len(hlsl)}", end="", flush=True)
    say(f"\n  dxc: {len(hlsl) - len(failed)} compiled, {len(failed)} left out (the game draws without them)")
    spvpack, spvidx = os.path.join(dst, pack + ".spvpack"), os.path.join(dst, pack + ".spvidx")
    pack_exe = os.path.join(tools, "mw2_pack" + EXE)
    run(pack_exe, dirs["containers"], dirs["spirv"], spvpack + ".part")
    os.replace(spvpack + ".part", spvpack)
    run(pack_exe, "--index", spvpack, spvidx)
    shutil.rmtree(work)
    say(f"  {spvpack} ({os.path.getsize(spvpack) >> 20} MB)")


def bots(dst, work, tools):
    """mods/bot_warfare: Bot Warfare (bundled sources) and mw3nx's start compiled against your own game scripts,
    as tools/mw3/gsc/build_bot_warfare.py does in development."""
    say("Building the Bot Warfare mod")
    shutil.rmtree(work, ignore_errors=True)
    os.makedirs(work)
    zones = []
    for ff in (os.path.join(dst, "game", "common_mp.ff"), os.path.join(dst, "update", "patch_mp.ff")):
        zone = unzone(tools, ff, work) if os.path.isfile(ff) else None
        if not zone:
            sys.exit(f"cannot read {ff}")
        zones.append(zone)  # patch_mp after common_mp: the update's scripts win
    out = os.path.join(dst, "mods", "bot_warfare")
    shutil.rmtree(out, ignore_errors=True)
    gsc = os.path.join(HERE, "gsc")
    r = subprocess.run([sys.executable, "-I", os.path.join(gsc, "build_bot_warfare.py"),
                        os.path.join(tools, "gsc-tool" + EXE), os.path.join(gsc, "iw5_xb_token.cpp"),
                        os.path.join(gsc, "iw5_bot_warfare"), os.path.join(work, "build"), out, *zones],
                       capture_output=True, text=True)
    shutil.rmtree(work, ignore_errors=True)
    lines = (r.stdout + r.stderr).strip().splitlines()
    if r.returncode:
        sys.exit("the bot mod did not build:\n" + "\n".join(lines[-15:]))
    say("  " + lines[-1])


def main():
    name = system()
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--iso", help="your disc image (default: the first .iso beside this script or in iso/)")
    ap.add_argument("--tu", help=f"your Title Update 24 file (default: {TU_NAME} beside the ISO or this script)")
    ap.add_argument("--out", default=os.path.join(HERE, "sd"),
                    help="where the SD card's folders are made (default: sd/ beside this script)")
    ap.add_argument("--layout", choices=("nsp", "nro"), default="nsp",
                    help="nsp: atmosphere/contents/<id>/ for the installed game (default); nro: switch/mw3mp/ for "
                         "the development mw3mp.nro and mw3sp.nro")
    ap.add_argument("--jobs", type=int, default=os.cpu_count() or 2, help="shaders compiled at once")
    ap.add_argument("--no-shaders", action="store_true", help="skip the shader libraries")
    ap.add_argument("--no-bots", action="store_true", help="skip the Bot Warfare mod")
    ap.add_argument("--redo", action="store_true", help="rebuild the shader libraries and the mod that already exist")
    ap.add_argument("--any-disc", action="store_true", help="carry on with a disc that is not the USA one")
    ap.add_argument("--perf-reports", choices=("yes", "no"),
                    help="send anonymous performance reports (fps, map, clocks; nothing personal: see PRIVACY.md). "
                         "Asked when not given")
    a = ap.parse_args()

    iso = find_iso(a.iso)
    if not os.path.isfile(iso):
        sys.exit(f"no disc image at {iso}")
    tu = find_tu(a.tu, iso)
    say(f"Checking the disc: {iso}")
    check_disc(iso, a.any_disc)
    say(f"Checking Title Update 24: {tu}")
    s, entries = title_update(tu)

    dst = os.path.join(a.out, *(("atmosphere", "contents", APP_ID) if a.layout == "nsp" else ("switch", "mw3mp")))
    reports = perf_reports_answer(a.perf_reports)
    cache = os.path.join(a.out, "cache")
    os.makedirs(cache, exist_ok=True)
    extract(iso, dst)
    os.makedirs(os.path.join(dst, "update"), exist_ok=True)
    for n, e in entries.items():
        with open(os.path.join(dst, "game" if n in TU_XEXP else "update", e["name"]), "wb") as f:
            f.write(s.read(e))
    say(f"Title Update 24 written: {len(TU_XEXP)} files to game/, {len(entries) - len(TU_XEXP)} to update/")

    if os.path.isdir(os.path.join(HERE, "pipelines")):  # the maps' pipeline lists: fewer stutters on a first visit
        shutil.copytree(os.path.join(HERE, "pipelines"), os.path.join(dst, "pipelines"), dirs_exist_ok=True)
        say("pipelines/ copied")

    tools = os.path.join(HERE, "bin", name)
    if name == "linux":  # a zip unpacked without its file modes
        for f in os.listdir(tools):
            if not f.endswith(".h"):
                os.chmod(os.path.join(tools, f), 0o755)
    if not a.no_shaders:
        dxc_exe = dxc(cache, name)
        say("Building the shader libraries: multiplayer first, then the campaign. Keep this window open until it says "
            "Done at the end.")
        for pack in ("mw3mp_shaders", "mw3sp_shaders"):
            say(f"{pack}:")
            if a.redo or not os.path.isfile(os.path.join(dst, pack + ".spvidx")):
                shaders(pack, dst, os.path.join(a.out, "work"), tools, dxc_exe, a.jobs)
            else:
                say(f"{pack}: already built (--redo to build it again)")
    if not a.no_bots:
        if a.redo or not os.path.isdir(os.path.join(dst, "mods", "bot_warfare")):
            bots(dst, os.path.join(a.out, "work"), tools)
        else:
            say("Bot Warfare: already built (--redo to build it again)")

    os.makedirs(dst, exist_ok=True)
    with open(os.path.join(dst, "perf_reports.txt"), "w") as f:
        f.write(reports + "\n")
    say(f"Anonymous performance reports: {reports} (change it in perf_reports.txt or run this again)")

    say()
    top = "atmosphere" if a.layout == "nsp" else "switch"
    say("=" * 60)
    say(f"Done. Copy {os.path.join(a.out, top)} to the root of your SD card (merge it with the folder already there).")
    if a.layout == "nsp":
        say("Then install the mw3nx NSP and start Call of Duty: Modern Warfare 3 from the HOME menu.")
    else:
        say("Put mw3mp.nro and mw3sp.nro together in sdmc:/switch/mw3mp/ (both read the shader libraries there)\n"
            "and start them from the Homebrew Menu.")
    say("These files come from your disc: never share them.")


if __name__ == "__main__":
    try:
        main()
    except KeyboardInterrupt:
        sys.exit("\nstopped: run it again to carry on")
    finally:
        if os.name == "nt" and sys.stdin.isatty():  # double-clicked on Windows: keep the window open
            try:
                input("Press Enter to close")
            except EOFError:
                pass
