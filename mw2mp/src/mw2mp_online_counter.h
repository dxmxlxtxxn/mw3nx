#pragma once

#include <functional>

namespace rex::ui {
class ImGuiDrawer;
}

namespace mw2mp::online_counter {

// MW3 multiplayer: "ONLINE NOW: N" in the menus while the global lobby runs (mw2mp_online_counter.cpp). post_to_ui
// runs a task on the UI thread. Nothing in the other builds.
void Start(rex::ui::ImGuiDrawer* drawer, std::function<void(std::function<void()>)> post_to_ui);

}  // namespace mw2mp::online_counter
