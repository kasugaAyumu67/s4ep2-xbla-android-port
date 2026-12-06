// S4ep1-nx (2026-12-05): viewport probe for the ultrawide work. Log only.
// Hooks sub_821DAE18, the function that reads the 1280, 720 and 1.0 constants of the image at 0x8200076C and
// writes them into a frame structure, and calls the original unchanged. It logs each new return address (the
// caller, from ctx.lr) once, and a count every 600 calls, so the next step can see which subsystem sets the
// 1280x720 viewport and how often. If the caller shows as 0, the codegen dropped the LR store; the log says so.
#include <rex/cvar.h>
#include <rex/hook.h>
#include <rex/logging.h>
#include <rex/ppc/func.h>

#include <cstdint>
#include <mutex>

REXCVAR_DEFINE_BOOL(s4_viewport_probe, false, "S4ep1-nx",
                    "Log only: log the callers of sub_821DAE18 (the 1280x720 viewport setup) for the ultrawide work. "
                    "The original runs unchanged.");

REX_EXTERN(__imp__sub_821DAE18);

namespace {

constexpr int kMaxCallers = 64;
constexpr uint32_t kCountEvery = 600;

std::mutex g_mutex;
uint32_t g_callers[kMaxCallers];
uint32_t g_counts[kMaxCallers];
int g_caller_count = 0;
uint32_t g_calls = 0;
bool g_lr_zero_logged = false;

}  // namespace

REX_HOOK_RAW(sub_821DAE18) {
  if (REXCVAR_GET(s4_viewport_probe)) {
    const uint32_t lr = uint32_t(ctx.lr);
    std::lock_guard<std::mutex> lock(g_mutex);
    ++g_calls;
    if (lr == 0 && !g_lr_zero_logged) {
      g_lr_zero_logged = true;
      REXLOG_INFO("[viewport probe] ctx.lr is 0 on the call: the codegen dropped the return address store, "
                  "so the callers cannot be told apart");
    }
    int slot = -1;
    for (int i = 0; i < g_caller_count; ++i) {
      if (g_callers[i] == lr) {
        slot = i;
        break;
      }
    }
    if (slot < 0 && g_caller_count < kMaxCallers) {
      slot = g_caller_count++;
      g_callers[slot] = lr;
      g_counts[slot] = 0;
      REXLOG_INFO("[viewport probe] new caller {:#010x} (call #{})", lr, g_calls);
    }
    if (slot >= 0)
      ++g_counts[slot];
    if (g_calls % kCountEvery == 0) {
      REXLOG_INFO("[viewport probe] {} calls so far, {} callers:", g_calls, g_caller_count);
      for (int i = 0; i < g_caller_count; ++i)
        REXLOG_INFO("[viewport probe]   {:#010x}: {} calls", g_callers[i], g_counts[i]);
    }
  }
  __imp__sub_821DAE18(ctx, base);
}
