// S4ep1-nx, Android: the "Compiling shaders" screen. The count comes from rex::graphics::GetPrewarmProgress(), which
// the pipeline cache updates while it creates the stored pipelines at start-up (ShaderPrewarmOnThread, rex_app.h).
#include "android/s4_prewarm_dialog.h"

#include <algorithm>
#include <cstdio>

#include <imgui.h>

#include <rex/graphics/shader_prewarm_progress.h>
#include <rex/ui/imgui_dialog.h>
#include <rex/ui/imgui_drawer.h>

namespace s4::prewarm {
namespace {

class PrewarmDialog final : public rex::ui::ImGuiDialog {
 public:
  explicit PrewarmDialog(rex::ui::ImGuiDrawer* drawer) : ImGuiDialog(drawer) {}

 protected:
  // Dialogs retain themselves; this one lives as long as the app and draws only while the creation runs.
  void OnDraw(ImGuiIO& io) override {
    const rex::graphics::PrewarmProgress p = rex::graphics::GetPrewarmProgress();
    if (p.phase != rex::graphics::PrewarmPhase::kCompiling || p.total == 0) return;

    const float s = 2.0f;
    ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x * 0.5f, io.DisplaySize.y * 0.5f), ImGuiCond_Always,
                            ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(std::min(io.DisplaySize.x * 0.85f, 760 * s), 0), ImGuiCond_Always);
    ImGui::SetNextWindowBgAlpha(0.95f);
    const ImGuiWindowFlags flags = ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoResize |
                                   ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
                                   ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoFocusOnAppearing;
    ImGui::PushFont(nullptr, ImGui::GetStyle().FontSizeBase * s);
    if (ImGui::Begin("Compiling shaders##s4prewarm", nullptr, flags)) {
      ImGui::TextUnformatted("Compiling shaders...");
      ImGui::TextDisabled("The game starts when this is done, so it does not stutter while you play.");
      const float fraction = float(p.done) / float(p.total);
      char overlay[64];
      std::snprintf(overlay, sizeof(overlay), "%u / %u", p.done, p.total);
      ImGui::ProgressBar(std::min(fraction, 1.0f), ImVec2(-1.0f, 32 * s), overlay);
    }
    ImGui::End();
    ImGui::PopFont();
  }
};

}  // namespace

void Register(rex::ui::ImGuiDrawer* drawer) {
  static bool registered = false;
  if (registered) return;
  registered = true;
  new PrewarmDialog(drawer);
}

}  // namespace s4::prewarm
