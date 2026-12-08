// MW3 multiplayer: "ONLINE NOW" in a corner of the menus, the consoles in the global lobby (online_relay.h,
// LobbyConsoles). Shown only in the menus ("cl_ingame" off): the dialog closes itself as a match starts, so nothing is
// drawn during play. A watcher thread looks once a second; the dialog is created and drawn on the UI thread.

#include "mw2mp_online_counter.h"

#include <rex/logging.h>
#include <rex/system/online_relay.h>
#include <rex/ui/imgui_dialog.h>
#include <rex/ui/imgui_drawer.h>

#include <imgui.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <thread>

#include "mw2mp_graphics_preset.h"

namespace mw2mp::online_counter {

#if defined(MW3_GAME) && !defined(MW3_CAMPAIGN)

namespace {

std::atomic<bool> g_show{false};
std::atomic<bool> g_alive{false};  // a dialog exists
std::atomic<int> g_count{0};

class Counter final : public rex::ui::ImGuiDialog {
 public:
  explicit Counter(rex::ui::ImGuiDrawer* drawer) : ImGuiDialog(drawer) {}

 protected:
  void OnDraw(ImGuiIO& io) override {
    if (!g_show.load(std::memory_order_relaxed)) {
      g_alive.store(false, std::memory_order_relaxed);
      Close();  // deletes this
      return;
    }
    const int others = g_count.load(std::memory_order_relaxed);
    char text[64];
    std::snprintf(text, sizeof(text), "ONLINE NOW: %d", others + 1);  // this console too
    const ImVec2 size = io.DisplaySize;
    const float unit = size.y / 720.0f;
    const float scale = std::max(1.0f, std::round(2.0f * unit));
    ImGui::SetNextWindowBgAlpha(0.55f);
    ImGui::SetNextWindowPos(ImVec2(size.x - 16.0f * unit, size.y - 16.0f * unit), ImGuiCond_Always,
                            ImVec2(1.0f, 1.0f));
    const ImGuiWindowFlags flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoInputs |
                                   ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoMove |
                                   ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing |
                                   ImGuiWindowFlags_AlwaysAutoResize;
    if (ImGui::Begin("##mw3nx_online_counter", nullptr, flags)) {
      ImGui::SetWindowFontScale(scale);
      ImGui::PushStyleColor(ImGuiCol_Text, IM_COL32(120, 230, 120, 255));
      ImGui::TextUnformatted(text);
      ImGui::PopStyleColor();
    }
    ImGui::End();
  }
};

}  // namespace

void Start(rex::ui::ImGuiDrawer* drawer, std::function<void(std::function<void()>)> post_to_ui) {
  if (!drawer) {
    return;
  }
  std::thread([drawer, post_to_ui] {
    // The game's own start first (logos, the first menu): nothing is drawn over it.
    std::this_thread::sleep_for(std::chrono::seconds(30));
    while (true) {
      std::this_thread::sleep_for(std::chrono::seconds(1));
      const int consoles = rex::system::online::relay::LobbyConsoles();
      const int in_game = mw2mp::gfx_preset::InGame();
      g_count.store(std::max(0, consoles), std::memory_order_relaxed);
      // In the menus with the lobby running ("cl_ingame" found and off; not found: nothing is shown).
      const bool menus = in_game == 0;
      const bool show = consoles >= 0 && menus;
      g_show.store(show, std::memory_order_relaxed);
      if (show && !g_alive.exchange(true)) {
        post_to_ui([drawer] { new Counter(drawer); });  // deletes itself when hidden
      }
    }
  }).detach();
  REXLOG_INFO("[online] the ONLINE NOW counter shows in the menus while the lobby runs");
}

#else

void Start(rex::ui::ImGuiDrawer*, std::function<void(std::function<void()>)>) {}

#endif

}  // namespace mw2mp::online_counter
