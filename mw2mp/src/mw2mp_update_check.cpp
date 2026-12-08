// The new-version check and the NSP download (mw2mp_update_check.h).
//
// Light by design: one HTTPS request to GitHub's API as the program starts, on a thread at the lowest priority, then
// nothing. The notice is shown before the game starts (mw2mp_update_screen.cpp), never during play, and the download
// only runs there, when the player asks for it. Its own file with switch.h only: switch.h's typedefs collide with
// rex's headers.

#include "mw2mp_update_check.h"

#include "mw2mp_https.h"

#if defined(__SWITCH__)
#include <switch.h>

#include <sys/stat.h>

#include <cctype>
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <fstream>
#include <mutex>
#include <vector>
#endif

extern "C" void RexSwitchPerfSetThreadName(uint32_t handle, const char* name);

namespace mw2mp::update {

#if !defined(__SWITCH__)

void StartCheck() {}
bool WaitResult(int, Info*) { return false; }
uint32_t ButtonsPressed() { return 0; }
bool ShouldShow(const std::string&) { return false; }
void MarkShown(const std::string&, bool) {}
void StartDownload(const Info&) {}
Progress DownloadProgress() { return {}; }

#else

namespace {

constexpr const char* kApiHost = "api.github.com";
constexpr const char* kLatestPath = "/repos/dxmxlxtxxn/mw3nx/releases/latest";
constexpr const char* kFolder = "/mw3nx";  // sdmc:/mw3nx/ (newlib's default device is the SD card)
constexpr const char* kNoticeFile = "/mw3nx/update_notice.txt";
constexpr int64_t kNoticeQuietSeconds = 6 * 60 * 60;

std::mutex g_mutex;
std::condition_variable g_cv;
bool g_started = false;
bool g_ended = false;
Info g_info;
Thread g_check_thread;

Progress g_progress;
Thread g_download_thread;
Info g_download_info;

// "v0.2.1" or "0.2.1-test" -> {0, 2, 1}.
std::vector<int> Numbers(const std::string& version) {
  std::vector<int> n;
  size_t i = 0;
  while (i < version.size() && !isdigit(static_cast<unsigned char>(version[i]))) ++i;
  while (i < version.size() && n.size() < 4) {
    if (!isdigit(static_cast<unsigned char>(version[i]))) break;
    n.push_back(std::atoi(version.c_str() + i));
    while (i < version.size() && isdigit(static_cast<unsigned char>(version[i]))) ++i;
    if (i < version.size() && version[i] == '.') ++i;
    else break;
  }
  return n;
}

bool Newer(const std::string& latest, const std::string& current) {
  auto a = Numbers(latest), b = Numbers(current);
  if (a.empty() || b.empty()) return false;
  a.resize(4, 0);
  b.resize(4, 0);
  return a > b;
}

// A string field of GitHub's JSON, from `from` on: "name":"value". Enough for the API's flat values.
std::string JsonString(const std::string& json, const char* name, size_t from = 0, size_t* at = nullptr) {
  const std::string key = std::string("\"") + name + "\":";
  size_t k = json.find(key, from);
  if (k == std::string::npos) return {};
  size_t v = k + key.size();
  while (v < json.size() && json[v] == ' ') ++v;
  if (v >= json.size() || json[v] != '"') return {};
  std::string out;
  for (++v; v < json.size() && json[v] != '"'; ++v) {
    if (json[v] == '\\' && v + 1 < json.size()) ++v;
    out += json[v];
  }
  if (at) *at = v;
  return out;
}

void Check(void*) {
  RexSwitchPerfSetThreadName(threadGetCurHandle(), "update check");
  Info info;
  char text[0x10] = {};
  if (R_SUCCEEDED(appletGetDisplayVersion(text)) && text[0]) {
    info.current.assign(text, strnlen(text, sizeof(text)));
  }
  https::Reply reply;
  if (info.current.empty()) {
    // An NRO has no display version: nothing to compare.
  } else if (!https::Request(kApiHost, "GET", kLatestPath, "Accept: application/vnd.github+json\r\n", {}, &reply,
                             512 * 1024)) {
    std::fprintf(stderr, "[update] %s\n", reply.error.c_str());
  } else if (reply.status == 200) {
    const std::string tag = JsonString(reply.body, "tag_name");
    info.latest = tag.size() > 1 && (tag[0] == 'v' || tag[0] == 'V') ? tag.substr(1) : tag;
    info.page_url = JsonString(reply.body, "html_url");
    // The assets: the first browser_download_url ending in .nsp.
    size_t at = 0;
    for (std::string url; !(url = JsonString(reply.body, "browser_download_url", at, &at)).empty();) {
      if (url.size() > 4 && url.compare(url.size() - 4, 4, ".nsp") == 0) {
        info.nsp_url = url;
        info.nsp_name = url.substr(url.rfind('/') + 1);
        break;
      }
    }
    info.newer = Newer(info.latest, info.current);
  }
  {
    std::lock_guard<std::mutex> lock(g_mutex);
    g_info = info;
    g_ended = true;
  }
  g_cv.notify_all();
}

void Download(void*) {
  RexSwitchPerfSetThreadName(threadGetCurHandle(), "update download");
  const Info info = g_download_info;
  mkdir(kFolder, 0777);
  const std::string final_path = std::string(kFolder) + "/" + info.nsp_name;
  const std::string part_path = final_path + ".part";
  FILE* f = std::fopen(part_path.c_str(), "wb");
  std::string error;
  if (!f) {
    error = "cannot write to the SD card";
  } else {
    std::vector<char> buffer;
    buffer.reserve(1 << 20);
    std::setvbuf(f, nullptr, _IOFBF, 1 << 20);
    std::string url = info.nsp_url;
    bool ok = false;
    for (int hop = 0; hop < 6 && error.empty(); ++hop) {
      std::string host, path;
      if (!https::SplitUrl(url, &host, &path)) {
        error = "bad download address";
        break;
      }
      https::Reply reply;
      bool write_failed = false;
      const bool answered = https::Request(
          host, "GET", path, "Accept: application/octet-stream\r\n", {}, &reply, 0,
          [&](const char* data, size_t size) {
            if (reply.status >= 300 && reply.status < 400) return true;  // a redirect's body: skipped
            if (std::fwrite(data, 1, size, f) != size) {
              write_failed = true;
              return false;
            }
            std::lock_guard<std::mutex> lock(g_mutex);
            if (!g_progress.total) g_progress.total = reply.length;
            g_progress.done += size;
            return true;
          },
          20);
      if (!answered) {
        error = reply.error;
      } else if (reply.status >= 300 && reply.status < 400 && !reply.location.empty()) {
        url = reply.location;
        continue;
      } else if (reply.status != 200) {
        error = "the server answered " + std::to_string(reply.status);
      } else if (write_failed) {
        error = "the SD card is full or not writable";
      } else {
        std::lock_guard<std::mutex> lock(g_mutex);
        ok = reply.length == 0 || g_progress.done == reply.length;
        if (!ok) error = "the download was cut off";
      }
      break;
    }
    std::fclose(f);
    if (ok && error.empty()) {
      std::remove(final_path.c_str());
      if (std::rename(part_path.c_str(), final_path.c_str()) != 0) {
        error = "cannot rename the downloaded file";
      }
    }
    if (!error.empty()) {
      std::remove(part_path.c_str());
    }
  }
  std::lock_guard<std::mutex> lock(g_mutex);
  g_progress.path = "sdmc:" + final_path;
  g_progress.error = error;
  g_progress.state = error.empty() ? DownloadState::kDone : DownloadState::kFailed;
}

}  // namespace

void StartCheck() {
  std::lock_guard<std::mutex> lock(g_mutex);
  if (g_started) return;
  g_started = true;
  // 0x3F: the lowest priority. The request waits on the network; the TLS work is in the ssl system service.
  if (R_FAILED(threadCreate(&g_check_thread, Check, nullptr, nullptr, 0x10000, 0x3F, -2)) ||
      R_FAILED(threadStart(&g_check_thread))) {
    g_ended = true;
  }
}

bool WaitResult(int ms, Info* out) {
  std::unique_lock<std::mutex> lock(g_mutex);
  if (!g_started) return false;
  g_cv.wait_for(lock, std::chrono::milliseconds(ms), [] { return g_ended; });
  if (g_ended) *out = g_info;
  return g_ended;
}

bool ShouldShow(const std::string& version) {
  std::ifstream in(kNoticeFile);
  std::string seen, when;
  if (!(in >> seen >> when) || seen != version) return true;
  if (when == "never") return false;
  return int64_t(std::time(nullptr)) - std::atoll(when.c_str()) >= kNoticeQuietSeconds;
}

void MarkShown(const std::string& version, bool forever) {
  mkdir(kFolder, 0777);
  if (FILE* f = std::fopen(kNoticeFile, "w")) {
    if (forever) {
      std::fprintf(f, "%s never\n", version.c_str());
    } else {
      std::fprintf(f, "%s %lld\n", version.c_str(), static_cast<long long>(std::time(nullptr)));
    }
    std::fclose(f);
  }
}

void StartDownload(const Info& info) {
  std::lock_guard<std::mutex> lock(g_mutex);
  if (g_progress.state == DownloadState::kRunning) return;
  g_progress = Progress{};
  g_progress.state = DownloadState::kRunning;
  g_progress.total = info.nsp_size;
  g_download_info = info;
  // Before the game starts: a normal priority is fine, nothing else is running.
  if (R_FAILED(threadCreate(&g_download_thread, Download, nullptr, nullptr, 0x10000, 0x2C, -2)) ||
      R_FAILED(threadStart(&g_download_thread))) {
    g_progress.state = DownloadState::kFailed;
    g_progress.error = "no thread for the download";
  }
}

uint32_t ButtonsPressed() {
  static bool ready = false;
  static PadState pad{};
  if (!ready) {
    ready = true;
    hidInitialize();
    // The game's input driver configures this later too; until then no controller reports anything.
    padConfigureInput(8, HidNpadStyleSet_NpadStandard);
    padInitializeAny(&pad);
  }
  padUpdate(&pad);
  const u64 down = padGetButtonsDown(&pad);
  uint32_t out = 0;
  if (down & HidNpadButton_A) out |= kButtonA;
  if (down & HidNpadButton_B) out |= kButtonB;
  if (down & HidNpadButton_X) out |= kButtonX;
  return out;
}

Progress DownloadProgress() {
  std::lock_guard<std::mutex> lock(g_mutex);
  return g_progress;
}

#endif

}  // namespace mw2mp::update
