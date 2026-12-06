// S4ep1-nx, Android: the on-screen gamepad.
//
// Layout (reference art): an analog stick bottom left (the knob follows the finger), one action button (A) bottom
// right, X to its left and Y above it (SDL's WEST and NORTH: the Xbox X and Y), and three buttons top right: MENU,
// BACK and PAUSE. MENU opens the port menu on a tap (the port menu's
// FPS counter and other choices are only reachable through it).
//
// The stick is analog: its vector goes to the pad's left stick, scaled by how far the finger is from the centre. The
// D-pad bits are set too, once the stick passes kDigitalThreshold, so the menus navigate with it.
// PAUSE: a short tap sends START; holding it for 800 ms opens the port menu instead.
// BACK: a tap sends BACK and B (the game's back in its menus). With the port menu open, BACK closes it.
//
// Every touch is mapped with the same window size (physical pixels), both when it is hit-tested and when the pad is
// drawn, so a finger always lands on what it is drawn over. The drawing is then scaled to ImGui's canvas.
//
// Everything runs on the UI thread: the touch events, the dialog's draw and the SDL calls.
#include "android/s4_touch_pad.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <memory>
#include <vector>

#include <SDL3/SDL.h>
#include <imgui.h>

#include <rex/logging.h>
#include <rex/ui/image_decode.h>
#include <rex/ui/imgui_dialog.h>
#include <rex/ui/imgui_drawer.h>
#include <rex/ui/immediate_drawer.h>
#include <rex/ui/window.h>
#include <rex/ui/window_listener.h>

#include "s4/s4_menu.h"
#include "s4_touch_pad_art.inc"

namespace s4::touch {
namespace {

using Clock = std::chrono::steady_clock;

constexpr int kButtonCount = 15;  // SDL_GamepadButton: SOUTH (0) .. DPAD_RIGHT (14)
constexpr int kAxisCount = 6;     // SDL_GamepadAxis: LEFTX (0) .. RIGHT_TRIGGER (5)
constexpr size_t kMaxPointers = 10;
// The virtual pad is attached a little after the first frame, once the SDL input driver is listening for it.
constexpr int kAttachDelayFrames = 120;
constexpr auto kTapMax = std::chrono::milliseconds(600);
constexpr auto kHoldMenu = std::chrono::milliseconds(800);
constexpr auto kStartPulse = std::chrono::milliseconds(150);
constexpr auto kBackPulse = std::chrono::milliseconds(150);

// The art's visible ring fills about 98% of its square, the pause box about 94%; the sizes below undo that.
constexpr float kRingFill = 0.98f;
constexpr float kPauseFill = 0.94f;
// The glossy knob's radius relative to the ring's.
constexpr float kKnobRatio = 0.72f;

// Analog stick. The finger's travel is kStickTravel of the ring's radius; inside kStickDeadzone nothing is sent.
// The D-pad bits (menus) are set past kDigitalThreshold on each axis.
constexpr float kStickTravel = 0.55f;
constexpr float kStickDeadzone = 0.10f;
constexpr float kDigitalThreshold = 0.55f;
// The knob and the jump button ease toward where the finger is (as in the C# port: 0.35 for the knob, 0.3 for the jump).
constexpr float kKnobLerp = 0.35f;
constexpr float kJumpPressScale = 0.92f;
constexpr float kJumpLerp = 0.3f;

struct Circle {
  float x, y, r;
};

struct Layout {
  float w = 0.0f;
  float h = 0.0f;
  Circle dpad{};    // the stick's ring: r is the outer radius
  Circle action{};  // the action button's ring
  Circle pause{};   // the box's half size
  Circle back{};    // the BACK button's ring
  Circle menu{};    // the MENU button's ring (opens the port menu)
  Circle x_btn{};   // X (SDL_GAMEPAD_BUTTON_WEST), left of the jump button
  Circle y_btn{};   // Y (SDL_GAMEPAD_BUTTON_NORTH), above the jump button
};

// Fractions of the screen, measured on the reference layout (2772 x 1280).
Layout MakeLayout(float w, float h) {
  Layout L;
  L.w = w;
  L.h = h;
  L.dpad = {0.0974f * w, 0.792f * h, 0.1227f * h};
  L.action = {0.890f * w, 0.802f * h, 0.122f * h};
  L.pause = {0.940f * w, 0.104f * h, 0.047f * h};
  L.back = {0.820f * w, 0.104f * h, 0.047f * h};
  L.menu = {0.700f * w, 0.104f * h, 0.047f * h};
  // X and Y: the same size as BACK and MENU (0.047 h), placed 0.185 h from the jump button's centre: the rings
  // do not touch (the radii sum to 0.169 h), and they sit close to the jump the way the art places them.
  L.x_btn = {L.action.x - 0.185f * h, L.action.y, 0.047f * h};
  L.y_btn = {L.action.x, L.action.y - 0.185f * h, 0.047f * h};
  return L;
}

// The same layout, scaled from physical pixels to ImGui's canvas.
Layout Scale(const Layout& L, float k) {
  Layout S;
  S.w = L.w * k;
  S.h = L.h * k;
  auto scale = [k](const Circle& c) { return Circle{c.x * k, c.y * k, c.r * k}; };
  S.dpad = scale(L.dpad);
  S.action = scale(L.action);
  S.pause = scale(L.pause);
  S.back = scale(L.back);
  S.menu = scale(L.menu);
  S.x_btn = scale(L.x_btn);
  S.y_btn = scale(L.y_btn);
  return S;
}

bool Inside(const Circle& c, float x, float y, float scale = 1.0f) {
  const float dx = x - c.x;
  const float dy = y - c.y;
  const float r = c.r * scale;
  return dx * dx + dy * dy <= r * r;
}

enum class Area : uint8_t { kNone, kDpad, kAction, kPause, kBack, kMenu, kX, kY };

Area HitTest(const Layout& L, float x, float y) {
  if (Inside(L.back, x, y, 1.1f)) return Area::kBack;
  if (Inside(L.menu, x, y, 1.1f)) return Area::kMenu;
  if (Inside(L.pause, x, y, 1.25f)) return Area::kPause;
  if (Inside(L.dpad, x, y)) return Area::kDpad;
  if (Inside(L.action, x, y)) return Area::kAction;
  if (Inside(L.x_btn, x, y)) return Area::kX;
  if (Inside(L.y_btn, x, y)) return Area::kY;
  return Area::kNone;
}

// The stick's deflection from its centre, each axis in -1..1, with the dead zone removed.
void StickAxes(const Circle& c, float x, float y, float& ax, float& ay) {
  const float R = c.r * kStickTravel;
  float dx = (x - c.x) / R;
  float dy = (y - c.y) / R;  // screen y grows downward, as SDL's axes do
  float len = std::sqrt(dx * dx + dy * dy);
  ax = ay = 0.0f;
  if (len < kStickDeadzone) return;
  if (len > 1.0f) {
    dx /= len;
    dy /= len;
    len = 1.0f;
  }
  const float scale = (len - kStickDeadzone) / (1.0f - kStickDeadzone) / len;
  ax = dx * scale;
  ay = dy * scale;
}

struct Pointer {
  uint32_t id = 0;
  Area area = Area::kNone;
  float x = 0.0f;
  float y = 0.0f;
  Clock::time_point down{};
  bool long_fired = false;  // the pause button held long enough: the port menu opened
};

int16_t ToAxis(float v) {
  return static_cast<int16_t>(std::clamp(v, -1.0f, 1.0f) * 32767.0f);
}

constexpr uint32_t kDpadBits = (1u << SDL_GAMEPAD_BUTTON_DPAD_UP) | (1u << SDL_GAMEPAD_BUTTON_DPAD_DOWN) |
                               (1u << SDL_GAMEPAD_BUTTON_DPAD_LEFT) | (1u << SDL_GAMEPAD_BUTTON_DPAD_RIGHT);
constexpr uint32_t kBackBits = (1u << SDL_GAMEPAD_BUTTON_BACK) | (1u << SDL_GAMEPAD_BUTTON_EAST);

// UI thread only.
rex::ui::Window* g_window = nullptr;
SDL_Joystick* g_joystick = nullptr;
bool g_attach_failed = false;
int g_frames = 0;
std::vector<Pointer> g_pointers;
uint32_t g_sent_buttons = 0;
int16_t g_sent_lx = 0;
int16_t g_sent_ly = 0;
Clock::time_point g_pulse_until{};
Clock::time_point g_back_until{};
// What is drawn: eased toward the stick and the jump button's targets, in physical pixels.
float g_knob_x = 0.0f;
float g_knob_y = 0.0f;
float g_jump_scale = 1.0f;
rex::ui::ImmediateDrawer* g_immediate = nullptr;

void NoopUpdate(void*) {}

bool EnsureAttached() {
  if (g_joystick) return true;
  if (g_attach_failed) return false;
  SDL_InitSubSystem(SDL_INIT_GAMEPAD);

  SDL_VirtualJoystickDesc desc;
  SDL_INIT_INTERFACE(&desc);
  desc.type = SDL_JOYSTICK_TYPE_GAMEPAD;
  desc.naxes = kAxisCount;
  desc.nbuttons = kButtonCount;
  desc.button_mask = (1u << kButtonCount) - 1u;
  desc.axis_mask = (1u << kAxisCount) - 1u;
  desc.name = "Sonic 4 touch pad";
  desc.Update = NoopUpdate;

  const SDL_JoystickID id = SDL_AttachVirtualJoystick(&desc);
  if (id == 0) {
    REXLOG_ERROR("[pad] SDL_AttachVirtualJoystick failed: {}", SDL_GetError());
    g_attach_failed = true;
    return false;
  }
  g_joystick = SDL_OpenJoystick(id);
  if (!g_joystick) {
    REXLOG_ERROR("[pad] SDL_OpenJoystick({}) failed: {}", id, SDL_GetError());
    g_attach_failed = true;
    return false;
  }
  REXLOG_INFO("[pad] virtual gamepad attached (joystick id {})", id);
  return true;
}

// What the pointers ask of the pad right now. Nothing while the port menu is up.
void ComputeOutput(const Layout& L, Clock::time_point now, uint32_t& buttons, int16_t& lx, int16_t& ly) {
  buttons = 0;
  lx = 0;
  ly = 0;
  if (s4::MenuOpen()) return;
  if (now < g_pulse_until) buttons |= 1u << SDL_GAMEPAD_BUTTON_START;
  if (now < g_back_until) buttons |= kBackBits;
  for (const Pointer& p : g_pointers) {
    if (p.area == Area::kAction) {
      buttons |= 1u << SDL_GAMEPAD_BUTTON_SOUTH;
    } else if (p.area == Area::kX) {
      buttons |= 1u << SDL_GAMEPAD_BUTTON_WEST;
    } else if (p.area == Area::kY) {
      buttons |= 1u << SDL_GAMEPAD_BUTTON_NORTH;
    } else if (p.area == Area::kDpad) {
      float ax = 0.0f;
      float ay = 0.0f;
      StickAxes(L.dpad, p.x, p.y, ax, ay);
      lx = ToAxis(ax);
      ly = ToAxis(ay);
      if (ax > kDigitalThreshold) buttons |= 1u << SDL_GAMEPAD_BUTTON_DPAD_RIGHT;
      if (ax < -kDigitalThreshold) buttons |= 1u << SDL_GAMEPAD_BUTTON_DPAD_LEFT;
      if (ay > kDigitalThreshold) buttons |= 1u << SDL_GAMEPAD_BUTTON_DPAD_DOWN;
      if (ay < -kDigitalThreshold) buttons |= 1u << SDL_GAMEPAD_BUTTON_DPAD_UP;
    }
  }
}

// Pushes only what changed since the last call.
void Sync(const Layout& L, Clock::time_point now) {
  if (L.w <= 0.0f || L.h <= 0.0f) return;
  uint32_t buttons = 0;
  int16_t lx = 0;
  int16_t ly = 0;
  ComputeOutput(L, now, buttons, lx, ly);
  if (buttons == g_sent_buttons && lx == g_sent_lx && ly == g_sent_ly) return;
  REXLOG_DEBUG("[pad] botones 0x{:04x} stick {},{} dedos {} menu {}", buttons, lx, ly, g_pointers.size(),
              s4::MenuOpen());
  if (!EnsureAttached()) return;

  for (int i = 0; i < kButtonCount; ++i) {
    const uint32_t bit = 1u << i;
    if ((buttons & bit) != (g_sent_buttons & bit)) {
      SDL_SetJoystickVirtualButton(g_joystick, i, (buttons & bit) != 0);
    }
  }
  g_sent_buttons = buttons;
  if (lx != g_sent_lx) {
    SDL_SetJoystickVirtualAxis(g_joystick, SDL_GAMEPAD_AXIS_LEFTX, lx);
    g_sent_lx = lx;
  }
  if (ly != g_sent_ly) {
    SDL_SetJoystickVirtualAxis(g_joystick, SDL_GAMEPAD_AXIS_LEFTY, ly);
    g_sent_ly = ly;
  }
}

// Holding the pause button opens the port menu, once.
void CheckHold(Clock::time_point now) {
  for (Pointer& p : g_pointers) {
    if (p.area == Area::kPause && !p.long_fired && now - p.down >= kHoldMenu) {
      p.long_fired = true;
      REXLOG_INFO("[pad] pausa mantenida: menu del puerto");
      s4::ToggleMenu();
    }
  }
}

std::unique_ptr<rex::ui::ImmediateTexture> MakeTexture(const unsigned char* data, unsigned int size) {
  int w = 0;
  int h = 0;
  std::vector<uint8_t> rgba = rex::ui::DecodeImageRGBA(data, size, w, h);
  if (rgba.empty() || w <= 0 || h <= 0) return nullptr;
  return g_immediate->CreateTexture(uint32_t(w), uint32_t(h), rex::ui::ImmediateTextureFilter::kLinear, false,
                                    rgba.data());
}

struct Art {
  bool tried = false;
  bool ready = false;
  std::unique_ptr<rex::ui::ImmediateTexture> dpad_ring, action_ring, yellow_ring, knob, pause;
};

// Leaked on purpose: the textures must not outlive the drawer, and the app ends with the process.
Art& art() {
  static Art* a = new Art();
  return *a;
}

void EnsureArt() {
  Art& a = art();
  if (a.tried || !g_immediate) return;
  a.tried = true;
  a.dpad_ring = MakeTexture(kPadArt_dpad_ring, kPadArt_dpad_ring_size);
  a.action_ring = MakeTexture(kPadArt_action_ring, kPadArt_action_ring_size);
  a.yellow_ring = MakeTexture(kPadArt_yellow_ring, kPadArt_yellow_ring_size);
  a.knob = MakeTexture(kPadArt_knob, kPadArt_knob_size);
  a.pause = MakeTexture(kPadArt_pause, kPadArt_pause_size);
  a.ready = a.dpad_ring && a.action_ring && a.yellow_ring && a.knob && a.pause;
  if (!a.ready) REXLOG_WARN("[pad] pad art did not decode; drawing plain shapes");
}

// Opacity of the touch art (rings, knob, pause box): about 55 % of the art's own alpha, so the game shows through it.
// The reference screenshot (Sonic 1 for iOS) is the guide; 140 of 255 is the value used.
constexpr ImU32 kPadTint = IM_COL32(255, 255, 255, 140);

void Quad(ImDrawList* dl, const rex::ui::ImmediateTexture* tex, float cx, float cy, float half) {
  dl->AddImage(reinterpret_cast<ImTextureID>(tex), ImVec2(cx - half, cy - half), ImVec2(cx + half, cy + half),
               ImVec2(0.0f, 0.0f), ImVec2(1.0f, 1.0f), kPadTint);
}

void DrawArt(ImDrawList* dl, const Layout& D, float k) {
  const Art& a = art();
  const bool dpad_held = (g_sent_buttons & kDpadBits) != 0 || g_sent_lx != 0 || g_sent_ly != 0;
  const bool action_held = (g_sent_buttons & (1u << SDL_GAMEPAD_BUTTON_SOUTH)) != 0;
  const bool back_held = (g_sent_buttons & kBackBits) != 0;

  // Stick: the ring, the yellow one while it is held, and the knob where the finger pulls it (eased).
  const float ring_half = D.dpad.r / kRingFill;
  Quad(dl, a.dpad_ring.get(), D.dpad.x, D.dpad.y, ring_half);
  if (dpad_held) Quad(dl, a.yellow_ring.get(), D.dpad.x, D.dpad.y, ring_half);
  Quad(dl, a.knob.get(), D.dpad.x + g_knob_x * k, D.dpad.y + g_knob_y * k, kKnobRatio * D.dpad.r / kRingFill);

  // Jump: the ring and the knob shrink to 92% while pressed, and the yellow ring shows.
  const float action_half = D.action.r / kRingFill * g_jump_scale;
  Quad(dl, a.action_ring.get(), D.action.x, D.action.y, action_half);
  if (action_held) Quad(dl, a.yellow_ring.get(), D.action.x, D.action.y, action_half);
  Quad(dl, a.knob.get(), D.action.x, D.action.y, kKnobRatio * D.action.r / kRingFill * g_jump_scale);

  // BACK: the ring with its label; the yellow ring while it is pressed.
  const float back_half = D.back.r / kRingFill;
  Quad(dl, a.action_ring.get(), D.back.x, D.back.y, back_half);
  if (back_held) Quad(dl, a.yellow_ring.get(), D.back.x, D.back.y, back_half);

  // MENU: the same ring as BACK, with its label.
  Quad(dl, a.action_ring.get(), D.menu.x, D.menu.y, D.menu.r / kRingFill);

  // X and Y: the same ring, yellow while held.
  const bool x_held = (g_sent_buttons & (1u << SDL_GAMEPAD_BUTTON_WEST)) != 0;
  const bool y_held = (g_sent_buttons & (1u << SDL_GAMEPAD_BUTTON_NORTH)) != 0;
  Quad(dl, a.action_ring.get(), D.x_btn.x, D.x_btn.y, D.x_btn.r / kRingFill);
  if (x_held) Quad(dl, a.yellow_ring.get(), D.x_btn.x, D.x_btn.y, D.x_btn.r / kRingFill);
  Quad(dl, a.action_ring.get(), D.y_btn.x, D.y_btn.y, D.y_btn.r / kRingFill);
  if (y_held) Quad(dl, a.yellow_ring.get(), D.y_btn.x, D.y_btn.y, D.y_btn.r / kRingFill);

  // Pause.
  Quad(dl, a.pause.get(), D.pause.x, D.pause.y, D.pause.r / kPauseFill);
}

void DrawLabels(const Layout& D, float k) {
  ImGui::PushFont(nullptr, ImGui::GetStyle().FontSizeBase * 1.6f * k);
  const ImVec2 ts = ImGui::CalcTextSize("BACK");
  ImGui::GetBackgroundDrawList()->AddText(ImVec2(D.back.x - ts.x * 0.5f, D.back.y - ts.y * 0.5f),
                                          IM_COL32(255, 255, 255, 230), "BACK");
  const ImVec2 ms = ImGui::CalcTextSize("MENU");
  ImGui::GetBackgroundDrawList()->AddText(ImVec2(D.menu.x - ms.x * 0.5f, D.menu.y - ms.y * 0.5f),
                                          IM_COL32(255, 255, 255, 230), "MENU");
  const ImVec2 xs = ImGui::CalcTextSize("X");
  ImGui::GetBackgroundDrawList()->AddText(ImVec2(D.x_btn.x - xs.x * 0.5f, D.x_btn.y - xs.y * 0.5f),
                                          IM_COL32(255, 255, 255, 230), "X");
  const ImVec2 ys = ImGui::CalcTextSize("Y");
  ImGui::GetBackgroundDrawList()->AddText(ImVec2(D.y_btn.x - ys.x * 0.5f, D.y_btn.y - ys.y * 0.5f),
                                          IM_COL32(255, 255, 255, 230), "Y");
  ImGui::PopFont();
}

void DrawPlain(ImDrawList* dl, const Layout& D, float k) {
  const ImU32 fill = IM_COL32(255, 255, 255, 40);
  const ImU32 fill_on = IM_COL32(255, 255, 255, 120);
  const ImU32 edge = IM_COL32(255, 255, 255, 150);
  const bool dpad_held = (g_sent_buttons & kDpadBits) != 0 || g_sent_lx != 0 || g_sent_ly != 0;
  const bool action_held = (g_sent_buttons & (1u << SDL_GAMEPAD_BUTTON_SOUTH)) != 0;
  const bool back_held = (g_sent_buttons & kBackBits) != 0;
  dl->AddCircleFilled(ImVec2(D.dpad.x, D.dpad.y), D.dpad.r, dpad_held ? fill_on : fill, 64);
  dl->AddCircle(ImVec2(D.dpad.x, D.dpad.y), D.dpad.r, edge, 64, 3.0f);
  dl->AddCircleFilled(ImVec2(D.action.x, D.action.y), D.action.r, action_held ? fill_on : fill, 64);
  dl->AddCircle(ImVec2(D.action.x, D.action.y), D.action.r, edge, 64, 3.0f);
  dl->AddCircleFilled(ImVec2(D.back.x, D.back.y), D.back.r, back_held ? fill_on : fill, 48);
  dl->AddCircle(ImVec2(D.back.x, D.back.y), D.back.r, edge, 48, 2.5f);
  dl->AddCircleFilled(ImVec2(D.menu.x, D.menu.y), D.menu.r, fill, 48);
  dl->AddCircle(ImVec2(D.menu.x, D.menu.y), D.menu.r, edge, 48, 2.5f);
  const bool x_held = (g_sent_buttons & (1u << SDL_GAMEPAD_BUTTON_WEST)) != 0;
  const bool y_held = (g_sent_buttons & (1u << SDL_GAMEPAD_BUTTON_NORTH)) != 0;
  dl->AddCircleFilled(ImVec2(D.x_btn.x, D.x_btn.y), D.x_btn.r, x_held ? fill_on : fill, 48);
  dl->AddCircle(ImVec2(D.x_btn.x, D.x_btn.y), D.x_btn.r, edge, 48, 2.5f);
  dl->AddCircleFilled(ImVec2(D.y_btn.x, D.y_btn.y), D.y_btn.r, y_held ? fill_on : fill, 48);
  dl->AddCircle(ImVec2(D.y_btn.x, D.y_btn.y), D.y_btn.r, edge, 48, 2.5f);
  dl->AddRect(ImVec2(D.pause.x - D.pause.r, D.pause.y - D.pause.r), ImVec2(D.pause.x + D.pause.r, D.pause.y + D.pause.r),
              edge, 4.0f, 0, 2.0f);
  (void)k;
}

class TouchListener final : public rex::ui::WindowInputListener {
 public:
  explicit TouchListener(rex::ui::Window* window) : window_(window) {}

  void OnTouchEvent(rex::ui::TouchEvent& e) override {
    const auto now = Clock::now();
    const Layout L = MakeLayout(float(window_->GetActualPhysicalWidth()), float(window_->GetActualPhysicalHeight()));
    if (L.w <= 0.0f || L.h <= 0.0f) return;

    const uint32_t id = e.pointer_id();
    const float x = e.x();
    const float y = e.y();
    const rex::ui::TouchEvent::Action action = e.action();

    if (s4::MenuOpen()) {
      // The port menu is up: its windows get the touches. BACK or MENU closes it; the pad lets go of
      // whatever it held.
      if (action == rex::ui::TouchEvent::Action::kDown) {
        const Area area = HitTest(L, x, y);
        if (area == Area::kBack || area == Area::kMenu) {
          REXLOG_INFO("[pad] {} con el menu abierto: lo cierra", area == Area::kMenu ? "MENU" : "BACK");
          s4::ToggleMenu();
        }
      }
      g_pointers.clear();
      Sync(L, now);
      return;
    }

    switch (action) {
      case rex::ui::TouchEvent::Action::kDown: {
        const Area area = HitTest(L, x, y);
        REXLOG_INFO("[pad] baja id {} zona {} en {:.0f},{:.0f} (pantalla {:.0f}x{:.0f})", id,
                    static_cast<int>(area), x, y, L.w, L.h);
        if (area == Area::kMenu) {
          // A tap opens the port menu at once: no hold needed, and no pad state to keep.
          REXLOG_INFO("[pad] boton MENU: menu del puerto");
          s4::ToggleMenu();
          break;
        }
        if (area != Area::kNone && g_pointers.size() < kMaxPointers) {
          Pointer p;
          p.id = id;
          p.area = area;
          p.x = x;
          p.y = y;
          p.down = now;
          g_pointers.push_back(p);
        }
        break;
      }
      case rex::ui::TouchEvent::Action::kMove:
        for (Pointer& p : g_pointers) {
          if (p.id == id) {
            p.x = x;
            p.y = y;
          }
        }
        break;
      case rex::ui::TouchEvent::Action::kUp:
      case rex::ui::TouchEvent::Action::kCancel: {
        auto it = std::find_if(g_pointers.begin(), g_pointers.end(), [id](const Pointer& p) { return p.id == id; });
        if (it != g_pointers.end()) {
          const bool released = action == rex::ui::TouchEvent::Action::kUp;
          if (it->area == Area::kPause && !it->long_fired && released && now - it->down < kTapMax) {
            g_pulse_until = now + kStartPulse;
            REXLOG_INFO("[pad] pausa: START (toque corto)");
          }
          if (it->area == Area::kBack && released) {
            g_back_until = now + kBackPulse;
            REXLOG_INFO("[pad] BACK (y B) al soltar");
          }
          g_pointers.erase(it);
        }
        break;
      }
    }
    Sync(L, now);
  }

 private:
  rex::ui::Window* window_;
};

class PadDialog final : public rex::ui::ImGuiDialog {
 public:
  explicit PadDialog(rex::ui::ImGuiDrawer* drawer) : ImGuiDialog(drawer) {}

 protected:
  // Dialogs retain themselves; this one lives as long as the app.
  void OnDraw(ImGuiIO& io) override {
    if (++g_frames < kAttachDelayFrames) return;
    if (!g_window) return;
    // The same physical size the touches use, so the drawn pad is where the touches land.
    const float pw = float(g_window->GetActualPhysicalWidth());
    const float ph = float(g_window->GetActualPhysicalHeight());
    if (pw <= 0.0f || ph <= 0.0f) return;
    const Layout L = MakeLayout(pw, ph);
    const auto now = Clock::now();
    CheckHold(now);
    Sync(L, now);  // also lets go of the pad while the port menu is up

    // Ease the knob and the jump button toward their targets (as the C# port does).
    const float travel = kStickTravel * L.dpad.r;
    g_knob_x += (g_sent_lx / 32767.0f * travel - g_knob_x) * kKnobLerp;
    g_knob_y += (g_sent_ly / 32767.0f * travel - g_knob_y) * kKnobLerp;
    const float jump_target = (g_sent_buttons & (1u << SDL_GAMEPAD_BUTTON_SOUTH)) ? kJumpPressScale : 1.0f;
    g_jump_scale += (jump_target - g_jump_scale) * kJumpLerp;

    if (s4::MenuOpen()) return;

    EnsureArt();
    ImDrawList* dl = ImGui::GetBackgroundDrawList();
    const float k = io.DisplaySize.x / pw;
    const Layout D = Scale(L, k);
    if (art().ready) {
      DrawArt(dl, D, k);
      DrawLabels(D, k);
    } else {
      DrawPlain(dl, D, k);
    }
  }
};

}  // namespace

void Register(rex::ui::Window* window, rex::ui::ImGuiDrawer* drawer, rex::ui::ImmediateDrawer* immediate) {
  static bool registered = false;
  if (registered) return;
  registered = true;
  g_window = window;
  g_immediate = immediate;
  // Both live as long as the app.
  auto* listener = new TouchListener(window);
  window->AddInputListener(listener, 0);
  new PadDialog(drawer);
}

}  // namespace s4::touch
