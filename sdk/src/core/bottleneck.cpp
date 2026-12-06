// S4ep1-nx (2026-12-03): the shared stage counters, see include/rex/bottleneck.h.
#include <rex/bottleneck.h>

#include <atomic>

namespace rex::bottleneck {

namespace {
std::atomic<uint64_t> g_stages[static_cast<uint32_t>(Stage::kCount)] = {};
}  // namespace

void Add(Stage stage, uint64_t value) {
  g_stages[static_cast<uint32_t>(stage)].fetch_add(value, std::memory_order_relaxed);
}

void TakeAll(uint64_t out[static_cast<uint32_t>(Stage::kCount)]) {
  for (uint32_t i = 0; i < static_cast<uint32_t>(Stage::kCount); ++i) {
    out[i] = g_stages[i].exchange(0, std::memory_order_relaxed);
  }
}

}  // namespace rex::bottleneck
