#pragma once

#include <functional>

namespace rex::ui {
class ImGuiDrawer;
}

namespace mw2mp {

// The new-version notice before the game starts (mw2mp_update_check.h has the check). True when it is showing: it
// calls ready on the UI thread when the player goes on. False when there is nothing to show (up to date, offline,
// the check still running after 2.5 s, or the notice seen recently): the game starts as usual.
bool ShowUpdateNotice(rex::ui::ImGuiDrawer* drawer, std::function<void()> ready);

}  // namespace mw2mp
