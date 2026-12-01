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
| 3 | MW2 hooks mapped to MW3 addresses | in progress (table below) |
| 4 | Switch build (devkitA64 + libnx) | blocked: pkg.devkitpro.org answers 403 to this environment |
| 5 | Shader library from MW3 fastfiles | to do (zone reader for IW5) |
| 6 | Main menu on hardware | — |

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
| `82292558` | crt | Sleep wrapper | — | |
| `821E3FFC` | crt | streaming retry sleep call site | — | |
| `823D17F0` | crt | FX code mesh reserve | — | |
| `823F1FD0` + `83D7D600` | crt | frame mesh begin + state | — | |
| `82413980` `82413B20` `82413D38` `82413F78` | crt | CPU skinning, 1-4 bones | — | |
| `824141F8` `824142F8` | crt | CPU skinning, rigid | — | |
| `823F2810` `823F7DB8` | volume_writes | lighting volume writer | — | |
| `8232E1C0` `823C3DD0` `823ED01C` `823ED3E8` `823ED660` `823ED9C8` + `837A0868` `837A5890` | graphics_preset | draw distance / LOD / prop cull | — | optional for first light |
| `820015A4` `82055190` `820551A0` `820551B0` `8240DDA0` + `8379B610` `8379B860` `83B3CBE4` | native_cull | native culling | — | optional (optimization) |

Tools: `tools/mw3/xref.py` (strings, lis+lo16 references, bl callers, owning function from .pdata),
`tools/inspect/ppc_dis.py`.
