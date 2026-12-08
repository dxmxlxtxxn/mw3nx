// The new-version check (mw2mp_update_check.cpp) and the NSP download, for the notice before the game starts
// (mw2mp_update_screen.cpp). Plain types only: the .cpp includes switch.h, whose typedefs collide with rex's headers.
#pragma once

#include <cstdint>
#include <string>

namespace mw2mp::update {

struct Info {
  bool newer = false;
  std::string current;   // this program's version (the NSP's display version)
  std::string latest;    // the newest release's version, without the "v"
  std::string nsp_url;   // its NSP on GitHub, empty when the release has none
  std::string nsp_name;
  uint64_t nsp_size = 0;
  std::string page_url;  // the release's page
};

// One look at the newest GitHub release, on a background thread at the lowest priority. Installed program only.
void StartCheck();
// Waits up to `ms` for the check; true with its result once it ended (newer or not), false if still running.
bool WaitResult(int ms, Info* out);

// Whether to show the notice for this version: not turned off for it, and not shown in the last 6 hours (a switch
// between Campaign and Multiplayer restarts the program: one notice is enough).
bool ShouldShow(const std::string& version);
// `forever`: never again for this version.
void MarkShown(const std::string& version, bool forever);

// Buttons pressed since the last call (kButtonA/B/X), read straight from HID: before the game starts nothing has
// configured the controllers yet, so the SDK's menu input sees no buttons there.
inline constexpr uint32_t kButtonA = 1u << 0;
inline constexpr uint32_t kButtonB = 1u << 1;
inline constexpr uint32_t kButtonX = 1u << 2;
uint32_t ButtonsPressed();

enum class DownloadState { kIdle, kRunning, kDone, kFailed };
struct Progress {
  DownloadState state = DownloadState::kIdle;
  uint64_t done = 0;
  uint64_t total = 0;
  std::string path;   // where the file is (sdmc:/...)
  std::string error;
};
// The NSP to sdmc:/mw3nx/, on a background thread (the game has not started yet).
void StartDownload(const Info& info);
Progress DownloadProgress();

}  // namespace mw2mp::update
