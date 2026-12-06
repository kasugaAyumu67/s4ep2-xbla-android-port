#pragma once
#include <rex/audio/audio_driver.h>
#include <rex/thread.h>
namespace rex::audio::sdl {
class SDLAudioDriver : public AudioDriver { public:
  SDLAudioDriver(memory::Memory* m, rex::thread::Semaphore* s) : AudioDriver(m) {}
  bool Initialize() { return false; }
  void SubmitFrame(uint32_t) override {}
  void Shutdown() {} };
}
