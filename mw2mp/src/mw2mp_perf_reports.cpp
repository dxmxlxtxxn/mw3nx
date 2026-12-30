// Anonymous performance reports, opt in: the player says yes in the installer (perf_reports.txt) or in the toml
// (mw3nx_perf_reports). What is sent and when is in PRIVACY.md; keep the two in step.
//
// Built to cost the game nothing:
//   - Nothing is added to the game's threads. The frame counter and the long-frame counter already exist
//     (switch_perf.cpp); one thread at the lowest priority there is (0x3F) reads them once a second.
//   - Nothing goes to the network while a level is played. A report is sent when the level changes (a loading screen)
//     and, for the last run's leftovers, a while after start. One try, a few seconds at most; a failure is dropped.
//   - TLS is the console's own ssl service: the handshake runs in that system process, not in the game.
//   - The SD card sees one line of a few hundred bytes every 5 minutes (a checkpoint, so a level the player leaves by
//     closing the game is not lost) and one when a level ends. The rex log writes more than that.
//   - Anything that fails turns the reporter off for the rest of the run, quietly.
//
// Its own file with switch.h only: switch.h's typedefs collide with rex's headers.

#include "mw2mp_perf_reports.h"
#include "mw2mp_https.h"

#if defined(__SWITCH__)
#include <switch.h>

#include <arpa/inet.h>
#include <netdb.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>

#include <algorithm>
#include <cerrno>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <iterator>
#include <atomic>
#include <fstream>
#include <mutex>
#include <sstream>
#include <vector>

#include <zlib.h>
#endif

extern "C" const char* RexSwitchLogDir(void);

namespace mw2mp::gfx_preset {
std::string MapName();
}

#if defined(__SWITCH__)
extern "C" {
uint64_t RexSwitchPerfFrames(void);
uint32_t RexSwitchPerfHitches(void);
uint32_t RexSwitchPerfResolutionGet(void);
uint64_t RexSwitchPerfFenceWaitTicks(void);
size_t RexSwitchPerfThreadTicks(u32* handles, char (*names)[32], u64* ticks, size_t max);
void RexSwitchPerfSetThreadName(u32 handle, const char* name);
}
#endif

namespace mw2mp::perf_reports {

std::string CleanName(const std::string& name, size_t max) {
  std::string out;
  for (const char c : name) {
    if (out.size() >= max || c == '(') {
      break;  // XThread names end in "(F80000xx)": the handle, not useful in a report
    }
    if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_') {
      out += c;
    }
  }
  return out.empty() ? "unnamed" : out;
}

bool InstallerSaidYes(const std::string& folder) {
  std::ifstream in(folder + "/perf_reports.txt");
  std::string word;
  return in >> word && (word == "yes" || word == "y");
}

#if !defined(__SWITCH__)

void Start(bool, void (*)(const char*)) {}
void Event(const char*) {}
bool On() {
  return false;
}
void ListWritten(const std::string&, const std::string&, size_t) {}

#else

namespace {

// The Google Form the reports go to: one paragraph field ("report"), its answers in the maintainer's sheet.
constexpr const char* kHost = "docs.google.com";
constexpr const char* kPath = "/forms/d/e/1FAIpQLSdVUYm2wnOELGjs-NCyJB3aJx_S5Bwo5fu0kLuEcmU5PPA9TA/formResponse";
constexpr const char* kField = "entry.1655086875";
// Not a secret (it is in a public repository): it only lets the sheet drop lines nobody's game wrote.
constexpr const char* kSalt = "mw3nx perf report|1";

#if defined(MW3_CAMPAIGN)
constexpr const char* kGame = "sp";
#else
constexpr const char* kGame = "mp";
#endif

constexpr int kBootDelaySeconds = 45;       // the logos and the first menu go first
constexpr int kCheckpointSeconds = 300;     // the level so far, on the SD card
constexpr int kSegmentMaxSeconds = 1200;    // a long stay on one level is cut in 20 minute reports
constexpr int kMinSegmentSeconds = 60;      // shorter levels say nothing useful
constexpr int kMaxPending = 30;             // lines kept for later; older ones go
constexpr size_t kMaxLine = 60000;          // a pipeline list's part; a sheet cell holds 50,000 characters of text
constexpr size_t kListPart = 40000;         // base64 characters per ev=plist line
constexpr int kNetTimeoutSeconds = 6;
constexpr int kFpsBuckets = 128;
constexpr size_t kMaxThreads = 160;         // switch_perf.cpp's thread table
constexpr int kTopThreads = 3;              // the busiest threads named in a report, besides the ring

void (*g_log)(const char*) = nullptr;
std::atomic<bool> g_on{false};
std::atomic<bool> g_send_now{false};  // an event waits: send it without waiting for a level change
std::atomic<int> g_events{0};
constexpr int kMaxEvents = 4;  // event lines per run
std::mutex g_files;            // perf_pending.txt: the reporter's thread and Event's callers
Thread g_thread;
uint32_t g_session = 0;  // random per start: groups one run's lines, nothing more
unsigned g_segment_index = 0;

void Log(const char* fmt, ...) __attribute__((format(printf, 1, 2)));
void Log(const char* fmt, ...) {
  if (!g_log) {
    return;
  }
  char text[256];
  va_list args;
  va_start(args, fmt);
  std::vsnprintf(text, sizeof(text), fmt, args);
  va_end(args);
  g_log(text);
}

std::string Dir() {
  return RexSwitchLogDir();
}
std::string ListsSentPath() {
  return Dir() + "perf_lists_sent.txt";
}
std::string PendingPath() {
  return Dir() + "perf_pending.txt";
}
std::string CurrentPath() {
  return Dir() + "perf_current.txt";
}

// A thread's name for a report: letters and digits, 8 at most ("Main XThread (F8..." -> "MainXThr").
std::string ShortName(const char* name) {
  std::string out;
  for (const char* c = name; *c && out.size() < 8; ++c) {
    if ((*c >= 'a' && *c <= 'z') || (*c >= 'A' && *c <= 'Z') || (*c >= '0' && *c <= '9')) {
      out += *c;
    }
  }
  return out.empty() ? "unnamed" : out;
}

// CPU time per thread (system ticks), from the counter the kernel keeps for every thread (InfoType_ThreadTickCount,
// read by switch_perf.cpp's table). One svcGetInfo per thread once a second, on this lowest-priority thread.
struct ThreadClock {
  u32 handles[kMaxThreads] = {};
  char names[kMaxThreads][32] = {};
  u64 ticks[kMaxThreads] = {};
  size_t count = 0;

  // Each thread's ticks since the last call, by name, added to `use`. A thread seen for the first time adds nothing.
  template <typename Add>
  void Step(ThreadClock& now, Add&& add) {
    now.count = RexSwitchPerfThreadTicks(now.handles, now.names, now.ticks, kMaxThreads);
    for (size_t i = 0; i < now.count; ++i) {
      for (size_t j = 0; j < count; ++j) {
        if (handles[j] == now.handles[i]) {
          if (now.ticks[i] > ticks[j]) {
            add(now.names[i], now.ticks[i] - ticks[j]);
          }
          break;
        }
      }
    }
    std::memcpy(handles, now.handles, sizeof(handles));
    std::memcpy(names, now.names, sizeof(names));
    std::memcpy(ticks, now.ticks, sizeof(ticks));
    count = now.count;
  }
};
ThreadClock g_clock, g_clock_now;  // the reporter's thread only

template <typename Add>
void StepClock(Add&& add) {
  g_clock.Step(g_clock_now, add);
}

// The SoC's temperature (ts service, sessions on 10.0.0+), as switch_perf.cpp reads it: the system lowers clocks
// near 70 degrees, so a slow level can be told apart from a hot console. 0 when unknown.
float SocTemperature() {
  static bool started = false, has = false;
  static TsSession soc{};
  if (!started) {
    started = true;
    has = hosversionAtLeast(10, 0, 0) && R_SUCCEEDED(tsInitialize()) &&
          R_SUCCEEDED(tsOpenSession(&soc, TsDeviceCode_LocationExternal));
  }
  float degrees = 0.0f;
  if (!has || R_FAILED(tsSessionGetTemperature(&soc, &degrees))) {
    return 0.0f;
  }
  return degrees;
}

struct Segment {
  std::string map;
  uint32_t seconds = 0;  // seconds with frames (loading screens and the HOME menu left out)
  uint64_t frames = 0;
  uint32_t hitches = 0;  // frames over 45 ms
  uint32_t hist[kFpsBuckets] = {};
  uint64_t span = 0;  // system ticks of the counted seconds
  double temp_sum = 0.0;  // SoC temperature (degrees C) over the counted seconds that had one
  uint32_t temp_n = 0;
  float temp_max = 0.0f;
  uint64_t all = 0;   // CPU ticks of every thread in them
  uint64_t gpu_wait = 0;  // ticks inside waiting nvFenceWait calls in them (the GPU not done yet)
  std::vector<std::pair<std::string, uint64_t>> use;  // CPU ticks per thread name in them

  void AddCpu(const char* name, uint64_t t) {
    all += t;
    // The render thread by its full name ("GPU native recorder" shortens to the same 8 letters).
    const std::string n = std::strcmp(name, "GPU native ring") == 0 ? "ring" : ShortName(name);
    for (auto& u : use) {
      if (u.first == n) {
        u.second += t;
        return;
      }
    }
    use.emplace_back(n, t);
  }
  // ";ring=..;tot=..;t1=name:..;t2=..;t3=..": % of one core for the render thread and the busiest others, tot for
  // all threads together (400 = the 4 cores).
  std::string CpuFields() const {
    if (!span) {
      return {};
    }
    auto pct = [&](uint64_t t) { return int(double(t) * 100.0 / double(span) + 0.5); };
    uint64_t ring = 0;
    std::vector<std::pair<std::string, uint64_t>> others;
    for (const auto& u : use) {
      if (u.first == "ring") {
        ring = u.second;
      } else {
        others.push_back(u);
      }
    }
    std::sort(others.begin(), others.end(), [](const auto& a, const auto& b) { return a.second > b.second; });
    char text[200];
    int len = std::snprintf(text, sizeof(text), ";ring=%d;tot=%d;gpuw=%d", pct(ring), pct(all), pct(gpu_wait));
    if (temp_n) {
      len += std::snprintf(text + len, sizeof(text) - len, ";soc=%.0f;socmax=%.0f", temp_sum / temp_n,
                           double(temp_max));
    }
    for (int i = 0; i < kTopThreads && i < int(others.size()) && len < int(sizeof(text)); ++i) {
      len += std::snprintf(text + len, sizeof(text) - len, ";t%d=%s:%d", i + 1, others[i].first.c_str(),
                           pct(others[i].second));
    }
    return text;
  }

  void Add(double fps, uint32_t long_frames) {
    ++seconds;
    frames += uint64_t(fps + 0.5);
    hitches += long_frames;
    hist[std::min<int>(kFpsBuckets - 1, std::max(0, int(fps)))]++;
  }
  // The fps that this share of the seconds stayed under (0.01: the worst 1 %).
  int Low(double share) const {
    const uint32_t want = std::max<uint32_t>(1, uint32_t(seconds * share));
    uint32_t seen = 0;
    for (int i = 0; i < kFpsBuckets; ++i) {
      seen += hist[i];
      if (seen >= want) {
        return i;
      }
    }
    return 0;
  }
  uint32_t Under(int fps) const {
    uint32_t n = 0;
    for (int i = 0; i < fps && i < kFpsBuckets; ++i) {
      n += hist[i];
    }
    return n;
  }
};

// The console's clocks now (MHz), 0 when unknown.
void Clocks(uint32_t mhz[3]) {
  mhz[0] = mhz[1] = mhz[2] = 0;
  if (!hosversionAtLeast(8, 0, 0) || R_FAILED(clkrstInitialize())) {
    return;
  }
  const PcvModuleId modules[3] = {PcvModuleId_CpuBus, PcvModuleId_GPU, PcvModuleId_EMC};
  for (int i = 0; i < 3; ++i) {
    ClkrstSession s;
    if (R_SUCCEEDED(clkrstOpenSession(&s, modules[i], 3))) {
      u32 hz = 0;
      if (R_SUCCEEDED(clkrstGetClockRate(&s, &hz))) {
        mhz[i] = hz / 1000000;
      }
      clkrstCloseSession(&s);
    }
  }
  clkrstExit();
}

int Model() {
  static int model = -1;
  if (model < 0) {
    model = 0;
    SetSysProductModel m = SetSysProductModel_Invalid;
    if (R_SUCCEEDED(setsysInitialize())) {
      if (R_SUCCEEDED(setsysGetProductModel(&m))) {
        model = int(m);
      }
      setsysExit();
    }
  }
  return model;
}

const std::string& Version() {
  static std::string version;
  if (version.empty()) {
    char text[0x10] = {};
    version = R_SUCCEEDED(appletGetDisplayVersion(text)) && text[0] ? std::string(text, strnlen(text, sizeof(text)))
                                                                    : "nro";
  }
  return version;
}

uint32_t Fnv(const std::string& s) {
  uint32_t h = 2166136261u;
  for (unsigned char c : s) {
    h = (h ^ c) * 16777619u;
  }
  return h;
}

// One line: key=value pairs, ';' between them. The sheet splits them (the maintainer's side).
std::string Line(const Segment& seg, bool partial) {
  uint32_t mhz[3];
  Clocks(mhz);
  const uint32_t res = RexSwitchPerfResolutionGet();
  const bool docked = appletGetOperationMode() == AppletOperationMode_Console;
  char text[640];
  std::snprintf(text, sizeof(text),
                "v=%s;g=%s;map=%s;s=%u;avg=%.1f;p1=%d;p5=%d;p50=%d;u30=%u;u50=%u;h45=%u;dock=%d;model=%d;cpu=%u;"
                "gpu=%u;emc=%u;res=%ux%u;run=%08x;n=%u;part=%d",
                Version().c_str(), kGame, seg.map.c_str(), seg.seconds,
                seg.seconds ? double(seg.frames) / seg.seconds : 0.0, seg.Low(0.01), seg.Low(0.05), seg.Low(0.5),
                seg.Under(30), seg.Under(50), seg.hitches, docked ? 1 : 0, Model(), mhz[0], mhz[1], mhz[2],
                res >> 16, res & 0xFFFF, g_session, g_segment_index, partial ? 1 : 0);
  std::string line = text + seg.CpuFields();
  char sig[16];
  std::snprintf(sig, sizeof(sig), ";k=%08x", Fnv(kSalt + line));
  return line + sig;
}

std::vector<std::string> ReadLines(const std::string& path) {
  std::vector<std::string> lines;
  std::ifstream in(path);
  for (std::string l; std::getline(in, l);) {
    if (!l.empty() && l.size() < kMaxLine) {
      lines.push_back(l);
    }
  }
  return lines;
}

void WriteLines(const std::string& path, const std::vector<std::string>& lines) {
  if (lines.empty()) {
    std::remove(path.c_str());
    return;
  }
  if (FILE* f = std::fopen(path.c_str(), "w")) {
    for (const auto& l : lines) {
      std::fprintf(f, "%s\n", l.c_str());
    }
    std::fclose(f);
  }
}

void Queue(const std::string& line) {
  std::lock_guard<std::mutex> lock(g_files);
  auto lines = ReadLines(PendingPath());
  lines.push_back(line);
  if (lines.size() > size_t(kMaxPending)) {
    lines.erase(lines.begin(), lines.end() - kMaxPending);
  }
  WriteLines(PendingPath(), lines);
}

std::string UrlEncode(const std::string& s) {
  std::string out;
  char hex[4];
  for (unsigned char c : s) {
    if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' || c == '_' ||
        c == '.' || c == '~') {
      out += char(c);
    } else {
      std::snprintf(hex, sizeof(hex), "%%%02X", c);
      out += hex;
    }
  }
  return out;
}

// One HTTPS POST to the form. True when the server answered 2xx or 3xx.
bool Post(const std::string& line) {
  mw2mp::https::Reply reply;
  const std::string body = std::string(kField) + "=" + UrlEncode(line);
  if (!mw2mp::https::Request(kHost, "POST", kPath, "Content-Type: application/x-www-form-urlencoded\r\n", body,
                             &reply, 256)) {
    Log("[perf-reports] %s", reply.error.c_str());
    return false;
  }
  if (reply.status < 200 || reply.status >= 400) {
    Log("[perf-reports] the form answered %d", reply.status);
    return false;
  }
  return true;
}

// Sends what waits, oldest first; stops at the first failure (the rest waits for the next level change).
void SendPending() {
  std::unique_lock<std::mutex> lock(g_files);
  auto lines = ReadLines(PendingPath());
  lock.unlock();
  if (lines.empty()) {
    return;
  }
  size_t sent = 0;
  while (sent < lines.size() && sent < 10 && Post(lines[sent])) {
    ++sent;
  }
  // Lines an event added meanwhile stay: drop only the sent ones from what is in the file now.
  lock.lock();
  auto now = ReadLines(PendingPath());
  for (size_t i = 0; i < sent; ++i) {
    auto it = std::find(now.begin(), now.end(), lines[i]);
    if (it != now.end()) {
      now.erase(it);
    }
  }
  WriteLines(PendingPath(), now);
  lines = now;
  lock.unlock();
  Log("[perf-reports] %zu report(s) sent, %zu waiting", sent, lines.size());
}

// --- Pipeline lists (ev=plist) -------------------------------------------------------------------------------------

struct ListJob {
  std::string map, path;
  size_t records = 0;
};
std::mutex g_lists_lock;
std::vector<ListJob> g_lists;  // written lists waiting for the reporter's thread

// base64url without padding: nothing in it needs escaping in the form's body.
std::string Base64Url(const uint8_t* data, size_t size) {
  static const char kTable[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";
  std::string out;
  out.reserve((size + 2) / 3 * 4);
  size_t i = 0;
  for (; i + 2 < size; i += 3) {
    const uint32_t v = (uint32_t(data[i]) << 16) | (uint32_t(data[i + 1]) << 8) | data[i + 2];
    out += kTable[v >> 18];
    out += kTable[(v >> 12) & 63];
    out += kTable[(v >> 6) & 63];
    out += kTable[v & 63];
  }
  if (i < size) {
    const uint32_t v = (uint32_t(data[i]) << 16) | (i + 1 < size ? uint32_t(data[i + 1]) << 8 : 0);
    out += kTable[v >> 18];
    out += kTable[(v >> 12) & 63];
    if (i + 1 < size) {
      out += kTable[(v >> 6) & 63];
    }
  }
  return out;
}

// How many records of each level's list were sent already (perf_lists_sent.txt: "map count" lines).
size_t SentRecords(const std::string& map) {
  for (const auto& l : ReadLines(ListsSentPath())) {
    const size_t space = l.find(' ');
    if (space != std::string::npos && l.compare(0, space, map) == 0) {
      return size_t(std::strtoul(l.c_str() + space + 1, nullptr, 10));
    }
  }
  return 0;
}

void SetSentRecords(const std::string& map, size_t records) {
  auto lines = ReadLines(ListsSentPath());
  std::erase_if(lines, [&](const std::string& l) { return l.compare(0, map.size() + 1, map + " ") == 0; });
  lines.push_back(map + " " + std::to_string(records));
  WriteLines(ListsSentPath(), lines);
}

// The reporter's thread: a written list compressed (zlib), in base64url, split into lines of kListPart characters.
// Sent again only once it has grown by a tenth (and 20 records) since the last one sent.
void QueueList(const ListJob& job) {
  const size_t sent = SentRecords(job.map);
  if (job.records < 20 || (sent && job.records < sent + std::max<size_t>(20, sent / 10))) {
    return;
  }
  std::ifstream in(job.path, std::ios::binary);
  std::vector<uint8_t> raw((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
  if (raw.size() < 16 || raw.size() > 8 * 1024 * 1024) {
    return;
  }
  uLongf packed_size = compressBound(uLong(raw.size()));
  std::vector<uint8_t> packed(packed_size);
  if (compress2(packed.data(), &packed_size, raw.data(), uLong(raw.size()), 9) != Z_OK) {
    return;
  }
  const std::string text = Base64Url(packed.data(), packed_size);
  const size_t parts = (text.size() + kListPart - 1) / kListPart;
  if (parts > 8) {
    Log("[perf-reports] pipeline list %s: too big to send (%zu characters)", job.map.c_str(), text.size());
    return;
  }
  uint32_t header[4] = {};
  std::memcpy(header, raw.data(), sizeof(header));
  for (size_t i = 0; i < parts; ++i) {
    char head[256];
    std::snprintf(head, sizeof(head), "v=%s;g=%s;map=%s;ev=plist;lv=%u;rs=%u;n=%u;bytes=%zu;part=%zu/%zu;run=%08x;data=",
                  Version().c_str(), kGame, job.map.c_str(), header[1], header[2], header[3], raw.size(), i + 1,
                  parts, g_session);
    std::string line = head + text.substr(i * kListPart, kListPart);
    char sig[16];
    std::snprintf(sig, sizeof(sig), ";k=%08x", Fnv(kSalt + line));
    Queue(line + sig);
  }
  SetSentRecords(job.map, job.records);
  Log("[perf-reports] pipeline list %s: %u records queued (%zu bytes packed, %zu line(s))", job.map.c_str(),
      header[3], size_t(packed_size), parts);
  g_send_now = true;
}

void QueueWrittenLists() {
  std::vector<ListJob> jobs;
  {
    std::lock_guard<std::mutex> lock(g_lists_lock);
    jobs.swap(g_lists);
  }
  for (const auto& job : jobs) {
    QueueList(job);
  }
}

void Close(Segment& seg) {
  if (!seg.map.empty() && seg.seconds >= uint32_t(kMinSegmentSeconds)) {
    Queue(Line(seg, false));
    ++g_segment_index;
  }
  std::remove(CurrentPath().c_str());
}

void Main(void*) {
  RexSwitchPerfSetThreadName(threadGetCurHandle(), "perf reports");
  const u64 freq = armGetSystemTickFreq();
  svcSleepThread(int64_t(kBootDelaySeconds) * 1000000000LL);

  // A checkpoint the last run left (the game was closed in a level): it is that level's report.
  {
    auto current = ReadLines(CurrentPath());
    if (!current.empty()) {
      Queue(current.back());
      std::remove(CurrentPath().c_str());
    }
  }
  bool want_send = true;

  Segment seg;
  uint64_t last_frames = RexSwitchPerfFrames();
  uint32_t last_hitches = RexSwitchPerfHitches();
  u64 last_tick = armGetSystemTick();
  uint64_t last_gpu_wait = RexSwitchPerfFenceWaitTicks();
  StepClock([](const char*, uint64_t) {});
  uint32_t checkpoint_at = kCheckpointSeconds;
  int quiet = 0;  // seconds since the last level change

  while (true) {
    svcSleepThread(1000000000LL);
    const u64 now = armGetSystemTick();
    const uint64_t frames = RexSwitchPerfFrames();
    const uint32_t hitches = RexSwitchPerfHitches();
    const double elapsed = double(now - last_tick) / double(freq);
    const double fps = elapsed > 0.0 ? double(frames - last_frames) / elapsed : 0.0;
    const uint32_t long_frames = hitches - last_hitches;
    const uint64_t gpu_wait = RexSwitchPerfFenceWaitTicks();
    const uint64_t gpu_wait_delta = gpu_wait - last_gpu_wait;
    last_gpu_wait = gpu_wait;
    last_tick = now;
    last_frames = frames;
    last_hitches = hitches;

    const std::string map = mw2mp::gfx_preset::MapName();
    if (map != seg.map) {
      Close(seg);
      seg = Segment{};
      seg.map = map;
      checkpoint_at = kCheckpointSeconds;
      want_send = true;
      quiet = 0;
    }
    // Under 5 fps is a loading screen or the HOME menu: not part of the level's numbers. Elapsed over 2 s: the
    // console slept.
    const bool counted = !map.empty() && fps >= 5.0 && elapsed < 2.0;
    if (counted) {
      seg.Add(fps, long_frames);
      seg.span += uint64_t(elapsed * double(freq));
      seg.gpu_wait += gpu_wait_delta;
      if (const float t = SocTemperature(); t > 0.0f) {
        seg.temp_sum += t;
        ++seg.temp_n;
        seg.temp_max = std::max(seg.temp_max, t);
      }
    }
    StepClock([&](const char* name, uint64_t t) {
      if (counted) {
        seg.AddCpu(name, t);
      }
    });
    if (seg.seconds >= uint32_t(kSegmentMaxSeconds)) {
      Close(seg);
      const std::string keep = seg.map;
      seg = Segment{};
      seg.map = keep;
      checkpoint_at = kCheckpointSeconds;
    } else if (seg.seconds >= checkpoint_at) {
      checkpoint_at += kCheckpointSeconds;
      WriteLines(CurrentPath(), {Line(seg, true)});
    }
    // Send in the first seconds after a level change (the loading screen) or from the menus, never later in a level.
    ++quiet;
    QueueWrittenLists();  // lists are written while a level loads: queued here, sent with the level's report
    if ((want_send && (quiet <= 10 || map.empty())) || g_send_now.exchange(false)) {
      want_send = false;
      SendPending();
    }
  }
}

}  // namespace

bool On() {
  return g_on.load();
}

void ListWritten(const std::string& map, const std::string& path, size_t records) {
  if (!g_on.load() || map.empty()) {
    return;
  }
  std::lock_guard<std::mutex> lock(g_lists_lock);
  g_lists.push_back(ListJob{map, path, records});
}

void Event(const char* fields) {
  if (!g_on.load() || g_events.fetch_add(1) >= kMaxEvents) {
    return;
  }
  char text[640];
  std::snprintf(text, sizeof(text), "v=%s;g=%s;map=%s;%s;model=%d;run=%08x", Version().c_str(), kGame,
                mw2mp::gfx_preset::MapName().c_str(), fields, Model(), g_session);
  std::string line = text;
  char sig[16];
  std::snprintf(sig, sizeof(sig), ";k=%08x", Fnv(kSalt + line));
  Queue(line + sig);
  Log("[perf-reports] event queued: %s", text);
  g_send_now = true;
}

void Start(bool on, void (*log)(const char* text)) {
  g_log = log;
  if (!on) {
    Log("[perf-reports] off (anonymous performance reports: see PRIVACY.md to turn them on)");
    return;
  }
  u64 r = 0;
  randomGet(&r, sizeof(r));
  g_session = uint32_t(r);
  // 0x3F: the lowest priority, so it only runs when no game thread wants the core. Small stack, any core.
  if (R_SUCCEEDED(threadCreate(&g_thread, Main, nullptr, nullptr, 0x8000, 0x3F, -2))) {
    g_on = true;
    threadStart(&g_thread);
    Log("[perf-reports] on: anonymous performance numbers once a level ends (PRIVACY.md)");
  }
}

#endif

}  // namespace mw2mp::perf_reports
