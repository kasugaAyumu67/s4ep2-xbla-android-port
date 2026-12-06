// S4ep1-nx, Android: the FPS counter (s4_fps_android.cpp).
//
// Shows the guest's frames per second in the top-left corner, counted from the game's own swaps. It is turned on and
// off from the port menu (FPS counter On/Off), and the choice is kept in the config as banjo_show_fps.
#pragma once

namespace rex::ui {
class ImGuiDrawer;
}  // namespace rex::ui

namespace s4::fps {
// Call once from the app's OnCreateDialogs (UI thread). Reads banjo_show_fps from the config at start.
void Register(rex::ui::ImGuiDrawer* drawer);
// Called by the port menu when the FPS counter is switched (UI thread).
void SetShown(bool on);
}  // namespace s4::fps
