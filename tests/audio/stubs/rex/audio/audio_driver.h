// Test stub (tests/audio): the base class the driver derives from. Real: sdk/include/rex/audio/audio_driver.h.
// initial_permits and SetPendingInitialPermits mirror the SDK: AudioSystem::RegisterClient sets the pending value
// before CreateDriver, and the next driver takes it.
#pragma once
#include <atomic>
#include <cstdint>
#include <rex/memory.h>
#include <rex/thread.h>
namespace rex::audio {
namespace detail {
inline std::atomic<uint32_t>& PendingInitialPermits() {
  static std::atomic<uint32_t> pending{0};
  return pending;
}
}  // namespace detail
class AudioDriver {
 public:
  explicit AudioDriver(memory::Memory* memory)
      : memory_(memory), initial_permits_(detail::PendingInitialPermits().exchange(0)) {}
  virtual ~AudioDriver() = default;
  virtual void SubmitFrame(uint32_t frame_ptr) = 0;
  uint32_t initial_permits() const { return initial_permits_; }
  static void SetPendingInitialPermits(uint32_t count) { detail::PendingInitialPermits().store(count); }
 protected:
  memory::Memory* memory_;
  uint32_t initial_permits_ = 0;
};
}  // namespace rex::audio
