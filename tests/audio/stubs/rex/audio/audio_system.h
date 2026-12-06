// Test stub (tests/audio): the audio system base and the runtime types the driver's factory uses. Real:
// sdk/include/rex/audio/audio_system.h and rex/runtime.h.
#pragma once
#include <cstddef>
#include <memory>
#include <rex/memory.h>
#include <rex/thread.h>
namespace rex {
struct X_STATUS {
  explicit X_STATUS(unsigned v) : value(v) {}
  unsigned value;
};
namespace runtime {
class FunctionDispatcher {};
}
namespace system {
class IAudioSystem {
 public:
  virtual ~IAudioSystem() = default;
};
}  // namespace system
namespace audio {
class AudioDriver;
class AudioSystem : public system::IAudioSystem {
 public:
  explicit AudioSystem(runtime::FunctionDispatcher* fd) : memory_(nullptr), function_dispatcher_(fd) {}
  virtual X_STATUS CreateDriver(size_t index, rex::thread::Semaphore* semaphore, AudioDriver** out_driver) = 0;
  virtual void DestroyDriver(AudioDriver* driver) = 0;
 protected:
  memory::Memory* memory_;
  runtime::FunctionDispatcher* function_dispatcher_;
};
}  // namespace audio
}  // namespace rex
