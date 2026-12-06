// S4ep1-nx (2026-12-06): struct probe for the Splash Hill camera bug, and the ultrawide logic width.
// Hooks the functions that read the view setup structure (0x824F1378, written by sub_82488C98) or set the 1280x720
// viewport, and logs their inputs (r3, f1 to f4) and the structure's width, height and aspect at each call (log only
// with s4_struct_probe = true).
// Ultrawide (S4ep1-nx, 2026-12-06): while the view is wider than 16:9, the readers in s4_ultrawide_logic_mask see the
// 16:9 values (+0 = +8 = 1920, +40 = 16/9) during their call, so their camera limits, positions and loading ranges stay
// those of the 16:9 game. The projection (sub_82489E70, which sub_82494268 calls) and the render pass (sub_8218FB58)
// keep the wide values, so the picture gets the extra width on each side.
#include <rex/cvar.h>
#include <rex/hook.h>
#include <rex/logging.h>
#include <rex/ppc/func.h>
#include <rex/system/xmemory.h>

#include <cstdint>
#include <cstring>

REXCVAR_DEFINE_BOOL(s4_struct_probe, false, "S4ep1-nx",
                    "Log only: log the inputs and the view setup structure (+0 width, +4 height, +40 aspect) of the "
                    "functions that read it and of the 1280x720 viewport setup, for the Splash Hill camera bug.");

REXCVAR_DEFINE_INT32(s4_ultrawide_logic_mask, 0xFF, "S4ep1-nx",
                     "Ultrawide: which readers of the view setup get the 16:9 values (+0, +8 = 1920, +40 = 16/9) during "
                     "their call while the view is wider. Bit 0 sub_82190270, 1 sub_82191200, 2 sub_82491F20, 3 "
                     "sub_82492198, 4 sub_82492320, 5 sub_824986E0, 6 sub_82154968, 7 sub_8215B778. 0 = none, 0xFF = all.");

REX_EXTERN(__imp__sub_8218FB58);
REX_EXTERN(__imp__sub_82190270);
REX_EXTERN(__imp__sub_82191200);
REX_EXTERN(__imp__sub_82491F20);
REX_EXTERN(__imp__sub_82492198);
REX_EXTERN(__imp__sub_82492320);
REX_EXTERN(__imp__sub_824986E0);
REX_EXTERN(__imp__sub_82489E70);
REX_EXTERN(__imp__sub_82494268);
REX_EXTERN(__imp__sub_82154968);
REX_EXTERN(__imp__sub_8215B778);

namespace {

constexpr uint32_t kViewSetup = 0x824F1378u;
constexpr uint32_t kCountEvery = 600;
constexpr uint32_t kFullLogCalls = 3;

float FloatAtBase(uint8_t* base, uint32_t addr) {
  const uint32_t bits = uint32_t(*rex::memory::GuestPtr<rex::be_u32*>(base, addr));
  float value;
  std::memcpy(&value, &bits, sizeof(value));
  return value;
}

// Logs one call of 'name': the arguments in the registers at entry and the view setup structure.
template <typename Ctx>
void LogCall(const char* name, uint32_t& calls, Ctx& ctx, uint8_t* base) {
  ++calls;
  if (calls > kFullLogCalls && calls % kCountEvery != 0)
    return;
  REXLOG_INFO("[struct probe] {} call #{}: r3={:#010x} r4={:#010x} f1={:.6g} f2={:.6g} f3={:.6g} f4={:.6g} | "
              "view +0={:.6g} +4={:.6g} +8={:.6g} +40={:.6g}",
              name, calls, uint32_t(ctx.r3.u32), uint32_t(ctx.r4.u32), float(ctx.f1.f64), float(ctx.f2.f64),
              float(ctx.f3.f64), float(ctx.f4.f64), FloatAtBase(base, kViewSetup + 0),
              FloatAtBase(base, kViewSetup + 4), FloatAtBase(base, kViewSetup + 8),
              FloatAtBase(base, kViewSetup + 40));
}

uint32_t g_calls_render = 0, g_calls_190270 = 0, g_calls_191200 = 0, g_calls_491f20 = 0, g_calls_492198 = 0,
         g_calls_492320 = 0, g_calls_4986e0 = 0, g_calls_489e70 = 0, g_calls_494268 = 0, g_calls_154968 = 0,
         g_calls_15b778 = 0;


// The 16:9 values the readers see: the game's own 1920x1080 scene with its 16:9 aspect.
constexpr float kLogicWidth = 1920.0f;
constexpr float kLogicAspect = 16.0f / 9.0f;

uint32_t BitsAtBase(uint8_t* base, uint32_t addr) {
  return uint32_t(*rex::memory::GuestPtr<rex::be_u32*>(base, addr));
}

void SetBitsAtBase(uint8_t* base, uint32_t addr, uint32_t bits) {
  *rex::memory::GuestPtr<rex::be_u32*>(base, addr) = bits;
}

uint32_t FloatBits(float value) {
  uint32_t bits;
  std::memcpy(&bits, &value, sizeof(bits));
  return bits;
}

// While alive, the structure holds the 16:9 values if the view is wider than 16:9 and the reader's bit is on. The
// destructor puts back the values the game wrote. Only the calling thread's reader sees the change; another thread
// that reads the structure at the same time sees it too (the game's threads read it without a lock).
class LogicWidthScope {
 public:
  LogicWidthScope(uint8_t* base, uint32_t bit) : base_(base) {
    if (!(uint32_t(REXCVAR_GET(s4_ultrawide_logic_mask)) & bit)) return;
    const float width = FloatAtBase(base, kViewSetup + 0);
    if (!(width > kLogicWidth + 0.5f)) return;
    saved_[0] = BitsAtBase(base, kViewSetup + 0);
    saved_[1] = BitsAtBase(base, kViewSetup + 8);
    saved_[2] = BitsAtBase(base, kViewSetup + 40);
    SetBitsAtBase(base, kViewSetup + 0, FloatBits(kLogicWidth));
    SetBitsAtBase(base, kViewSetup + 8, FloatBits(kLogicWidth));
    SetBitsAtBase(base, kViewSetup + 40, FloatBits(kLogicAspect));
    active_ = true;
  }
  ~LogicWidthScope() {
    if (!active_) return;
    SetBitsAtBase(base_, kViewSetup + 0, saved_[0]);
    SetBitsAtBase(base_, kViewSetup + 8, saved_[1]);
    SetBitsAtBase(base_, kViewSetup + 40, saved_[2]);
  }
  LogicWidthScope(const LogicWidthScope&) = delete;
  LogicWidthScope& operator=(const LogicWidthScope&) = delete;

 private:
  uint8_t* base_;
  uint32_t saved_[3] = {};
  bool active_ = false;
};

}  // namespace

REX_HOOK_RAW(sub_8218FB58) {
  if (REXCVAR_GET(s4_struct_probe)) LogCall("render pass sub_8218FB58", g_calls_render, ctx, base);
  __imp__sub_8218FB58(ctx, base);
}

REX_HOOK_RAW(sub_82190270) {
  if (REXCVAR_GET(s4_struct_probe)) LogCall("sub_82190270", g_calls_190270, ctx, base);
  {
    LogicWidthScope logic(base, 1u << 0);
    __imp__sub_82190270(ctx, base);
  }
}

REX_HOOK_RAW(sub_82191200) {
  if (REXCVAR_GET(s4_struct_probe)) LogCall("sub_82191200", g_calls_191200, ctx, base);
  {
    LogicWidthScope logic(base, 1u << 1);
    __imp__sub_82191200(ctx, base);
  }
}

REX_HOOK_RAW(sub_82491F20) {
  if (REXCVAR_GET(s4_struct_probe)) LogCall("sub_82491F20", g_calls_491f20, ctx, base);
  {
    LogicWidthScope logic(base, 1u << 2);
    __imp__sub_82491F20(ctx, base);
  }
}

REX_HOOK_RAW(sub_82492198) {
  if (REXCVAR_GET(s4_struct_probe)) LogCall("sub_82492198", g_calls_492198, ctx, base);
  {
    LogicWidthScope logic(base, 1u << 3);
    __imp__sub_82492198(ctx, base);
  }
}

REX_HOOK_RAW(sub_82492320) {
  if (REXCVAR_GET(s4_struct_probe)) LogCall("sub_82492320", g_calls_492320, ctx, base);
  {
    LogicWidthScope logic(base, 1u << 4);
    __imp__sub_82492320(ctx, base);
  }
}

REX_HOOK_RAW(sub_824986E0) {
  if (REXCVAR_GET(s4_struct_probe)) LogCall("sub_824986E0", g_calls_4986e0, ctx, base);
  {
    LogicWidthScope logic(base, 1u << 5);
    __imp__sub_824986E0(ctx, base);
  }
}

REX_HOOK_RAW(sub_82489E70) {
  if (REXCVAR_GET(s4_struct_probe)) LogCall("projection sub_82489E70", g_calls_489e70, ctx, base);
  __imp__sub_82489E70(ctx, base);
}

REX_HOOK_RAW(sub_82494268) {
  if (REXCVAR_GET(s4_struct_probe)) LogCall("sub_82494268", g_calls_494268, ctx, base);
  __imp__sub_82494268(ctx, base);
}

REX_HOOK_RAW(sub_82154968) {
  if (REXCVAR_GET(s4_struct_probe)) LogCall("sub_82154968", g_calls_154968, ctx, base);
  {
    LogicWidthScope logic(base, 1u << 6);
    __imp__sub_82154968(ctx, base);
  }
}

REX_HOOK_RAW(sub_8215B778) {
  if (REXCVAR_GET(s4_struct_probe)) LogCall("sub_8215B778", g_calls_15b778, ctx, base);
  {
    LogicWidthScope logic(base, 1u << 7);
    __imp__sub_8215B778(ctx, base);
  }
}
