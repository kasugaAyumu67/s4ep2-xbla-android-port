// S4ep1-nx, Android: the FPS counter, and the phone's thermal status in the log.
//
// The count comes from rex::graphics::GuestSwapCount(), which the command processor bumps on every swap the game
// makes. The figure is refreshed every half second, so it reads steadily.
//
// On PC and Switch the counter is RenutApp's (renut_engine/Fps.h). Android does not build profiler.cpp, which defined
// banjo_show_fps there, so the cvar is defined here: the port menu reads and writes it like on the other platforms.
//
// Thermal: the phone's thermal status (ADPF) is written to the log every 5 s, next to the game's frame rate, so a slow
// stretch can be matched with a hot one. It does not change any setting (the Android build has no Renut renderer).
#include "android/s4_fps_android.h"

#include <chrono>
#include <cmath>
#include <cstdint>
#include <string>

#include <android/api-level.h>
#include <android/thermal.h>

#include <fmt/format.h>
#include <imgui.h>

#include <rex/cvar.h>
#include <rex/graphics/command_processor.h>
#include <rex/logging.h>
#include <rex/ui/imgui_dialog.h>
#include <rex/ui/imgui_drawer.h>


REXCVAR_DEFINE_BOOL(banjo_show_fps, false, "Nuts&Bolts/Profiler",
                    "Show the guest's frames per second in the top-left corner (the port menu's FPS counter). Read at "
                    "start.");

namespace s4::fps {
namespace {

using Clock = std::chrono::steady_clock;

bool g_shown = false;  // UI thread only
uint64_t g_last_count = 0;
Clock::time_point g_last_time{};
double g_fps = 0.0;
bool g_have_sample = false;

#if __ANDROID_API__ >= 30
// Thermal status and headroom (ADPF). Created once; null if the phone has no thermal service.
AThermalManager* ThermalManager() {
  static AThermalManager* manager = AThermal_acquireManager();
  return manager;
}

// Status: 0 none, 1 light, 2 moderate, 3 severe, 4 critical, 5 emergency, 6 shutdown.
const char* const kThermalNames[] = {"none", "light", "moderate", "severe", "critical", "emergency", "shutdown"};

// Headroom: 1.0 is the throttling line; NaN when the phone does not report it (it needs API 31).
void LogThermal() {
  AThermalManager* manager = ThermalManager();
  if (!manager) return;
  const int status = AThermal_getCurrentThermalStatus(manager);
  float headroom = NAN;
#if __ANDROID_API__ >= 31
  headroom = AThermal_getThermalHeadroom(manager, 10);
#endif
  REXLOG_INFO("[thermal] status {}, headroom {}", (status >= 0 && status <= 6) ? kThermalNames[status] : "?",
              std::isnan(headroom) ? std::string("n/a") : fmt::format("{:.2f}", headroom));
}

#else
void LogThermal() {}
#endif

// The game's own rate, in the log every 5 s whether the counter is shown or not. The presenter's count includes UI
// repaints (dialogs repaint while active), so it is not the game's frame rate.
void LogGuestRate() {
  static auto last_time = Clock::now();
  static uint64_t last_count = rex::graphics::GuestSwapCount();
  const auto now = Clock::now();
  const double seconds = std::chrono::duration<double>(now - last_time).count();
  if (seconds < 5.0) return;
  const uint64_t count = rex::graphics::GuestSwapCount();
  REXLOG_INFO("[fps] guest swaps: {:.1f} per second over the last {:.1f} s ({} total)",
              double(count - last_count) / seconds, seconds, count);
  // S4ep1-nx (Android phase 1): memexport draws skipped on this device (vertexPipelineStoresAndAtomics missing),
  // so a missing-geometry problem shows up here as a rising count instead of a single line at the first skip.
  REXLOG_INFO("[fps] memexport draws skipped: {} total", rex::graphics::MemexportSkipCount());
  LogThermal();
  last_count = count;
  last_time = now;
}

class FpsDialog final : public rex::ui::ImGuiDialog {
 public:
  explicit FpsDialog(rex::ui::ImGuiDrawer* drawer) : ImGuiDialog(drawer) {}

 protected:
  // Dialogs retain themselves; this one lives as long as the app.
  void OnDraw(ImGuiIO& io) override {
    const auto now = Clock::now();
    LogGuestRate();
    if (!g_shown) {
      g_have_sample = false;
      return;
    }
    const uint64_t count = rex::graphics::GuestSwapCount();
    if (!g_have_sample) {
      g_have_sample = true;
      g_last_count = count;
      g_last_time = now;
    } else if (now - g_last_time >= std::chrono::milliseconds(500)) {
      const double seconds = std::chrono::duration<double>(now - g_last_time).count();
      g_fps = double(count - g_last_count) / seconds;
      g_last_count = count;
      g_last_time = now;
    }

    ImGui::SetNextWindowPos(ImVec2(10, 10), ImGuiCond_Always);
    ImGui::SetNextWindowBgAlpha(0.5f);
    const ImGuiWindowFlags flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoInputs |
                                   ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_AlwaysAutoResize |
                                   ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav;
    ImGui::PushFont(nullptr, ImGui::GetStyle().FontSizeBase * 2.0f);
    if (ImGui::Begin("##s4fps", nullptr, flags)) {
      ImGui::Text("%.1f FPS", g_fps);
    }
    ImGui::End();
    ImGui::PopFont();
    (void)io;
  }
};

}  // namespace

void Register(rex::ui::ImGuiDrawer* drawer) {
  static bool registered = false;
  if (registered) return;
  registered = true;
  g_shown = REXCVAR_GET(banjo_show_fps);
  new FpsDialog(drawer);
}

void SetShown(bool on) { g_shown = on; }

}  // namespace s4::fps
