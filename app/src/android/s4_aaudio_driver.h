// S4ep1-nx (Android, 2026-12-03): the game's audio goes to AAudio directly, not through SDL's audio stream.
//
// Why: the SDL driver takes frames_mutex_ in its device callback and does the conversion inside that lock, while the
// game's audio worker takes the same mutex in SubmitFrame. Every time the game held it, the device callback waited, and
// that wait is a gap in the sound. This driver has one producer (SubmitFrame, the game's audio worker) and one consumer
// (the AAudio callback), joined by a ring of atomic indices, so neither side ever waits for the other. The pacing is the
// same as the SDL driver's: one semaphore permit per 256 sample frames the device consumes, plus a top-up that keeps a
// few blocks queued ahead after a gap.
//
// If AAudio cannot open or start, the system falls back to the SDL driver that the SDK already has.
// Switch it off with s4_android_aaudio = false in sonic4.toml.
#pragma once

#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <mutex>
#include <thread>

#include <aaudio/AAudio.h>

#include <rex/audio/audio_driver.h>
#include <rex/audio/audio_system.h>
#include <rex/thread.h>

namespace rex {
struct RuntimeConfig;
}

namespace s4::audio {

class S4AAudioDriver final : public rex::audio::AudioDriver {
 public:
  S4AAudioDriver(rex::memory::Memory* memory, rex::thread::Semaphore* semaphore);
  ~S4AAudioDriver() override;

  bool Initialize();
  void Shutdown();

  void SubmitFrame(uint32_t frame_ptr) override;

 private:
  static aaudio_data_callback_result_t DataCallback(AAudioStream* stream, void* user_data, void* audio_data,
                                                    int32_t num_frames);
  static void ErrorCallback(AAudioStream* stream, void* user_data, aaudio_result_t error);

  // Device side, on AAudio's own thread only.
  void Pull(float* out, int32_t frames);
  void TopUpPermits(size_t read_after);
  // audio_android_pace: a clock thread releases the permits (one per 5.33 ms), the device queue only guards the drift.
  void PacerLoop();
  void WaitForQueueRoom();
  void LogWindow(std::chrono::steady_clock::time_point now);

  bool OpenStream();
  void CloseStream();

  // One game audio frame: 256 sample frames of stereo output = 512 floats.
  static constexpr size_t kChannelSamples = 256;
  static constexpr size_t kOutChannels = 2;
  static constexpr size_t kBlockFloats = kChannelSamples * kOutChannels;
  // Ring of 64 blocks (the SDK's kMaximumQueuedFrames). A power of two, so the index is masked and a block never
  // crosses the end of the ring.
  static constexpr size_t kRingFloats = 64 * kBlockFloats;
  static constexpr size_t kRingMask = kRingFloats - 1;
  static_assert((kRingFloats & (kRingFloats - 1)) == 0, "ring size must be a power of two");

  rex::thread::Semaphore* semaphore_ = nullptr;
  AAudioStream* stream_ = nullptr;
  std::atomic<bool> running_{false};

  std::unique_ptr<float[]> ring_;
  // Producer writes write_, consumer writes read_. Each is monotonic and masked only when indexing.
  alignas(64) std::atomic<size_t> write_{0};
  alignas(64) std::atomic<size_t> read_{0};
  // Permits in the semaphore that SubmitFrame has not yet used: initial_permits() at start, then what TopUpPermits
  // releases, less one per SubmitFrame. Starts from the real count, so the target is held exactly.
  std::atomic<int32_t> permits_outstanding_{0};
  // S4ep1-nx (Android, 2026-12-04): the device's last pull (steady_clock ns, 0 = none yet), and the time the producer
  // spent waiting for room in the queue since the last 10 s line (us). Read by SubmitFrame and LogWindow.
  std::atomic<int64_t> last_pull_ns_{0};
  std::atomic<uint64_t> room_wait_us_{0};

  // Consumer-only state.
  // Sample frames the device took that do not make a whole block yet. Used only when audio_target_depth is 0 (off), where
  // each block played releases one permit; with the target on, the deficit alone does the job (TopUpPermits).
  size_t consumed_frames_ = 0;
  float last_sample_[kOutChannels] = {};
  uint32_t silent_frames_ = 0;  // silent sample frames in a row (the fade-out runs over this many)
  uint32_t fade_in_left_ = 0;   // sample frames of the fade-in still to apply
  bool silent_ = true;
  bool priority_tried_ = false;

  // 10 s window for the log line (consumer only).
  struct Window {
    uint64_t callbacks = 0;
    uint64_t silent_frames = 0;
    uint64_t frames = 0;
    int64_t max_gap_us = 0;
    size_t min_queue = SIZE_MAX;
    size_t max_queue = 0;
    uint64_t released = 0;
  };
  Window window_;
  std::chrono::steady_clock::time_point last_callback_{};
  std::chrono::steady_clock::time_point window_start_{};

  // AAUDIO_ERROR_DISCONNECTED (headphones, Bluetooth): AAudio does not allow closing or reopening the stream from its
  // own error callback, so the reopen runs on this thread. The ring survives the reopen.
  // Clock pacer (audio_android_pace, on by default). false = the top-up on the device's pulls.
  std::atomic<bool> pace_on_{false};
  std::thread pacer_thread_;
  std::atomic<uint64_t> pace_mixes_{0}, pace_skips_{0}, pace_restarts_{0};
  std::thread reopen_thread_;
  std::atomic<bool> reopening_{false};
  // Control path only (open, close, reopen). The data callback never takes it.
  std::mutex control_;
};

class S4AAudioSystem final : public rex::audio::AudioSystem {
 public:
  explicit S4AAudioSystem(rex::runtime::FunctionDispatcher* function_dispatcher);
  ~S4AAudioSystem() override;

  rex::X_STATUS CreateDriver(size_t index, rex::thread::Semaphore* semaphore,
                             rex::audio::AudioDriver** out_driver) override;
  void DestroyDriver(rex::audio::AudioDriver* driver) override;
};

// Called from the app's OnPreSetup: points the runtime's audio factory at this driver when s4_android_aaudio is on.
void ConfigureAudioBackend(rex::RuntimeConfig& config);

}  // namespace s4::audio
