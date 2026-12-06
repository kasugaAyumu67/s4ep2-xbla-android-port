// S4ep1-nx (2026-12-05): view setup for the ultrawide work.
// sub_82488C98 writes the view setup into a fixed global, 0x824F1378 (r31 = 0x824F0000 + 4984):
// +32 = 1280, +36 = 720, +40 = 16/9. Readers of +40 include sub_8218FB58, the render pass that calls
// sub_821DAE18. This hook calls the original unchanged, then:
//  - s4_ultrawide_auto (default OFF since 2026-12-06, it broke levels): when the guest video mode (video_mode_width x video_mode_height) is wider
//    than 16:9, widens the 3D scene by itself: height stays 1080, width = 1080 x aspect, and the projection aspect
//    (+40) is the same ratio, so the image fills the screen without stretching. Nothing changes at 16:9 or narrower,
//    and nothing changes when the manual overrides below are set;
//  - logs the structure (floats, offsets 0 to 64) for the first calls, and a line every 600 calls (log only);
//  - if s4_aspect_override or s4_scene_width_override is not 0, writes them (manual values win over the automatic one).
#include <rex/cvar.h>
#include <rex/hook.h>
#include <rex/logging.h>
#include <rex/ppc/func.h>
#include <rex/system/xmemory.h>

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <string>

REXCVAR_DEFINE_BOOL(s4_setup_probe, false, "S4ep1-nx",
                    "Log only: dump the global view setup structure (0x824F1378) that sub_82488C98 fills, "
                    "for the ultrawide work.");

REXCVAR_DEFINE_BOOL(s4_ultrawide_auto, false, "S4ep1-nx",
                    "Widen the 3D view to the guest video mode when it is wider than 16:9 (default off: breaks camera limits; "
                    "use s4_scene_width_override instead). Scene height 1080, "
                    "width 1080 x video_mode_width / video_mode_height, aspect the same). Off = manual overrides only.");

REXCVAR_DEFINE_DOUBLE(s4_aspect_override, 0.0, "S4ep1-nx",
                      "Experiment: after each sub_82488C98, write this ratio into the view setup +40 (16:9 is "
                      "1.7778, 21:9 is 2.3333). 0 = off (default).");

REXCVAR_DEFINE_DOUBLE(s4_scene_width_override, 0.0, "S4ep1-nx",
                      "Experiment: after each sub_82488C98, write this width into the view setup +0 (the 3D scene "
                      "width; the game draws 1920x1080). Use with s4_aspect_override to draw a wider scene: for the "
                      "2772x1280 screen, width 2339 at height 1080 and aspect 2.165625. 0 = off (default).");

REX_EXTERN(__imp__sub_82488C98);

namespace {

constexpr uint32_t kViewSetup = 0x824F1378u;
constexpr uint32_t kFullDumpCalls = 4;
constexpr uint32_t kCountEvery = 600;
constexpr uint32_t kDumpBytes = 64;
// The game draws its 3D scene at this height; the width is what changes on a wider screen.
constexpr double kSceneHeight = 1080.0;
constexpr double kBaseAspect = 16.0 / 9.0;
// Widest view the automatic mode draws (about 21:9 with a little extra). Wider screens are pillarboxed by the presenter.
constexpr double kMaxAspect = 2.5;

uint32_t g_calls = 0;
bool g_override_logged = false;
bool g_width_logged = false;
bool g_auto_logged = false;

uint32_t BitsAt(uint8_t* base, uint32_t addr) {
  return uint32_t(*rex::memory::GuestPtr<rex::be_u32*>(base, addr));
}

float FloatAt(uint8_t* base, uint32_t addr) {
  const uint32_t bits = BitsAt(base, addr);
  float value;
  std::memcpy(&value, &bits, sizeof(value));
  return value;
}

void SetBitsAt(uint8_t* base, uint32_t addr, uint32_t bits) {
  *rex::memory::GuestPtr<rex::be_u32*>(base, addr) = bits;
}

void SetFloatAt(uint8_t* base, uint32_t addr, float value) {
  uint32_t bits;
  std::memcpy(&bits, &value, sizeof(bits));
  SetBitsAt(base, addr, bits);
}

// Reads the guest video mode the game boots with. Returns false unless both sizes are set in the config,
// so the default 1280x720 never triggers the widening.
bool GuestVideoMode(double& width, double& height) {
  if (!rex::cvar::HasNonDefaultValue("video_mode_width") || !rex::cvar::HasNonDefaultValue("video_mode_height"))
    return false;
  width = std::atof(rex::cvar::GetFlagByName("video_mode_width").c_str());
  height = std::atof(rex::cvar::GetFlagByName("video_mode_height").c_str());
  return width > 0.0 && height > 0.0;
}

// The automatic scene width for a guest video mode wider than 16:9, or 0 when there is nothing to widen.
double AutoSceneWidth() {
  if (!REXCVAR_GET(s4_ultrawide_auto))
    return 0.0;
  double mode_width = 0.0, mode_height = 0.0;
  if (!GuestVideoMode(mode_width, mode_height))
    return 0.0;
  const double aspect = std::min(mode_width / mode_height, kMaxAspect);
  if (aspect <= kBaseAspect + 1e-3)
    return 0.0;
  return kSceneHeight * aspect;
}

}  // namespace

REX_HOOK_RAW(sub_82488C98) {
  __imp__sub_82488C98(ctx, base);

  ++g_calls;
  double override_ratio = REXCVAR_GET(s4_aspect_override);
  double override_width = REXCVAR_GET(s4_scene_width_override);
  // Manual overrides win. Without them, the automatic widening applies on a screen wider than 16:9.
  if (override_width == 0.0 && override_ratio == 0.0) {
    const double auto_width = AutoSceneWidth();
    if (auto_width != 0.0) {
      override_width = auto_width;
      override_ratio = auto_width / kSceneHeight;
      if (!g_auto_logged) {
        g_auto_logged = true;
        REXLOG_INFO("[setup probe] automatic ultrawide: scene {:.6g}x{:.6g}, aspect {:.6g}", override_width,
                    kSceneHeight, override_ratio);
      }
    }
  }
  if (override_width != 0.0) {
    const float width = float(override_width);
    SetFloatAt(base, kViewSetup + 0, width);
    // The projection's aspect is computed from +8 / +12 (sub_82489E70: aspect = +8 / +12), so the width goes there too.
    SetFloatAt(base, kViewSetup + 8, width);
    if (!g_width_logged) {
      g_width_logged = true;
      REXLOG_INFO("[setup probe] scene width set: +0 and +8 = {:.6g} after sub_82488C98", width);
    }
  }
  if (override_ratio != 0.0) {
    const float ratio = float(override_ratio);
    SetFloatAt(base, kViewSetup + 40, ratio);
    if (!g_override_logged) {
      g_override_logged = true;
      REXLOG_INFO("[setup probe] aspect set: +40 = {:.6g} after sub_82488C98", ratio);
    }
  }

  if (!REXCVAR_GET(s4_setup_probe))
    return;
  if (g_calls <= kFullDumpCalls) {
    REXLOG_INFO("[setup probe] call #{}: view setup at {:#010x}", g_calls, kViewSetup);
    for (uint32_t off = 0; off < kDumpBytes; off += 4) {
      REXLOG_INFO("[setup probe]   +{:2d}: {:12.6g}  (bits {:#010x})", off, FloatAt(base, kViewSetup + off),
                  BitsAt(base, kViewSetup + off));
    }
  } else if (g_calls % kCountEvery == 0) {
    REXLOG_INFO("[setup probe] {} calls so far: +32 = {:.6g}, +36 = {:.6g}, +40 = {:.6g}", g_calls,
                FloatAt(base, kViewSetup + 32), FloatAt(base, kViewSetup + 36), FloatAt(base, kViewSetup + 40));
  }
}
