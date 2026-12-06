// S4ep1-nx: the start-up pipeline progress, read by the Android "Compiling shaders" screen.
#include <rex/graphics/shader_prewarm_progress.h>

#include <atomic>

namespace rex::graphics {

namespace {
std::atomic<uint8_t> g_phase{static_cast<uint8_t>(PrewarmPhase::kIdle)};
std::atomic<uint32_t> g_done{0};
std::atomic<uint32_t> g_total{0};
}  // namespace

void PrewarmSetCompiling(uint32_t total) {
  g_total.store(total, std::memory_order_relaxed);
  g_done.store(0, std::memory_order_relaxed);
  g_phase.store(static_cast<uint8_t>(PrewarmPhase::kCompiling), std::memory_order_release);
}

void PrewarmStepDone() { g_done.fetch_add(1, std::memory_order_relaxed); }

void PrewarmSetDone() { g_phase.store(static_cast<uint8_t>(PrewarmPhase::kDone), std::memory_order_release); }

PrewarmProgress GetPrewarmProgress() {
  PrewarmProgress p;
  p.phase = static_cast<PrewarmPhase>(g_phase.load(std::memory_order_acquire));
  p.done = g_done.load(std::memory_order_relaxed);
  p.total = g_total.load(std::memory_order_relaxed);
  return p;
}

}  // namespace rex::graphics
