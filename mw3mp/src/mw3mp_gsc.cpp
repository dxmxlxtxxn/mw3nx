// Script mods and bots for MW3 multiplayer (Xbox 360 TU24), ported from CoD Xe's IW5 plugin
// (github.com/michaeloliverx/codxe, src/game/iw5/mp: main.cpp, gsc.cpp, bots.cpp; GPL-3.0). Its addresses are TU24's,
// the same image as ours (Dvar_RegisterBool 0x8232F4B8 matches docs/MW3.md).
//
// MW3 runs compiled scripts only (no GSC source compiler in the game, unlike MW2: mw2mp/src/mw2mp_gsc.cpp), so:
//   - Scripts: DB_FindXAssetHeader(ASSET_TYPE_SCRIPTFILE, name) answers a ScriptFile read from
//     mods/<mw2mp_mod>/<name>.gscbin first (gsc-tool's format: "GSC\0", compressedLen, len, bytecodeLen little-endian,
//     the zlib'd source, the bytecode); DB_IsXAssetDefault says no for those.
//   - New script calls: a compiled script can only name the game's own builtins. addtestclient (token 0xEE) is
//     registered with an implementation of ours (retail's is empty); the bot methods go through getviewmodel's
//     trampoline: `self getviewmodel("botaction", "+fire")` (parameter 0 selects ours, the rest are its arguments).
//   - Bots: test clients join through SV_DirectConnect as NA_BOT, and SV_ClientThink takes their input from what the
//     bot methods set (IW5's SV_UpdateBots builds the usercmd inline, so SV_BotUserMove is no seam, as CoD Xe notes).
//
//   sdmc:/switch/mw3mp/mods/<name>/...   one folder per mod, compiled scripts under their game paths
//   mw2mp_mod = "<name>" in mw3mp.toml   the active mod ("" = none)
//
// Everything here runs on the server/script thread, so the bot table needs no lock.

#include <array>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <map>
#include <string>
#include <strings.h>
#include <system_error>

#include <rex/cvar.h>
#include <rex/filesystem.h>
#include <rex/hook.h>
#include <rex/logging.h>
#include <rex/memory/utils.h>
#include <rex/system/function_dispatcher.h>
#include <rex/system/kernel_state.h>
#include <rex/system/xmemory.h>

#include "mw2mp_graphics_preset.h"
#include "mw2mp_launch.h"

REXCVAR_DEFINE_STRING(mw2mp_mod, "bot_warfare", "MW3",
                      "Script mod: the folder name under mods/ beside the NRO (sdmc:/switch/mw3mp/mods/<name>), whose "
                      "compiled scripts (.gscbin) replace or add to the game's. \"\" = none")
    .lifecycle(rex::cvar::Lifecycle::kInitOnly);

// Game functions (TU24, CoD Xe's iw5/mp/symbols.h): the hooked ones, then the ones only called ("call only" keeps
// tools/direct_calls.py from counting them as hooks).
#define GAME_FN(name, address) \
  REX_EXTERN(__imp__sub_##address); \
  [[maybe_unused]] static PPCFunc* const name = __imp__sub_##address
REX_EXTERN(__imp__sub_821EEBF0);  // DB_FindXAssetHeader(type, name, allowCreateDefault) -> XAssetHeader
REX_EXTERN(__imp__sub_821EEEB0);  // DB_IsXAssetDefault(type, name)
REX_EXTERN(__imp__sub_822660E8);  // Scr_GetFunction(const char** name, int* type)
REX_EXTERN(__imp__sub_82233538);  // PlayerCmd_GetViewmodel(scr_entref_t)
REX_EXTERN(__imp__sub_822C7D60);  // SV_ClientThink(client_t*, usercmd_s*)
REX_EXTERN(__imp__sub_822CE380);  // SV_CalcPings()
REX_EXTERN(__imp__sub_82272800);  // G_SelectWeapon(clientNum, Weapon)
REX_EXTERN(__imp__sub_82244378);  // G_ShutdownGame(freeScripts)
GAME_FN(Scr_RegisterFunction, 822B13E8);        // (func, type, name token)  call only
GAME_FN(Scr_GetNumParam, 822BFA70);             // ()  call only
GAME_FN(Scr_GetString, 822BF108);               // (i)  call only
GAME_FN(Scr_GetInt, 822BEB30);                  // (i)  call only
GAME_FN(Scr_GetFloat, 822BEDD8);                // (i) -> f1  call only
GAME_FN(Scr_AddEntityNum, 822BFBD0);            // (entnum, classnum)  call only
GAME_FN(Scr_ErrorInternal, 822BD368);           // ()  call only
GAME_FN(G_IRand, 8226FC80);                     // (min, max)  call only
GAME_FN(GetProtocolVersion, 8232A320);          // ()  call only
GAME_FN(BG_NetDataChecksum, 820E0B50);          // ()  call only
GAME_FN(SV_Cmd_TokenizeString, 822889F0);       // (text)  call only
GAME_FN(SV_Cmd_EndTokenizedString, 82288A10);   // ()  call only
GAME_FN(SV_DirectConnect, 822C8AB0);            // (netadr_t by value: r3, r4)  call only
GAME_FN(SV_SendClientGameState, 822C6DD0);      // (client_t*)  call only
GAME_FN(SV_ClientEnterWorld, 822C6F50);         // (client_t*, usercmd_s*)  call only
GAME_FN(Dvar_FindMalleableVar, 8232E100);       // (name) -> dvar_t*  call only
GAME_FN(PMem_AllocFromSource_NoDebug, 823335F0);  // (size, alignment, type, source)  call only

namespace {

// Guest data and layouts (CoD Xe iw5/mp/structs.h; its static_asserts hold for 32-bit PowerPC, checked by compiling
// it for powerpc-unknown-linux-gnu: client_t 428928 bytes, gclient_s 14720, gentity_s 640, usercmd_s 44).
constexpr uint32_t kGEntities = 0x82DCCC80, kGEntitySize = 640;  // g_entities  call only
constexpr uint32_t kLevel = 0x82FDA080;                            // level_locals_t: gclient_s* clients at +0  call only
constexpr uint32_t kGClientSize = 14720;                          // gclient_s, playerState_s at +0
constexpr uint32_t kSvsNumClients = 0x836C630C, kSvsClients = 0x836C6310;  // int, client_t*  call only
constexpr uint32_t kClientSize = 428928;
constexpr uint32_t kClientState = 0, kClientRemoteType = 0x28, kClientReliableSequence = 134756,
                   kClientReliableAcknowledge = 134760, kClientGentity = 136220, kClientLastPacketTime = 136340,
                   kClientPing = 136360, kClientScriptId = 217830, kClientIsTestClient = 217836;
constexpr uint32_t kGentityClient = 344;  // gentity_s::client (gclient_s*); s.number at +0
constexpr uint32_t kPsDeltaAngles = 96, kPsViewAngles = 344, kPsOffHand = 868, kPsWeapon = 880;
constexpr uint32_t kNaBot = 0, kNsInvalid = 6;   // netadrtype_t NA_BOT, netsrc_t NS_INVALID_NETSRC
constexpr uint32_t kAssetScriptFile = 0x25;      // XAssetType ASSET_TYPE_SCRIPTFILE
constexpr uint32_t kTokenAddTestClient = 0xEE;   // retail registers it with an empty implementation
constexpr int kMaxClients = 18;
constexpr uint16_t kEntityNone = 2047;

uint32_t Load32(uint8_t* base, uint32_t a) { return rex::memory::load_and_swap<uint32_t>(base + a); }
float LoadF(uint8_t* base, uint32_t a) { return rex::memory::load_and_swap<float>(base + a); }
template <typename T>
void Store(uint8_t* base, uint32_t a, T v) { rex::memory::store_and_swap<T>(base + a, v); }
const char* GuestStr(uint8_t* base, uint32_t a) { return a ? reinterpret_cast<const char*>(base + a) : ""; }

// Guest calls from a hook, as mw2mp_gsc.cpp: scratch memory below the caller's stack pointer, the callee's frame below.
struct Guest {
  PPCContext& parent;
  uint8_t* base;
  uint32_t top;
  Guest(PPCContext& ctx, uint8_t* b) : parent(ctx), base(b), top(ctx.r1.u32 - 0x100) {}
  uint32_t Alloc(uint32_t n) {
    top = (top - n) & ~15u;
    std::memset(base + top, 0, n);
    return top;
  }
  uint32_t Str(const char* s) {
    const uint32_t n = uint32_t(std::strlen(s)) + 1, a = Alloc(n);
    std::memcpy(base + a, s, n);
    return a;
  }
  struct Result {
    uint64_t r3;
    double f1;
  };
  Result Call(PPCFunc* fn, uint64_t r3 = 0, uint64_t r4 = 0, uint64_t r5 = 0, uint64_t r6 = 0) {
    rex::CallFrame frame(parent);
    frame.ctx.r1.u32 = top - 0x80;
    frame.ctx.r3.u64 = r3;
    frame.ctx.r4.u64 = r4;
    frame.ctx.r5.u64 = r5;
    frame.ctx.r6.u64 = r6;
    fn(frame.ctx, base);
    return {frame.ctx.r3.u64, frame.ctx.f1.f64};
  }
  uint32_t Call32(PPCFunc* fn, uint64_t r3 = 0, uint64_t r4 = 0, uint64_t r5 = 0, uint64_t r6 = 0) {
    return uint32_t(Call(fn, r3, r4, r5, r6).r3);
  }
  // Scr_ErrorInternal longjmps out of the script call (setjmp_locals.py keeps the generated code's frames sound).
  [[noreturn]] void Error() {
    Call(Scr_ErrorInternal);
    __builtin_unreachable();
  }
  uint32_t NumParam() { return Call32(Scr_GetNumParam); }
  const char* String(uint32_t i) { return GuestStr(base, Call32(Scr_GetString, i)); }
  int32_t Int(uint32_t i) { return int32_t(Call32(Scr_GetInt, i)); }
  float Float(uint32_t i) { return float(Call(Scr_GetFloat, i).f1); }
};

// --- Mod files -----------------------------------------------------------------------------------------------------

// sdmc:/switch/mw3mp/mods/<mw2mp_mod>/ (or the installed game's folder), empty when no mod is set or found.
const std::filesystem::path& ModDir() {
  static const std::filesystem::path dir = [] {
    const std::string& name = REXCVAR_GET(mw2mp_mod);
    if (name.empty() || name.find_first_of("/\\:") != std::string::npos || name == "." || name == "..") {
      if (!name.empty()) REXLOG_ERROR("[gsc] mw2mp_mod \"{}\": not a folder name", name);
      return std::filesystem::path();
    }
    std::error_code ec;
    auto root = rex::filesystem::GetExecutableFolder();
    if (!mw2mp::IsInstalledProgram() && !std::filesystem::is_directory(root / "game", ec)) root = "/switch/mw3mp";
    auto path = root / "mods" / name;
    if (!std::filesystem::is_directory(path, ec)) {
      REXLOG_WARN("[gsc] mod \"{}\": no folder {} (no script mod)", name, path.string());
      return std::filesystem::path();
    }
    REXLOG_INFO("[gsc] mod \"{}\" ({})", name, path.string());
    return path;
  }();
  return dir;
}

// A ScriptFile for each override read since the scripts were last freed (by name); 0 = no override of that name.
// The VM's own lookup (Scr_GetFunctionHandle, 0x822B1920) only takes code inside the game's script memory ("Could not
// find label in script" otherwise: test 6, a ScriptFile in the system heap), so the data goes to PMem's script source
// as CoD Xe does: one arena (test 7: one PMem allocation per script ran out at the ninth, "Out of memory 7"), which
// the game frees with its scripts (G_ShutdownGame(freeScripts) below). Sized to the loaded set at its largest, 176.5 KB
// (Bot Warfare without its chat and waypoint editor, the gametypes it reads, the largest gametype and the largest
// map's waypoints, tools/mw3/gsc/build_bot_warfare.py), plus a margin.
std::map<std::string, uint32_t> g_scripts;
constexpr uint32_t kArenaSize = 184 * 1024;
uint32_t g_arena = 0, g_arena_used = 0;
constexpr uint32_t kPmemSourceScript = 3;
// PMem's stack: CoD Xe passes 2 on the console and 0 under Xenia ("0 crashes on hardware, 2 crashes on Xenia"); this
// runtime is Xenia's kernel.
constexpr uint32_t kPmemType = 0;

// Bot Warfare's waypoints: scripts/mp/bots_waypoints is the current map's file, mods/<mod>/waypoints/<map>.gscbin,
// so only that map's waypoint script is loaded (the 16 together are about half the mod); without one, the mod's own
// scripts/mp/bots_waypoints.gscbin (no waypoints).
std::filesystem::path OverridePath(const std::filesystem::path& dir, const char* name) {
  if (!std::strcmp(name, "scripts/mp/bots_waypoints")) {
    const std::string map = mw2mp::gfx_preset::MapName();
    std::error_code ec;
    const auto per_map = dir / "waypoints" / (map + ".gscbin");
    if (!map.empty() && std::filesystem::exists(per_map, ec)) return per_map;
  }
  return dir / (std::string(name) + ".gscbin");
}

uint32_t LoadOverride(PPCContext& ctx, uint8_t* base, const char* name) {
  const auto& dir = ModDir();
  if (dir.empty() || !*name || std::strstr(name, "..") || std::strchr(name, ':')) return 0;
  if (auto it = g_scripts.find(name); it != g_scripts.end()) return it->second;
  uint32_t asset = 0;
  const std::string path = OverridePath(dir, name).string();
  if (FILE* f = std::fopen(path.c_str(), "rb")) {
    std::fseek(f, 0, SEEK_END);
    const long size = std::ftell(f);
    std::fseek(f, 0, SEEK_SET);
    uint8_t header[16] = {};
    const auto le = [&](int at) {
      return uint32_t(header[at]) | uint32_t(header[at + 1]) << 8 | uint32_t(header[at + 2]) << 16 |
             uint32_t(header[at + 3]) << 24;
    };
    if (size >= 16 && std::fread(header, 1, 16, f) == 16 && !std::memcmp(header, "GSC\0", 4) &&
        le(4) <= uint32_t(size - 16) && le(12) == uint32_t(size - 16) - le(4)) {
      const uint32_t clen = le(4), len = le(8), blen = le(12), nlen = uint32_t(std::strlen(name)) + 1;
      if (!g_arena) {
        Guest g(ctx, base);
        g_arena = g.Call32(PMem_AllocFromSource_NoDebug, kArenaSize, 4, kPmemType, kPmemSourceScript);
        g_arena_used = 0;
        if (!g_arena) REXLOG_ERROR("[gsc] no script memory for the mod's {} KB", kArenaSize / 1024);
      }
      const uint32_t need = 24 + ((nlen + 3) & ~3u) + ((clen + 3) & ~3u) + blen + 16;
      uint32_t block = 0;
      if (g_arena && need <= kArenaSize - g_arena_used) {
        block = g_arena + g_arena_used;
        g_arena_used = (g_arena_used + need + 15) & ~15u;
      } else if (g_arena) {
        REXLOG_ERROR("[gsc] {}: the mod's script memory is full ({} of {} KB used, {} more needed)", name,
                     g_arena_used / 1024, kArenaSize / 1024, need);
      }
      if (block) {
        const uint32_t pname = block + 24, pbuf = pname + ((nlen + 3) & ~3u), pcode = pbuf + ((clen + 3) & ~3u);
        std::memcpy(base + pname, name, nlen);
        if (std::fread(base + pbuf, 1, clen, f) == clen && std::fread(base + pcode, 1, blen, f) == blen) {
          Store<uint32_t>(base, block + 0, pname);
          Store<uint32_t>(base, block + 4, clen);
          Store<uint32_t>(base, block + 8, len);
          Store<uint32_t>(base, block + 12, blen);
          Store<uint32_t>(base, block + 16, pbuf);
          Store<uint32_t>(base, block + 20, pcode);
          asset = block;
          REXLOG_INFO("[gsc] {} from the mod ({} bytes of bytecode)", name, blen);
        }
      }
    } else {
      REXLOG_ERROR("[gsc] {}: not a gsc-tool .gscbin", path);
    }
    std::fclose(f);
  }
  g_scripts.emplace(name, asset);
  return asset;
}

// --- Bots ----------------------------------------------------------------------------------------------------------

struct BotInput {
  bool active = false;
  uint32_t buttons = 0;
  uint32_t weapon = 0;  // Weapon (4 bytes): the scripted selection, 0 = the playerState's
  bool has_move = false;
  int8_t forward = 0, right = 0;
  bool has_angles = false;
  float angles[3] = {};
  bool has_remote_angles = false;
  int8_t remote_angles[2] = {};
  uint16_t melee_ent = kEntityNone;
  uint8_t melee_dist = 0;
};
BotInput g_bots[kMaxClients];
uint32_t g_bot_port = 0;

void ResetBots() {
  for (auto& b : g_bots) b = BotInput{};
}

int8_t ClampMove(int v) { return int8_t(v < -127 ? -127 : v > 127 ? 127 : v); }

// sv_maxclients, bounded by the allocated client array and 18.
int MaxClients(Guest& g) {
  static uint32_t dvar = 0;
  if (!dvar) dvar = g.Call32(Dvar_FindMalleableVar, g.Str("sv_maxclients"));
  const int allocated = int(Load32(g.base, kSvsNumClients));
  const int wanted = dvar ? int(Load32(g.base, dvar + 8)) : 0;  // dvar_t current (+8)
  int n = wanted < allocated ? wanted : allocated;
  return n < 0 ? 0 : n > kMaxClients ? kMaxClients : n;
}

uint32_t PlayerState(uint8_t* base, int num) { return Load32(base, kLevel) + uint32_t(num) * kGClientSize; }

// The bot a method was called on: entref in r3 (entnum high half, classnum low half).
BotInput* BotOf(Guest& g, uint32_t params) {
  const uint32_t entref = g.parent.r3.u32;
  const uint32_t entnum = entref >> 16, classnum = entref & 0xFFFF;
  if (classnum != 0 || entnum >= uint32_t(kMaxClients) ||
      !Load32(g.base, kGEntities + entnum * kGEntitySize + kGentityClient) || g.NumParam() != params) {
    g.Error();
  }
  return &g_bots[entnum];
}

struct BotAction {
  const char* name;
  uint32_t buttons;
};
constexpr BotAction kBotActions[] = {
    {"gostand", 1u << 10},  {"gocrouch", 1u << 9},         {"goprone", 1u << 8},     {"fire", 1u << 0},
    {"attack", 1u << 0},    {"melee", 1u << 2},            {"frag", 1u << 14},       {"smoke", 1u << 15},
    {"reload", 1u << 4},    {"sprint", 1u << 1},           {"leanleft", 1u << 6},    {"leanright", 1u << 7},
    {"ads", 0x80800},       {"speed_throw", 0x80800},      {"holdbreath", 1u << 13}, {"usereload", 1u << 5},
    {"activate", 1u << 3},  {"use", 1u << 3},              {"remote", 1u << 20},     {"crouch", 1u << 9},
    {"prone", 1u << 8},
};

// Each method: parameter 0 is the getviewmodel selector, its own arguments follow.
void BotActionMethod(Guest& g) {
  BotInput* b = BotOf(g, 2);
  const char* action = g.String(1);
  if (action[0] != '+' && action[0] != '-') g.Error();
  for (const auto& a : kBotActions) {
    if (!strcasecmp(action + 1, a.name)) {
      b->buttons = action[0] == '+' ? b->buttons | a.buttons : b->buttons & ~a.buttons;
      b->active = true;
      return;
    }
  }
  g.Error();
}

void BotStopMethod(Guest& g) {
  BotInput* b = BotOf(g, 1);
  const int num = int(b - g_bots);
  *b = BotInput{};
  b->active = true;
  const uint32_t ps = PlayerState(g.base, num);
  for (int i = 0; i < 3; ++i) b->angles[i] = LoadF(g.base, ps + kPsViewAngles + 4 * i);
  b->weapon = Load32(g.base, ps + kPsWeapon);
}

void BotMovementMethod(Guest& g) {
  BotInput* b = BotOf(g, 3);
  b->forward = ClampMove(g.Int(1));
  b->right = ClampMove(g.Int(2));
  b->active = b->has_move = true;
}

void BotMeleeParamsMethod(Guest& g) {
  BotInput* b = BotOf(g, 3);
  const int ent = g.Int(1);
  b->melee_ent = ent < 0 || ent > kEntityNone ? kEntityNone : uint16_t(ent);
  const int dist = int(g.Float(2));
  b->melee_dist = uint8_t(dist < 0 ? 0 : dist > 255 ? 255 : dist);
  b->active = true;
}

void BotRemoteAnglesMethod(Guest& g) {
  BotInput* b = BotOf(g, 3);
  b->remote_angles[0] = ClampMove(int(g.Float(1)));
  b->remote_angles[1] = ClampMove(int(g.Float(2)));
  b->active = b->has_remote_angles = true;
}

void BotAnglesMethod(Guest& g) {
  BotInput* b = BotOf(g, 4);
  for (int i = 0; i < 3; ++i) b->angles[i] = g.Float(uint32_t(i + 1));
  b->active = b->has_angles = true;
}

struct Method {
  const char* name;
  void (*fn)(Guest&);
};
constexpr Method kMethods[] = {
    {"botaction", BotActionMethod},         {"botstop", BotStopMethod},
    {"botmovement", BotMovementMethod},     {"botmeleeparams", BotMeleeParamsMethod},
    {"botremoteangles", BotRemoteAnglesMethod}, {"botangles", BotAnglesMethod},
};

// addtestclient([name]): a test client joined through SV_DirectConnect as NA_BOT (CoD Xe's AddTestClient).
void GScr_AddTestClient(PPCContext& ctx, uint8_t* base) {
  Guest g(ctx, base);
  const uint32_t params = g.NumParam();
  if (params > 1) g.Error();
  const uint32_t clients = Load32(base, kSvsClients);
  const int max = MaxClients(g);
  if (!clients || max <= 0) return;
  int num = 0;
  while (num < max && Load32(base, clients + uint32_t(num) * kClientSize + kClientState) != 0) ++num;
  if (num == max) return;
  char name[32] = {};
  if (params == 1) {
    int j = 0;
    for (const char* s = g.String(0); *s && j < int(sizeof(name)) - 1; ++s) {
      const uint8_t c = uint8_t(*s);
      if (c >= 0x20 && c != '\\' && c != '"' && c != ';') name[j++] = *s;
    }
    if (!j) return;
  } else {
    std::snprintf(name, sizeof(name), "Bot_%d", num);
  }
  const uint32_t port = g_bot_port++;
  const uint32_t xuid_high = g.Call32(G_IRand, 0, 0x7FFFFFFF), xuid_low = g.Call32(G_IRand, 0, 0x7FFFFFFF);
  char connect[512];
  std::snprintf(connect, sizeof(connect),
                "connect bot%u \"snaps\\20\\rate\\5000\\name\\%s\\natType\\1\\protocol\\%i\\checksum\\%i\\challenge\\0"
                "\\statver\\26 3648679816\\invited\\1\\xuid\\%08x%08x\\onlineStats\\0\\migrating\\0\\qport\\%u\"",
                port, name, int32_t(g.Call32(GetProtocolVersion)), int32_t(g.Call32(BG_NetDataChecksum)), xuid_high,
                xuid_low, port);
  // netadr_t by value in r3/r4 (as the game's own call at 0x822CDF10: ld r3; ld r4): type (NA_BOT), ip; port at +8,
  // localNetID at +12, distinct per bot (IW5 ignores the port when comparing non-IP addresses).
  const uint64_t adr_hi = uint64_t(kNaBot) << 32;
  const uint64_t adr_lo = uint64_t(port & 0xFFFF) << 48 | uint64_t(kNsInvalid + uint32_t(num) + 1);
  g.Call(SV_Cmd_TokenizeString, g.Str(connect));
  g.Call(SV_DirectConnect, adr_hi, adr_lo);
  g.Call(SV_Cmd_EndTokenizedString);
  const uint32_t cl = clients + uint32_t(num) * kClientSize;
  const uint32_t ent = Load32(base, cl + kClientGentity);
  if (Load32(base, cl + kClientState) == 0 || !ent) return;
  Store<uint16_t>(base, cl + kClientScriptId, 1023);
  Store<uint32_t>(base, cl + kClientIsTestClient, 1);
  Store<uint32_t>(base, ent + 0, uint32_t(num));  // s.number
  const uint32_t cmd = g.Alloc(44);               // usercmd_s, zeroed
  g.Call(SV_SendClientGameState, cl);
  g.Call(SV_ClientEnterWorld, cl, cmd);
  g_bots[num] = BotInput{};
  g.Call(Scr_AddEntityNum, uint32_t(num), 0);
}

uint32_t AddTestClientThunk() {
  static const uint32_t thunk =
      rex::system::kernel_state()->function_dispatcher()->AllocateThunk(GScr_AddTestClient, 0);
  return thunk;
}

}  // namespace

// Compiled scripts from the active mod first.
REX_HOOK_RAW(sub_821EEBF0) {
  if (ctx.r3.u32 == kAssetScriptFile) {
    if (const uint32_t asset = LoadOverride(ctx, base, GuestStr(base, ctx.r4.u32))) {
      ctx.r3.u64 = asset;
      return;
    }
  }
  __imp__sub_821EEBF0(ctx, base);
}

// "Custom ScriptFile must return 0 to be loaded properly" (CoD Xe).
REX_HOOK_RAW(sub_821EEEB0) {
  if (ctx.r3.u32 == kAssetScriptFile && LoadOverride(ctx, base, GuestStr(base, ctx.r4.u32))) {
    ctx.r3.u64 = 0;
    return;
  }
  __imp__sub_821EEEB0(ctx, base);
}

// Scr_GetFunction(null): the VM registers its builtins; addtestclient gets ours and the bot table starts clean.
REX_HOOK_RAW(sub_822660E8) {
  const uint32_t pname = ctx.r3.u32;
  __imp__sub_822660E8(ctx, base);
  if (!pname) {
    const uint64_t result = ctx.r3.u64;
    ResetBots();
    if (const uint32_t thunk = AddTestClientThunk()) {
      Guest g(ctx, base);
      g.Call(Scr_RegisterFunction, thunk, 0, kTokenAddTestClient);
    }
    ctx.r3.u64 = result;
  }
}

// getviewmodel("botaction", ...) and the other bot methods; any other call is the game's getviewmodel.
REX_HOOK_RAW(sub_82233538) {
  Guest g(ctx, base);
  if (g.NumParam() > 0) {
    const char* selector = g.String(0);
    for (const auto& m : kMethods) {
      if (!strcasecmp(selector, m.name)) {
        m.fn(g);
        return;
      }
    }
  }
  __imp__sub_82233538(ctx, base);
}

// A test client's input: what the bot methods set; humans and bots no script drives keep the stock path.
REX_HOOK_RAW(sub_822C7D60) {
  const uint32_t cl = ctx.r3.u32, cmd = ctx.r4.u32;
  const uint32_t clients = Load32(base, kSvsClients);
  if (!cl || !cmd || !clients || cl < clients) return __imp__sub_822C7D60(ctx, base);
  const int num = int((cl - clients) / kClientSize);
  if (num >= kMaxClients || Load32(base, cl + kClientRemoteType) != kNaBot) return __imp__sub_822C7D60(ctx, base);
  // Test clients send nothing back: acknowledge the reliable commands and count them as heard from.
  Store<uint32_t>(base, cl + kClientReliableAcknowledge, Load32(base, cl + kClientReliableSequence));
  Store<uint32_t>(base, cl + kClientLastPacketTime, Load32(base, cmd + 0));
  const BotInput& b = g_bots[num];
  if (!b.active) return __imp__sub_822C7D60(ctx, base);
  Guest g(ctx, base);
  const uint32_t ps = PlayerState(base, num);
  const uint32_t bot = g.Alloc(44);  // usercmd_s
  Store<uint32_t>(base, bot + 0, Load32(base, cmd + 0));  // serverTime
  Store<uint32_t>(base, bot + 4, b.buttons);
  if (b.has_angles) {
    for (int i = 0; i < 3; ++i) {
      const float delta = b.angles[i] - LoadF(base, ps + kPsDeltaAngles + 4 * i);
      Store<int32_t>(base, bot + 8 + 4 * i, int32_t(delta * (65536.0f / 360.0f)) & 0xFFFF);
    }
  }
  Store<uint32_t>(base, bot + 20, b.weapon ? b.weapon : Load32(base, ps + kPsWeapon));
  Store<uint32_t>(base, bot + 24, Load32(base, ps + kPsOffHand));
  if (b.has_move) {
    base[bot + 28] = uint8_t(b.forward);
    base[bot + 29] = uint8_t(b.right);
  }
  Store<uint16_t>(base, bot + 32, b.melee_ent);
  base[bot + 34] = b.melee_dist;
  if (b.has_remote_angles) {
    base[bot + 38] = uint8_t(b.remote_angles[0]);
    base[bot + 39] = uint8_t(b.remote_angles[1]);
  }
  g.Call(__imp__sub_822C7D60, cl, bot);
}

// Test clients have no ping samples: 0 instead of the stock 999, so they show full connection bars.
REX_HOOK_RAW(sub_822CE380) {
  __imp__sub_822CE380(ctx, base);
  const uint32_t clients = Load32(base, kSvsClients);
  const int allocated = int(Load32(base, kSvsNumClients));
  if (!clients) return;
  for (int i = 0; i < allocated && i < kMaxClients; ++i) {
    const uint32_t cl = clients + uint32_t(i) * kClientSize;
    if (Load32(base, cl + kClientRemoteType) == kNaBot) Store<uint32_t>(base, cl + kClientPing, 0);
  }
}

// The weapon a script switches a client to: bots ask for it in their input (the playerState lags behind).
REX_HOOK_RAW(sub_82272800) {
  const int num = ctx.r3.s32;
  if (num >= 0 && num < kMaxClients) g_bots[num].weapon = ctx.r4.u32;
  __imp__sub_82272800(ctx, base);
}

// The game frees its scripts' memory (freeScripts, not on a fast restart): the arena and the overrides go with it, and
// the next map reads them again (CoD Xe's ResetLoadedScripts).
REX_HOOK_RAW(sub_82244378) {
  const bool free_scripts = ctx.r3.u32 != 0;
  __imp__sub_82244378(ctx, base);
  if (free_scripts) {
    g_scripts.clear();
    g_arena = g_arena_used = 0;
  }
}
