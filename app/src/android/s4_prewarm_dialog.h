// S4ep1-nx, Android: the "Compiling shaders" screen (s4_prewarm_dialog.cpp).
//
// Shown while the stored pipelines are created at start-up (the shipped cache, or the ones kept from earlier sessions),
// so the game does not compile shaders while it is played. Disappears when they are done.
#pragma once

namespace rex::ui {
class ImGuiDrawer;
}  // namespace rex::ui

namespace s4::prewarm {
// Call once from the app's OnCreateDialogs (UI thread).
void Register(rex::ui::ImGuiDrawer* drawer);
}  // namespace s4::prewarm
