# mw3nx: MW3 (Xbox 360, TU24) on the Switch — plan and status

Call of Duty: Modern Warfare 3 multiplayer (`default_mp.xex`, `iw5mp_ship.exe`, title `415608CB`, disc 0.0.0.2 patched
to **TU24 = 0.0.24.2**) by static recompilation, on top of mw2nx (MW2's port, same IW engine family).

## Inputs (yours, never committed)

- `work/load_tu24/`: `default_mp.xex` and `default.xex` from the disc, `default_mp.xexp` and `default.xexp` from the TU24
  package (`tools/inspect/stfs_extract.py tu00000002_00000000`).
- `work/dump_tu24_mp/`: the decrypted, patched image (`xexdump work/load_tu24 default_mp.xex work/dump_tu24_mp`).

## Milestones

| # | What | Status |
|---|---|---|
| 1 | Host tools (rexglue, xexdump) | done (`REXGLUE_HOST_HEADLESS=ON`, LLVM 21) |
| 2 | Codegen of `default_mp.xex` | done: 26,373 functions, 2 hand-declared, 0 analysis errors |
| 3 | MW2 hooks mapped to MW3 addresses | essentials done (table below); optional ones left |
| 3b | `mw3mp/` program: shared mw2mp/src + `mw3mp_game_remap.h` (MW3_GAME branches) | done; pre-build checks pass, edited sources syntax-check for MW3 and MW2 with host clang |
| 4 | Switch build (devkitA64 + libnx) | done: `mw3mp.nro` (45 MB) builds; devkitA64 from the devkitpro/devkita64 image, Mesa NVK by `tools/mw3/build_mesa_cloud.sh` |
| 5 | Shader library from MW3 fastfiles | done: `tools/mw3/build_mw3mp_shaders.sh`; all 16 maps + shared zones: 14,367 shaders, 0 failed |
| 6 | Main menu on hardware | **done (test 2)**: main menu, loads a split-screen match, Xenos GPU emulation. Test 1 aborted on 0x825072A8 (vtable-only function), fixed by gaps.toml |

## Codegen findings (mw3mp/overrides.toml)

| What | MW3 TU24 | MW2 TU6 | Evidence |
|---|---|---|---|
| setjmp | `0x8255A310` | `0x8241C710` | mfcr r4; stfd f14.. into r3 |
| longjmp | `0x8255B0B0` | `0x8241D470` | lfd f14,0(r7) at 0x8255B0EC, r7 = r3 |
| memcpy (CRT) | `0x82558550` | `0x8241A9F0` | std r3,-8(r1); clrlwi r6,r3,29; dcbt r0,r4 — 836 calls |
| memset (CRT) | `0x82558350` | `0x8241A890` | ori r6,r3,0; rlwimi r4,r4,8,16,23 — 726 calls |
| skip_msr | 685 regions | 330 | all pure CAS loops (`tools/mw3/msr_regions_check.py`) |

## MW2 hooks the multiplayer build uses, and their MW3 counterparts

Found by preprocessing `mw2mp/src` with the campaign and reference branches off (pcpp) and dropping comments:
29 code addresses and 6 data addresses (plus `mw2mp_gsc.cpp`'s 11, optional: script mods).

| MW2 MP | File | What | MW3 TU24 | Evidence |
|---|---|---|---|---|
| `823A9D04` | crt | VMX copy kernel (stvlx128 saves) | `824F8C84` | read_before_write: same pattern |
| `823AA1D0` | crt | VMX copy kernel (xor r30) | `824F9150` | read_before_write: same pattern |
| `823AA560` | crt | VMX copy kernel (both) | `824F94E0` | read_before_write: same pattern |
| `821B0B10` | crt | DB_ReadXFileData: r3 dst, r4 bytes, inflates into dst | `821AD1E8` | stw r3/r4 to g_load (0x8288F780)+0x3C/+0x40, then inflate(stream+0x30, 2) at 821AD21C |
| `820EBBA0` | native_hooks | D3D GPU hang handler | `820B7A48` | called by the D3D wait sub_820A0110 after `cmplwi r11,0x1388` (5000 ms); sets device+11069 \|= 3 (MW2 +10941); "GPU is hung" strings |
| `825A590C` (data) | native_stubs | cl_ingame dvar_t* | `82713608` | Dvar_RegisterBool(`cl_ingame` 0x82015748) = sub_8232F4B8 at 821743AC; **value byte at +8** (MW2 +12); connection state active = **10** (MW2 9) at 0x82172924 |
| `82292558` | crt | Sleep wrapper (Sys_Sleep) | `822AE590` | `b 0x824ED030` (Sleep); 87 call sites |
| `821E3FFC` | crt | streaming retry `li r3,50; bl Sleep` return address | `821F5B30` (likely), `821F5F7C` | both `bl 8240A430; li r3,50; bl 822AE590; bl 822AF0A8`; 821F5B30 is in the loader loop sub_821F5858 (MW2: loader loop). Hook both: only a shorter retry |
| `823D17F0` | crt | FX code mesh reserve | `823F43A0` | r3 buffer: +4 verts, +8 indices, **+12 a third count (new)**, index base +20 (slwi 1), caps +40/+44 (**+48 new**); same as MW2 plus the third stream. 5 callers |
| `823F1FD0` | crt | frame mesh begin | `824081C0` | stores +4 = bytes>>5 (32-byte vertices), +8, +12 vertex base, +16 index base into the state, from the frame context (0x83D11380 -> +0x1420..). Called from 82214678 |
| `83D7D600` (data) | crt | frame mesh state | `83CB2F20` | the address 824081C0 writes; index reserve `82408260` caps at 18432 (0x4800), vertex reserve `824082F8` at 8448 (0x2100) — MW2's numbers |
| `82413980` `82413B20` `82413D38` `82413F78` | crt | CPU skinning, 1-4 bones (r7 out, r5 count, 32-byte vertices) | `82418578` `82418720` `82418940` `82418B90` | each starts `slwi r11,r5,5`; called in order by the dispatcher sub_8241A4B0 with r7 = output |
| `824141F8` | crt | CPU skinning, rigid one matrix (r7 out, r4 count) | (`82418E18`, never called) | `mr r11,r7; cmplwi r4,0; beqlr`, 0x100 bytes as MW2's — no bl/b reaches it in MW3 MP |
| `824142F8` | crt | CPU skinning, rigid groups (r6 out, r4 count) | **changed**: `82418F20`, `824191F8` | MW3's second dispatcher sub_8241A5C0 calls these with r5 = u16 index list, r6 = count, r9 = output; outputs advance by count x 24 (slwi/add at 8241A638). Stamp (r9, r6 x 24): to verify on hardware |
| `823F2810` `823F7DB8` | volume_writes | lighting volume writer | not found (no function with MW2's eight brick offsets) | optional: `mw2mp_native_volume_by_writes = false` falls back to hashing (2-4 % of the ring thread) |
| `8232E1C0` `823C3DD0` `823ED01C` `823ED3E8` `823ED660` `823ED9C8` + `837A0868` `837A5890` | graphics_preset | draw distance / LOD / prop cull | not mapped | optional for first light: presets off |
| `820015A4` `82055190` `820551A0` `820551B0` `8240DDA0` + `8379B610` `8379B860` `83B3CBE4` | native_cull | native bounds-tree cull | `823FE448`; world `83D0016C`; mask `837B7630`, one `837B7440`; min/W/keep `820364D0`/`C0`/`B0`; outside `82049070`; arrays +40/+44 | 1000 bytes (250 instructions, as MW2's); node fields +24/+26/+30/+36, world +72/+76; the checked phase verifies the mapping on the device |
| `mw2mp_gsc.cpp` (11) | gsc | script mods (CoD Xe's MW2 TU6 addresses) | not mapped | optional; CoD Xe may carry IW5 TU24 addresses |

Tools: `tools/mw3/xref.py` (strings, lis+lo16 references, bl callers, owning function from .pdata),
`tools/inspect/ppc_dis.py`.

## The mw3mp program

`mw3mp/CMakeLists.txt` builds `mw2mp/src` (as `mw2sp` does for MW2's campaign) with `mw3mp/src/mw3mp_game_remap.h`
forced in. MW3's addresses sit in `#elif defined(MW3_GAME)` branches of the shared files, so MW2 still builds
unchanged. Also in the remap header: XAudio's mixer entries (`0x82505918`, `0x825059E0`), cl_ingame
(`0x82713608`, value at +8), the NRO folder (`/switch/mw3mp`) and the shader library name (`mw3mp_shaders.spvpack`).
Settings keep their `mw2mp_*` names (`mw3mp.toml`). Not built for MW3: `mw2mp_gsc.cpp` (script mods); compiled out:
the native cull, the lighting volume hooks, the graphics presets' dvar pool, LOD and scene-scale hooks.

## Pending for the NSP (requested)

- **Name:** "Call of Duty: Modern Warfare 3" in the NACP of both programs (the HOME menu title), not mw3mp / mw3sp.
- **Cover and icon:** the user's own image, passed to `tools/make_nsp.py --icon` as a local file, as mw2nx does
  (`docs/images/icon.jpg` is git-ignored). Never committed: game art is not ours to distribute.
- Keys: the user's own `prod.keys`, passed at build time and deleted afterwards; never committed.

## The mw3sp program (campaign and Special Ops)

`mw3sp/` builds `mw2mp/src` with `mw3sp/src/mw3sp_game_remap.h` (`MW3_GAME` + `MW3_CAMPAIGN`); `tools/mw3/find_hooks.py`
finds each hook by the multiplayer's patterns (it reproduces every multiplayer address).

| What | Multiplayer | Campaign |
|---|---|---|
| VMX copy kernels | `824F8C84` `824F9150` `824F94E0` | `8246C364` `8246C830` `8246CBC0` |
| DB_ReadXFileData | `821AD1E8` | `8213D008` |
| D3D GPU hang handler | `820B7A48` | `820A7620` |
| Video setup (scene scale) | `8240C830` | `823E1ED0` |
| Bounds-tree cull | `823FE448` | `823D3B80` (world `8407FAEC`, mask `83C37BD0`, one `83C379E0`, min/W/keep `820299B0`/`A0`/`90`, outside `820025AC`, arrays +40/+44) |
| FX code mesh reserve | `823F43A0` | `823C9AD8` |
| Frame mesh begin / state | `824081C0` / `83CB2F20` | `823DD860` / `840328A0` |
| Skinning, 1-4 bones | `82418578` `82418720` `82418940` `82418B90` | `823EDCF0` `823EDE98` `823EE0B8` `823EE308` |
| Skinning, groups (four each) | `82418F20` `824191F8` `82419568` `82419970` | `823EE698` `823EE970` `823EECE0` `823EF0E8` |
| Sys_Sleep / retry sites | `822AE590` / `821F5B30` `821F5F7C` | `822A5968` / `82185AB0` `82185EFC` |
| Dvar pool / count | `837C6CE8` / `837C1CC8` | `83C47288` / `83C42268` |
| In-game dvar | cl_ingame `82713608` | sv_running `83725AD8` |
| XAudio mixer entries | `82505918` `825059E0` | `82478FA0` `82479068` |
| setjmp / longjmp | `8255A310` / `8255B0B0` | `824CBB90` / `824CC5C0` |
| memcpy / memset | `82558550` / `82558350` | `824C9FE0` / `824C9E80` |
