// The new-version notice, before the game starts (mw2mp_update_screen.h). Full screen, as the missing files screen:
// A downloads the NSP to the SD card, B plays now, X never shows this version again. Nothing here runs once the game
// has started.

#include "mw2mp_update_screen.h"

#include <rex/logging.h>
#include <rex/ui/imgui_dialog.h>
#include <rex/ui/imgui_drawer.h>

#include <imgui.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <utility>

#include "mw2mp_update_check.h"

namespace {

using mw2mp::update::DownloadState;

class UpdateScreen final : public rex::ui::ImGuiDialog {
 public:
  UpdateScreen(rex::ui::ImGuiDrawer* drawer, mw2mp::update::Info info, std::function<void()> ready)
      : ImGuiDialog(drawer), info_(std::move(info)), ready_(std::move(ready)) {}

 protected:
  void OnDraw(ImGuiIO& io) override {
    const auto progress = mw2mp::update::DownloadProgress();
    // Read from HID directly (mw2mp_update_check.h): the SDK's menu input sees no controller before the game starts.
    const uint32_t pressed = mw2mp::update::ButtonsPressed();
    const bool a = pressed & mw2mp::update::kButtonA;
    const bool b = pressed & mw2mp::update::kButtonB;
    const bool x = pressed & mw2mp::update::kButtonX;
    switch (progress.state) {
      case DownloadState::kIdle:
        if (a && !info_.nsp_url.empty()) {
          REXLOG_INFO("[update] downloading {} to the SD card", info_.nsp_name);
          mw2mp::update::StartDownload(info_);
        } else if (b) {
          REXLOG_INFO("[update] {} available; the player starts this version", info_.latest);
          return Leave(false);
        } else if (x) {
          REXLOG_INFO("[update] {} available; the player turned the notice off for it", info_.latest);
          return Leave(true);
        }
        break;
      case DownloadState::kRunning:
        break;
      case DownloadState::kDone:
      case DownloadState::kFailed:
        if (!logged_) {
          logged_ = true;
          if (progress.state == DownloadState::kDone) {
            REXLOG_INFO("[update] {} saved to {}", info_.nsp_name, progress.path);
          } else {
            REXLOG_WARN("[update] download failed: {}", progress.error);
          }
        }
        if (a || b) {
          return Leave(false);
        }
        break;
    }

    const ImVec2 size = io.DisplaySize;
    // The SDK's one font is ProggyTiny at 10 px: whole-number scales keep it sharp. Laid out for 720 lines.
    const float unit = size.y / 720.0f;
    const float scale_title = std::max(1.0f, std::round(3.0f * unit));
    const float scale_text = std::max(1.0f, std::round(2.0f * unit));
    ImGui::SetNextWindowPos(ImVec2(0.0f, 0.0f));
    ImGui::SetNextWindowSize(size);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 0.0f);
    ImGui::PushStyleColor(ImGuiCol_WindowBg, IM_COL32(0, 0, 0, 255));
    ImGui::PushStyleColor(ImGuiCol_FrameBg, IM_COL32(40, 40, 40, 255));
    ImGui::PushStyleColor(ImGuiCol_PlotHistogram, IM_COL32(230, 140, 20, 255));
    const ImGuiWindowFlags flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoInputs |
                                   ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoMove |
                                   ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBringToFrontOnFocus;
    if (ImGui::Begin("##mw2mp_update", nullptr, flags)) {
      const float left = std::floor(size.x * 0.08f);
      float y = std::floor(size.y * 0.16f);
      const auto line = [&](const std::string& text, float scale, ImU32 color, float gap) {
        ImGui::SetWindowFontScale(scale);
        ImGui::SetCursorPos(ImVec2(left, y));
        ImGui::PushStyleColor(ImGuiCol_Text, color);
        ImGui::TextUnformatted(text.c_str());
        ImGui::PopStyleColor();
        y += std::floor(gap * unit);
      };
      const ImU32 white = IM_COL32(255, 255, 255, 255);
      const ImU32 grey = IM_COL32(170, 170, 170, 255);
      const ImU32 orange = IM_COL32(230, 140, 20, 255);
      line("A NEW VERSION OF MW3NX IS OUT", scale_title, white, 56.0f);
      line("Version " + info_.latest + " is available. You have " + info_.current + ".", scale_text, orange, 44.0f);

      switch (progress.state) {
        case DownloadState::kIdle:
          if (!info_.nsp_url.empty()) {
            line("A   download it to the SD card (sdmc:/mw3nx/), then install it with DBI or Tinfoil", scale_text,
                 white, 32.0f);
          } else {
            line("This release has no NSP to download: see its page on GitHub.", scale_text, grey, 32.0f);
          }
          line("B   play this version now", scale_text, white, 32.0f);
          line("X   don't tell me about this version again", scale_text, white, 52.0f);
          line("What changed: " + info_.page_url, scale_text, grey, 28.0f);
          line("If the release notes say so, run the new PC setup too.", scale_text, grey, 28.0f);
          break;
        case DownloadState::kRunning: {
          line("Downloading " + info_.nsp_name + " ...", scale_text, white, 40.0f);
          const float width = std::floor(size.x * 0.6f);
          const float height = std::floor(24.0f * unit);
          ImGui::SetCursorPos(ImVec2(left, y));
          ImGui::SetWindowFontScale(scale_text);
          char label[64];
          if (progress.total) {
            std::snprintf(label, sizeof(label), "%llu / %llu MB", (unsigned long long)(progress.done >> 20),
                          (unsigned long long)(progress.total >> 20));
          } else {
            std::snprintf(label, sizeof(label), "%llu MB", (unsigned long long)(progress.done >> 20));
          }
          ImGui::ProgressBar(progress.total ? float(double(progress.done) / double(progress.total)) : 0.0f,
                             ImVec2(width, height), label);
          y += height + std::floor(24.0f * unit);
          line("Keep the game open. HOME closes it and stops the download.", scale_text, grey, 28.0f);
          break;
        }
        case DownloadState::kDone:
          line("Downloaded to " + progress.path, scale_text, white, 40.0f);
          line("Close the game (HOME, then X), install that NSP with DBI or Tinfoil, and start it again.", scale_text,
               grey, 32.0f);
          line("A   play this version for now", scale_text, white, 32.0f);
          break;
        case DownloadState::kFailed:
          line("The download failed: " + progress.error, scale_text, orange, 40.0f);
          line("You can download it on your PC from the release page on GitHub.", scale_text, grey, 32.0f);
          line("A   play this version now", scale_text, white, 32.0f);
          break;
      }
    }
    ImGui::End();
    ImGui::PopStyleColor(3);
    ImGui::PopStyleVar(3);
  }

 private:
  void Leave(bool forever) {
    mw2mp::update::MarkShown(info_.latest, forever);
    auto ready = std::move(ready_);
    Close();  // deletes this
    ready();
  }

  mw2mp::update::Info info_;
  std::function<void()> ready_;
  bool logged_ = false;
};

}  // namespace

namespace mw2mp {

bool ShowUpdateNotice(rex::ui::ImGuiDrawer* drawer, std::function<void()> ready) {
  mw2mp::update::Info info;
  // The check started with the program (OnPreSetup); a slow network costs at most this, then the game goes on.
  if (!drawer || !mw2mp::update::WaitResult(2500, &info)) {
    return false;
  }
  if (!info.newer) {
    if (!info.latest.empty()) {
      REXLOG_INFO("[update] up to date ({}; newest release {})", info.current, info.latest);
    }
    return false;
  }
  if (!mw2mp::update::ShouldShow(info.latest)) {
    REXLOG_INFO("[update] {} available (this is {}); notice not shown again yet", info.latest, info.current);
    return false;
  }
  REXLOG_INFO("[update] {} available (this is {}): showing the notice", info.latest, info.current);
  new UpdateScreen(drawer, std::move(info), std::move(ready));  // deletes itself (Close)
  return true;
}

}  // namespace mw2mp
