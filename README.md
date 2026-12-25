<p align="center">
  <img src="docs/banner.jpg" alt="MW3NX — Modern Warfare 3 for Nintendo Switch" width="100%">
</p>

<p align="center">
  <b>Call of Duty: Modern Warfare 3 (Xbox 360) on Nintendo Switch, natively recompiled.</b><br>
  No emulator: the game's code is translated to C++ and compiled for the Switch's ARM cores.
</p>

<p align="center">
  <img src="https://img.shields.io/badge/Nintendo%20Switch-E60012?style=for-the-badge&logo=nintendoswitch&logoColor=white" alt="Nintendo Switch">
  <img src="https://img.shields.io/badge/status-v0.2.1-green?style=for-the-badge" alt="Status: v0.2.1">
  <a href="LICENSE"><img src="https://img.shields.io/badge/license-GPL--3.0-blue?style=for-the-badge" alt="License: GPL-3.0"></a>
</p>

---

## See it running

<p align="center">
  <a href="https://www.youtube.com/watch?v=A59NifuHL5w">
    <img src="docs/video.jpg" alt="MW3NX running on a Nintendo Switch (YouTube video)" width="80%">
  </a><br>
  <sub>▶ Watch on YouTube: the campaign and multiplayer on a real Switch.</sub>
</p>

> [!NOTE]
> **v0.2.0: online multiplayer over the internet.** Open System Link and the list shows the games of every
> Switch online, wherever they are. No servers to run, no codes, nothing to set up: see
> [Playing online](#playing-online). The campaign, Special Ops and multiplayer run on real hardware from a single
> installed [NSP](https://github.com/dxmxlxtxxn/mw3nx/releases/latest). It is an early release: expect bugs, and report
> them with your logs (see [Reporting problems](#reporting-problems)).

> [!IMPORTANT]
> **This repository does not and never will contain game data.** You need your own original copy of Modern Warfare 3
> for Xbox 360 and its title update. Everything generated from your files is for you only and must not be shared.

## Contents

[See it running](#see-it-running) · [What it is](#what-it-is) · [Status](#status) · [Installing](#installing) · [Playing online](#playing-online) · [How it works](#how-it-works) ·
[Building from source](#building-from-source) · [Credits](#credits) · [License](#license)

## What it is

MW3NX is a **static recompilation** of Modern Warfare 3 for Xbox 360: the campaign and Special Ops (`default.xex`) and
multiplayer (`default_mp.xex`), disc version 0.0.0.2 with **Title Update 24**. The game's PowerPC code is translated to
C++ ahead of time and compiled for the Switch, so nothing is emulated while you play. A custom Vulkan renderer, on
Mesa's NVK driver, draws the graphics.

It is built on **[mw2nx](https://github.com/kyokoxdev/mw2nx)**, the Modern Warfare 2 port that does the same for the
series' previous engine (IW4). MW3 uses IW5, its direct successor, so the runtime, renderer, shader pipeline and
packaging are reused; what changes are the addresses and the details specific to MW3.

## Status

| Stage | Status |
|---|---|
| Build tools (ReXGlue, xexdump) | ✅ Done |
| Multiplayer translated to C++ (26,373 functions) | ✅ Done, no analysis errors |
| mw2nx's patches ported to MW3's addresses | ✅ Done ([docs/MW3.md](docs/MW3.md)) |
| Switch build (devkitA64 + libnx) | ✅ `mw3mp` and `mw3sp` build |
| Shader libraries from MW3's fastfiles | ✅ Multiplayer and campaign |
| Multiplayer on a real Switch | ✅ 55-60 fps in a full match with bots (PGO + LTO + native culling) |
| Multiplayer bots (Bot Warfare, D-pad menu) | ✅ Working |
| Online multiplayer over the internet (System Link, Switch to Switch) | ✅ Working, on by default |
| Campaign and Special Ops (`mw3sp`) | ✅ Playable: cutscenes at 60 fps, missions at 45-60 fps (PGO + LTO), saves and achievements |
| Single NSP with campaign + multiplayer, 4 cores | ✅ Working: switching modes from the game's menus |
| PC installer (multiplayer and campaign shaders, bots) | ✅ Windows and Linux |
| Campaign safe-area margin | ⏳ Pending |
| Model detail, lighting volume | ⏳ Pending |

The detailed technical log, with every address and how it was verified, is in [docs/MW3.md](docs/MW3.md).

## Installing

Installing is as simple as mw2nx: **a PC installer that reads your original copy** and **one file to install on
the Switch**.

### What you need

- A **Nintendo Switch running Atmosphère** (custom firmware).
- Your **Modern Warfare 3 disc for Xbox 360** dumped to an ISO (USA version).
- **Title Update 24** from your console (the file `tu00000002_00000000` your Xbox 360 downloaded when it updated the
  game).
- A PC with **Windows or Linux** and **Python 3.11 or later**.
- About **15 GB free** on the PC and similar space on the SD card.

### Release files

| File | What it is |
|---|---|
| `mw3nx-x.y.z.nsp` | **The whole game to install on the Switch**: campaign, Special Ops and multiplayer in one application with one icon. You switch modes from the game's menus, as on the Xbox 360. |
| `mw3nx-setup-x.y.z.zip` | The PC installer: reads your ISO and title update and prepares the SD card. |

The standalone `.nro` files (`mw3mp.nro`, `mw3sp.nro`) are only used during development to test each part.

### Steps

1. **Prepare the game files on your PC.** Unzip `mw3nx-setup-x.y.z.zip`, put your ISO and the file
   `tu00000002_00000000` in that folder and run:
   ```
   python mw3nx_setup.py
   ```
   On Windows you can also double-click it. The installer checks that the disc and the update are the right ones,
   extracts the files, downloads Microsoft's shader compiler and builds the shader libraries **from your own copy**.
   It takes 20 to 60 minutes depending on the PC. The result is in the `sd/` folder.
2. **Copy to the SD card.** Copy the `atmosphere` folder inside `sd/` to the root of the SD card (merge it with the
   existing one). The game's files end up in `atmosphere/contents/01F2D6C0A9E50000/`.
3. **Install the game on the Switch.** Install `mw3nx-x.y.z.nsp` with your usual NSP installer (for example DBI or
   Tinfoil).
4. **Play.** Open *Call of Duty: Modern Warfare 3* from the HOME menu. If a file is missing, the game tells you which
   one and where to copy it.

### Tips

- **Raise the CPU clock.** The port is limited by the CPU, not the GPU. Use **sys-clk** (or Ultrahand's clock
  overlay) with a profile for the title ID `01F2D6C0A9E50000`: CPU 1785 MHz, GPU 614 MHz and memory 1600 MHz or more
  (2133 MHz if your setup allows it).
  - Players' performance reports show the difference. At the stock 1020 MHz CPU, New York's streets in the campaign
    averaged about 25 fps with constant stutters. At 1581-1785 MHz the same mission holds 42-46 fps.
  - Raising only the GPU barely helps: docked at 768 MHz with the CPU at 1020 MHz still averaged about 44 fps.
  - Without a profile, multiplayer loses about half its frame rate.
- The first time you load each map its shaders are compiled and there may be stutters; after that the map loads with
  its cache ready.

## Playing online

Online play is **on by default** in the multiplayer: there is nothing to install or configure.

1. Start the multiplayer and wait about 20 seconds in the main menu while the console joins the online lobby.
2. **To host:** open **System Link**, create a game and wait in its lobby.
3. **To join:** open **System Link**. The games of every Switch online appear in the list, next to the ones on your own
   network. Pick one and join. A game can take up to a minute to appear: leave the menu and open it again.

How it works: each console posts where the internet can reach it on public MQTT brokers (free message servers that
already exist; the project runs no server), reads everyone else's posts, and sends its System Link searches to every
console online. The consoles then talk to each other directly: the game opens its ports on your router by itself
(UPnP) and opens a path through the routers on both sides (UDP hole punching).

- **Who you can play with:** other Switches running mw3nx, on the same version. Not Xbox Live, real Xbox 360
  consoles, Xenia or other ports.
- **If you cannot join or nobody sees your game:** turn on UPnP in your router, or forward UDP ports 31000-31002 to
  your Switch by hand. Some mobile data connections and carrier NATs block direct connections between players.
- **To turn it off:** add `net_online_lobby = false` to `mw3mp.toml` in `atmosphere/contents/01F2D6C0A9E50000/`.

## Updates

When a new version comes out, the installed game tells you before the game starts and offers to download its NSP to
`sdmc:/mw3nx/`. Install it with DBI or Tinfoil, and run the new PC setup too if the release notes ask for it. The
check is a single request to GitHub as the game starts. To turn it off, add `mw3nx_update_check = false` to
`mw3mp.toml` and `mw3sp.toml`.

## Anonymous performance reports

The installer asks whether you want to help make mw3nx faster by sending anonymous performance reports. If you say
yes, the game sends one short line when each map or mission ends: fps, stutters, the map, clocks, dock or handheld
mode, and the console model. It sends nothing personal and never sends during a match, so it does not slow the game
down. It is off unless you say yes. [PRIVACY.md](PRIVACY.md) lists every field and how to turn it on or off.

## Reporting problems

Open an [issue](https://github.com/dxmxlxtxxn/mw3nx/issues) saying what you did and what happened, and attach the
`logs` folder from `atmosphere/contents/01F2D6C0A9E50000/`. If the game crashed, also attach the newest file in
`atmosphere/crash_reports/`. Never attach game files.

## How it works

```
 your disc + TU24         on the PC (at build time)                    on the Switch
 default(_mp).xex ──▶  loader: decrypts, decompresses and patches     mw3nx (.nsp / .nro)
 default(_mp).xexp     ReXGlue generator: one C++ function   ──▶      ├ recompiled game code
                       per PowerPC function → GCC (LTO, PGO)          ├ runtime: kernel, memory, threads, files, audio
 fastfiles (.ff)  ──▶  shaders → XenosRecomp → dxc           ──▶      ├ native renderer → Vulkan (NVK)
                       → shader library                               └ Switch layer: threads, cores, display
```

- **Recompilation:** ReXGlue analyses the Xbox 360 executable and generates one C++ function for every PowerPC
  function.
- **Runtime:** an implementation of the Xbox 360 kernel and libraries (derived from Xenia) stands in for the console's
  system: memory, threads, files, sound, controllers and networking.
- **Graphics:** the GPU is not emulated. The renderer reads the commands the game sends to the 360's GPU and draws them
  with Vulkan. The game's shaders are translated to SPIR-V at install time, from your own disc.
- **One application, two programs:** the NSP holds the campaign as program 0 and multiplayer as program 1. When the
  game starts the other executable, as it does on the 360, the Switch switches programs (`appletExecuteProgram`).

Technical details are in [docs/technical.md](docs/technical.md) (inherited from mw2nx) and [docs/MW3.md](docs/MW3.md).

## Building from source

For developers. You need Linux or WSL2, your ISO and TU24. In short:

```bash
# 1. Game files (they never go into the repository)
mkdir -p work/load_tu24
#    copy default_mp.xex (from the disc) and default_mp.xexp (from TU24) into work/load_tu24/

# 2. Host tools (LLVM/clang 21, CMake, Ninja)
python3 tools/fetch_thirdparty.py
cmake -S sdk -B out/host-linux -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_C_COMPILER=clang -DCMAKE_CXX_COMPILER=clang++ \
  -DCMAKE_PROJECT_ReXGlue_INCLUDE=$PWD/cmake/host_tools_inject.cmake -DREXGLUE_HOST_HEADLESS=ON
cmake --build out/host-linux --target rexglue xexdump

# 3. Generate the multiplayer's C++ and apply the fixes
tools/codegen_mw3mp.sh
```

The Switch build (devkitA64, libnx, Mesa NVK) follows [docs/building.md](docs/building.md); Mesa is built with
`tools/mw3/build_mesa_cloud.sh`. The NSP is packed with `tools/mw3/make_nsp.py`, which needs hacBrewPack v3.05 with
`patches/hacbrewpack-extraprogram.patch` and your own console's keys (never committed).

## Credits

### mw2nx, by kyokoxdev

> **MW3NX would not exist without [mw2nx](https://github.com/kyokoxdev/mw2nx).** All the groundwork is
> **kyokoxdev**'s: the Switch runtime, the native Vulkan renderer, the shader pipeline, native culling, the NSP
> packaging, the PC installer and the whole method for bringing an Xbox 360 Call of Duty to the Switch. This project
> takes that work and adapts it to Modern Warfare 3: the addresses, the formats and the details specific to IW5. If
> you like MW3NX, go give mw2nx a star.

### Other projects

- **[ReXGlue SDK](https://github.com/rexglue/rexglue-sdk)**: Xbox 360 static recompilation.
- **[Xenia](https://github.com/xenia-project/xenia)**: the Xbox 360 kernel and libraries the runtime is based on.
- **XenonRecomp / XenosRecomp**: shader translation.
- **mesa-switch**, **devkitPro** and **libnx**: the Vulkan driver and the Switch tools.
- **[Bot Warfare for IW5](https://github.com/ineedbots/iw5_bot_warfare)**, by INeedGames / INeedBots and contributors:
  the multiplayer bots.
- **[CoD Xe](https://github.com/michaeloliverx/codxe)**, by michaeloliverx: the method for loading scripts and bots on
  the Xbox 360 version.
- **[gsc-tool](https://github.com/xensik/gsc-tool)**, by xensik: the GSC script compiler.
- **[libmspack](https://www.cabextract.org.uk/libmspack/)**: LZX decompression of the fastfiles.
- **hacBrewPack**, by The-4n: NSP packing.

The full list of projects and licenses is in [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md). mw2nx's original
documentation is kept in [docs/README-mw2nx.md](docs/README-mw2nx.md).

## License

GPL-3.0, like mw2nx. See [LICENSE](LICENSE).

A fan project, not affiliated with Activision, Infinity Ward, Sledgehammer Games, Microsoft or Nintendo. *Call of Duty*
and *Modern Warfare* are trademarks of Activision. No game files are distributed: an original copy is required.
