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

// The dvar pool, for the graphics presets (mw2mp_graphics_preset.cpp). Dvar_RegisterNew (sub_8232F168) takes dvar_t
// #count, 0x44 bytes each, from 0x837C6CE8 (lis r11,-31876; addi r28,r11,27880; mulli r9,count,0x44; add r31,r9,r28)
// and the count from 0x837C1CC8 (lwz r11,7368(r30); cmpwi cr6,r11,0x1000). dvar_t: +0 name, +4 flags (u16, lhz in
// Dvar_Reregister sub_8232F0B0), +6 type (stb r27,6(r31)), +7 modified (8 stb ...,7 in the dvar code), +8 current,
// +0x18 latched, +0x28 reset (the stw / stfs of 8, 0x18, 0x28 at 0x8232F284..). Types as MW2's: bool 0
// (Dvar_RegisterBool sub_8232F4B8: li r4,0), int 5. No LOD hook yet (MW2_XMODEL_LOD_FOR_DIST stays undefined).
#define MW2_DVAR_POOL 0x837C6CE8u
#define MW2_DVAR_COUNT 0x837C1CC8u
#define MW2_DVAR_STRIDE 0x44
#define MW2_DVAR_TYPE 6
#define MW2_DVAR_MODIFIED 7
#define MW2_DVAR_CURRENT 8
#define MW2_DVAR_LATCHED 0x18
#define MW2_DVAR_RESET 0x28

// The native renderer, as MW2's default, now that tools/mw3/build_mw3mp_shaders.sh builds mw3mp_shaders.spvpack from the
// disc's fastfiles. Test 2 ran on the SDK's Xenos GPU emulation (menus fine, a match far too slow to load):
// mw2mp_renderer = "xenos" in mw3mp.toml goes back to it.
#define MW2_DEFAULT_RENDERER "native"

// The shader library and pipeline cache: named apart from MW2's.
#define MW2MP_SHADER_LIBRARY_FILE "mw3mp_shaders.spvpack"
#define MW2MP_NATIVE_CACHE_FOLDER "cache_mw3mp"
