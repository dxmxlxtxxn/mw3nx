// MW3 multiplayer (Xbox 360 TU24 default_mp.xex, iw5mp_ship): the game addresses and names mw2mp/src takes from the
// game, forced into every mw2mp/src file mw3mp builds (mw3mp/CMakeLists.txt), so those files build for MW3 with
// MW2's code paths. Each value and its evidence: docs/MW3.md.
//
// Hooks whose MW3 counterpart is in the shared sources under MW3_GAME: the CRT's three VMX copy kernels, the asset
// loader's read (DB_ReadXFileData), CPU skinning, the FX code mesh and the frame mesh, the streaming retry sleep
// (mw2mp_crt.cpp) and D3D's GPU hang handler (native/render/mw2mp_native_hooks.cpp). Not mapped yet, so compiled out
// for MW3: graphics presets (dvar pool, LOD, scene scale), the native bounds-tree cull, the lighting volume's writer
// hooks (hashing instead) and the GSC script mods (not built).

#pragma once

#define MW3_GAME 1
#define MW2_CAMPAIGN 0
#define MW2_APP_NAME "mw3mp"
#define MW2_NRO_GAME_FOLDER "/switch/mw3mp"

// XAudio's mixer thread: ExCreateThread at 0x82505F28 starts it at one of these two entries (r7, picked by a flag:
// lis r10,-32176; addi r7,r10,23008 / addi r7,r11,22808), 0xC8 apart as MW2's 0x820A56B0 / 0x820A5778.
#define MW2_XAUDIO_THREADS "0x82505918,0x825059E0"

// cl_ingame: Dvar_RegisterBool (sub_8232F4B8; r3 "cl_ingame" at 0x82015748, r4 0, r5 0x2001) at 0x821743AC, the
// dvar_t* stored at 0x82713608 (lis r10,-32143; stw r3,13832(r10)). The game sets it from the connection state (10 =
// active in MW3, 9 in MW2) and reads the value byte at +8 (lbz r10,8(r3) at 0x82172928), not MW2's +12.
#define MW2_IN_GAME_DVAR 0x82713608u
#define MW2_DVAR_VALUE_OFFSET 8

// First tests: the SDK's Xenos GPU emulation (slow: MW2 drew its menu at 5-6 fps that way, technical.md), which
// translates the game's shaders at run time. The native renderer needs mw3mp_shaders.spvpack, built from the disc's
// fastfiles by a shader tool that does not read IW5 zones yet. mw2mp_renderer = "native" in mw3mp.toml overrides it.
#define MW2_DEFAULT_RENDERER "xenos"

// The shader library and pipeline cache: named apart from MW2's.
#define MW2MP_SHADER_LIBRARY_FILE "mw3mp_shaders.spvpack"
#define MW2MP_NATIVE_CACHE_FOLDER "cache_mw3mp"
