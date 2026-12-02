// MW3 campaign and Special Ops (Xbox 360 TU24 default.xex, iw5sp_ship): forced into every mw2mp/src file mw3sp builds
// (mw3sp/CMakeLists.txt). MW3_GAME takes the MW3 code paths; MW3_CAMPAIGN picks the campaign's addresses inside them
// (tools/mw3/find_hooks.py finds them by the multiplayer's patterns; docs/MW3.md).

#pragma once

#define MW3_GAME 1
#define MW3_CAMPAIGN 1
#define MW2_CAMPAIGN 0
#define MW2_APP_NAME "mw3sp"
// The campaign reads the same game files as the multiplayer (the disc holds both executables).
#define MW2_NRO_GAME_FOLDER "/switch/mw3mp"

// XAudio's mixer entries: lis r10,-32184; addi r7,r10,-28568 / addi r7,r11,-28768 (0xC8 apart, as multiplayer's).
#define MW2_XAUDIO_THREADS "0x82478FA0,0x82479068"

// "Is a level loaded": the campaign has no cl_ingame, so sv_running stands in, as mw2sp does: Dvar_RegisterBool
// (sub_82305678; r3 "sv_running" at 0x82020538) at 0x8229DAC0, the dvar_t* stored at 0x83725AD8 (lis r7,-29070;
// stw r3,23256(r7)). Value at +8, as multiplayer's dvar_t.
#define MW2_IN_GAME_DVAR 0x83725AD8u
#define MW2_DVAR_VALUE_OFFSET 8

// The dvar pool (Dvar_RegisterNew sub_82305350: mulli 0x44, count with cmpwi 0x1000), the same dvar_t as multiplayer.
#define MW2_DVAR_POOL 0x83C47288u
#define MW2_DVAR_COUNT 0x83C42268u
#define MW2_DVAR_STRIDE 0x44
#define MW2_DVAR_TYPE 6
#define MW2_DVAR_MODIFIED 7
#define MW2_DVAR_CURRENT 8
#define MW2_DVAR_LATCHED 0x18
#define MW2_DVAR_RESET 0x28

#define MW2_DEFAULT_RENDERER "native"
#define MW2MP_SHADER_LIBRARY_FILE "mw3sp_shaders.spvpack"
#define MW2MP_NATIVE_CACHE_FOLDER "cache_mw3sp"
