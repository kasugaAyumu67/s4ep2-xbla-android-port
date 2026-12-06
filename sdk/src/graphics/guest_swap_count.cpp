// S4ep1-nx: the guest swap count, read by the Android FPS counter (app/src/android/s4_fps_android.cpp).
//
// Compiled into rexcore, not into the rexgpu-xenos plugin: the app links rexruntime, and the plugin's symbols are hidden.
#include <atomic>
#include <cstdint>

#include <rex/graphics/command_processor.h>

namespace rex::graphics {

namespace {
std::atomic<uint64_t> g_guest_swap_count{0};
std::atomic<uint64_t> g_memexport_skips{0};
}  // namespace

void NoteGuestSwap() { g_guest_swap_count.fetch_add(1, std::memory_order_relaxed); }

uint64_t GuestSwapCount() { return g_guest_swap_count.load(std::memory_order_relaxed); }

// Vertex memexport draws skipped because the device lacks vertexPipelineStoresAndAtomics (Mali; Android only).
void NoteMemexportSkip() { g_memexport_skips.fetch_add(1, std::memory_order_relaxed); }
uint64_t MemexportSkipCount() { return g_memexport_skips.load(std::memory_order_relaxed); }

}  // namespace rex::graphics
