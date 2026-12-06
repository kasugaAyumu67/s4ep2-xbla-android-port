// S4ep1-nx (Android, 2026-12-03): see s4_aaudio_driver.h for why this exists and how it is paced.
#include "android/s4_aaudio_driver.h"

#include "android/s4_audio_pace.h"

#include <algorithm>
#include <cerrno>
#include <chrono>
#include <cstring>
#include <thread>

#include <sys/resource.h>
#include <sys/types.h>
#include <unistd.h>

#include <rex/audio/conversion.h>
#include <rex/audio/downmix.h>
#include <rex/audio/sdl/sdl_audio_driver.h>
#include <rex/cvar.h>
#include <rex/logging.h>
#include <rex/runtime.h>

// Defined in the SDK's SDL audio driver and the audio system (Android defaults there).
// S4ep1-nx (Android, 2026-12-03): the AAudio buffer in bursts (Google's Oboe guide: two bursts is the usual low-latency
// setting). 0 = leave the device's default (about 85 ms here). It stays 0 until the callback gaps seen in the log (up to
// 63 ms) are gone: with a short buffer they would become audible dropouts.
REXCVAR_DEFINE_INT32(audio_android_buffer_bursts, 0, "Audio",
                     "Android: AAudio buffer size in bursts (2 = Google's recommended double buffer); 0 = the device default");
REXCVAR_DECLARE(bool, audio_mute);
REXCVAR_DECLARE(int32_t, audio_target_depth);
REXCVAR_DECLARE(int32_t, audio_underrun_fade_ms);
REXCVAR_DECLARE(bool, audio_android_low_latency);
REXCVAR_DECLARE(bool, audio_android_callback_nice);

// S4ep1-nx (Android, 2026-12-04): the queue was running at 41 to 51 blocks (about 220 to 270 ms) against an
// audio_target_depth of 20, on the 2026-12-03 log: the game's audio worker stays ahead of the device because the permit
// count does not track what is queued. The producer now waits, for at most 30 ms per block, while the queue holds
// audio_target_depth + this margin blocks, so the queue settles near the target. 0 = off (the old behaviour).
REXCVAR_DEFINE_INT32(audio_android_queue_margin, 0, "Audio",
                     "Android: blocks above audio_target_depth the game's audio may queue before its worker waits for "
                     "the device to take one (0 = no wait, as before). Default 0: on the 2026-12-04 log the worker waited "
                     "9000 ms per 10 s inside the guest audio callback and the game fell to 5-11 fps.");

// S4ep1-nx (Android, 2026-12-04): the clock pacer from the PS3 mixer (s4_audio_pace.h). The permits are released on a
// monotonic 5.33 ms cadence instead of on the device's pulls: a device that pulls two blocks at once turned the game's
// steady events into pairs (the PS3 build found the same, and a host test covers the rule). The device queue only guards
// the drift between the two clocks: skip a period above audio_target_depth-scale HI (6 blocks), restart the cadence below
// LO (2). On by default; when on, TopUpPermits does not release. Rollback: audio_android_pace = false in sonic4.toml.
REXCVAR_DEFINE_BOOL(audio_android_pace, true, "Audio",
                    "Android: the game's audio blocks are paced by a clock (ps3recomp rule, one per 5.33 ms) instead of by "
                    "the device's pulls. true (default since 2026-12-04, on the A/B test in tests/audio/test_pace.cpp: 300 pairs in 582 "
                    "blocks against 3 in 566). false = the top-up on the pulls, as before.");

REXCVAR_DEFINE_BOOL(s4_android_aaudio, true, "Audio",
                    "Android: the game's audio goes to AAudio directly, without SDL's audio stream (see "
                    "s4_aaudio_driver.h). Off = the SDL driver, as before.");

namespace s4::audio {

namespace {

constexpr uint32_t kSampleRate = 48000;

}  // namespace

S4AAudioDriver::S4AAudioDriver(rex::memory::Memory* memory, rex::thread::Semaphore* semaphore)
    : AudioDriver(memory), semaphore_(semaphore), ring_(new float[kRingFloats]()) {}

S4AAudioDriver::~S4AAudioDriver() {
  Shutdown();
}

bool S4AAudioDriver::OpenStream() {
  AAudioStreamBuilder* builder = nullptr;
  aaudio_result_t result = AAudio_createStreamBuilder(&builder);
  if (result != AAUDIO_OK || !builder) {
    REXLOG_ERROR("[aaudio] AAudio_createStreamBuilder failed: {}", AAudio_convertResultToText(result));
    return false;
  }

  const bool low_latency = REXCVAR_GET(audio_android_low_latency);
  AAudioStreamBuilder_setFormat(builder, AAUDIO_FORMAT_PCM_FLOAT);
  AAudioStreamBuilder_setChannelCount(builder, int32_t(kOutChannels));
  AAudioStreamBuilder_setSampleRate(builder, int32_t(kSampleRate));
  AAudioStreamBuilder_setDirection(builder, AAUDIO_DIRECTION_OUTPUT);
  AAudioStreamBuilder_setSharingMode(builder, AAUDIO_SHARING_MODE_SHARED);
  // Normal mode by default: the ring already keeps about 30 ms queued, so AAudio's bigger buffer costs little delay and
  // a short CPU hiccup in the game no longer becomes a gap in the sound.
  AAudioStreamBuilder_setPerformanceMode(
      builder, low_latency ? AAUDIO_PERFORMANCE_MODE_LOW_LATENCY : AAUDIO_PERFORMANCE_MODE_NONE);
  // One data callback per game audio block (256 sample frames), as BioShock 1 Android does, so every callback
  // takes exactly one block from the ring.
  AAudioStreamBuilder_setFramesPerDataCallback(builder, int32_t(kChannelSamples));
  // Games should declare their usage: the system then routes and sizes the stream for a game (Android docs,
  // Oboe low-latency guide: AAUDIO_USAGE_GAME).
  AAudioStreamBuilder_setUsage(builder, AAUDIO_USAGE_GAME);
  AAudioStreamBuilder_setContentType(builder, AAUDIO_CONTENT_TYPE_MUSIC);
  AAudioStreamBuilder_setDataCallback(builder, DataCallback, this);
  AAudioStreamBuilder_setErrorCallback(builder, ErrorCallback, this);

  result = AAudioStreamBuilder_openStream(builder, &stream_);
  AAudioStreamBuilder_delete(builder);
  if (result != AAUDIO_OK || !stream_) {
    REXLOG_ERROR("[aaudio] AAudioStreamBuilder_openStream failed: {}", AAudio_convertResultToText(result));
    stream_ = nullptr;
    return false;
  }

  const int32_t burst_frames = AAudioStream_getFramesPerBurst(stream_);
  const int32_t buffer_bursts = REXCVAR_GET(audio_android_buffer_bursts);
  if (buffer_bursts > 0 && burst_frames > 0) {
    const int32_t set = AAudioStream_setBufferSizeInFrames(stream_, buffer_bursts * burst_frames);
    REXLOG_INFO("[aaudio] buffer set to {} bursts of {} frames: result {}", buffer_bursts, burst_frames, set);
  }
  REXLOG_INFO("[aaudio] burst {} frames (one callback is {} frames)", burst_frames, kChannelSamples);

  result = AAudioStream_requestStart(stream_);
  if (result != AAUDIO_OK) {
    REXLOG_ERROR("[aaudio] AAudioStream_requestStart failed: {}", AAudio_convertResultToText(result));
    AAudioStream_close(stream_);
    stream_ = nullptr;
    return false;
  }

  // The rate and channels AAudio actually gave, not the ones asked for. The game's blocks are 48 kHz, 6 channels folded
  // to 2: if the stream runs at another rate, every sound plays at the wrong speed and pitch.
  const int32_t got_rate = AAudioStream_getSampleRate(stream_);
  const int32_t got_channels = AAudioStream_getChannelCount(stream_);
  REXLOG_INFO("[aaudio] stream started: asked {} Hz / {} ch, got {} Hz / {} ch, device buffer {} frames, performance {}",
              kSampleRate, kOutChannels, got_rate, got_channels, AAudioStream_getBufferSizeInFrames(stream_),
              low_latency ? "low latency" : "normal");
  if (got_rate != int32_t(kSampleRate) || got_channels != int32_t(kOutChannels)) {
    REXLOG_WARN("[aaudio] the stream did not open as asked ({} Hz, 2 ch): if the rate or channels differ, the sound "
                "may play at the wrong speed; check the got values above",
                kSampleRate);
  }
  return true;
}

void S4AAudioDriver::CloseStream() {
  if (stream_) {
    AAudioStream_requestStop(stream_);
    AAudioStream_close(stream_);
    stream_ = nullptr;
  }
}

bool S4AAudioDriver::Initialize() {
  // The permits already in the semaphore (released by AudioSystem::RegisterClient before this driver existed). They are
  // counted here, before the stream can call back, so the top-up sees the real number from the first callback.
  permits_outstanding_.store(int32_t(initial_permits()), std::memory_order_relaxed);
  {
    std::lock_guard<std::mutex> lock(control_);
    if (!OpenStream()) {
      return false;
    }
  }
  window_start_ = std::chrono::steady_clock::now();
  pace_on_ = REXCVAR_GET(audio_android_pace);
  running_.store(true, std::memory_order_release);
  if (pace_on_) {
    pacer_thread_ = std::thread([this]() { PacerLoop(); });
    REXLOG_INFO("[aaudio] clock pacer on (audio_android_pace): one permit per 5.33 ms, queue HI {} LO {} blocks",
                AUDIO_PACE_QUEUE_HI_BLOCKS, AUDIO_PACE_QUEUE_LO_BLOCKS);
  }
  return true;
}

void S4AAudioDriver::Shutdown() {
  if (!running_.exchange(false, std::memory_order_acq_rel)) {
    return;
  }

  // A reopen that is in progress must end before the stream is closed, or it could reopen one over a driver that is
  // being destroyed. It is waited for outside the lock, because that thread takes the lock too.
  std::thread pending;
  {
    std::lock_guard<std::mutex> lock(control_);
    pending = std::move(reopen_thread_);
  }
  if (pending.joinable()) {
    pending.join();
  }

  if (pacer_thread_.joinable()) {
    pacer_thread_.join();  // it sees running_ == false within one sleep
  }

  // Wake the game's audio worker if it is waiting for a permit.
  if (semaphore_) {
    semaphore_->Release(16, nullptr);
  }

  std::lock_guard<std::mutex> lock(control_);
  CloseStream();
}

void S4AAudioDriver::WaitForQueueRoom() {
  const int32_t margin = REXCVAR_GET(audio_android_queue_margin);
  if (margin <= 0) {
    return;
  }
  const size_t cap_blocks = size_t(std::max(REXCVAR_GET(audio_target_depth), 1) + margin);
  const auto started = std::chrono::steady_clock::now();
  while (running_.load(std::memory_order_acquire)) {
    // Only while the device is pulling: with no device the queue never drains, and the producer must not stall.
    const int64_t last = last_pull_ns_.load(std::memory_order_acquire);
    const auto now = std::chrono::steady_clock::now();
    const int64_t now_ns =
        std::chrono::duration_cast<std::chrono::nanoseconds>(now.time_since_epoch()).count();
    if (last == 0 || now_ns - last > 50'000'000) {
      break;
    }
    const size_t queued = (write_.load(std::memory_order_relaxed) - read_.load(std::memory_order_acquire)) / kBlockFloats;
    if (queued < cap_blocks || now - started >= std::chrono::milliseconds(30)) {
      break;
    }
    std::this_thread::sleep_for(std::chrono::microseconds(500));
  }
  const auto waited =
      std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - started).count();
  if (waited > 0) {
    room_wait_us_.fetch_add(uint64_t(waited), std::memory_order_relaxed);
  }
}

void S4AAudioDriver::SubmitFrame(uint32_t frame_ptr) {
  // Every call uses one permit, whether or not the block is kept.
  permits_outstanding_.fetch_sub(1, std::memory_order_relaxed);
  if (!running_.load(std::memory_order_acquire)) {
    return;
  }

  float* input = memory_->TranslateVirtual<float*>(frame_ptr);
  if (!input) {
    return;
  }

  WaitForQueueRoom();

  // Only the producer writes write_, so a relaxed load of it is enough. The consumer's read_ is acquired so this side
  // never overwrites a block the device has not taken yet.
  const size_t w = write_.load(std::memory_order_relaxed);
  const size_t r = read_.load(std::memory_order_acquire);
  if (kRingFloats - (w - r) < kBlockFloats) {
    // The ring is full. With the top-up in TopUpPermits this does not happen in practice; the block is dropped.
    return;
  }

  // The ring holds whole blocks at multiples of kBlockFloats and its size is a multiple of that, so a block never
  // wraps and can be converted in one place.
  float* dst = ring_.get() + (w & kRingMask);
  if (REXCVAR_GET(audio_mute)) {
    std::memset(dst, 0, kBlockFloats * sizeof(float));
  } else {
    // Same conversion as the SDL driver: big-endian 6 channels to interleaved stereo, with the SDK's fold and gain.
    rex::audio::conversion::sequential_6_BE_to_interleaved_2_LE(dst, input, kChannelSamples,
                                                                rex::audio::GetStereoFold(),
                                                                rex::audio::GetOutputGain());
  }
  write_.store(w + kBlockFloats, std::memory_order_release);
}

aaudio_data_callback_result_t S4AAudioDriver::DataCallback(AAudioStream* /*stream*/, void* user_data,
                                                           void* audio_data, int32_t num_frames) {
  auto* self = static_cast<S4AAudioDriver*>(user_data);
  if (!self || !audio_data || num_frames <= 0) {
    return AAUDIO_CALLBACK_RESULT_CONTINUE;
  }
  self->last_pull_ns_.store(std::chrono::duration_cast<std::chrono::nanoseconds>(
                                std::chrono::steady_clock::now().time_since_epoch())
                                .count(),
                            std::memory_order_release);
  self->Pull(static_cast<float*>(audio_data), num_frames);
  return AAUDIO_CALLBACK_RESULT_CONTINUE;
}

void S4AAudioDriver::Pull(float* out, int32_t frames) {
  if (!priority_tried_) {
    // Once, from this thread: AAudio's own callback thread is not the game's audio worker, so the worker's nice -16
    // does not reach it. Refused without root on some phones; the log line says which.
    priority_tried_ = true;
    if (REXCVAR_GET(audio_android_callback_nice)) {
      const pid_t tid = gettid();
      if (setpriority(PRIO_PROCESS, static_cast<id_t>(tid), -16) == 0) {
        REXLOG_INFO("[aaudio] callback thread tid {} at nice -16", tid);
      } else {
        REXLOG_WARN("[aaudio] callback thread: setpriority(-16) refused for tid {}: errno {}", tid, errno);
      }
    }
  }

  const auto now = std::chrono::steady_clock::now();
  if (last_callback_.time_since_epoch().count() != 0) {
    const int64_t gap_us = std::chrono::duration_cast<std::chrono::microseconds>(now - last_callback_).count();
    window_.max_gap_us = std::max(window_.max_gap_us, gap_us);
  }
  last_callback_ = now;
  ++window_.callbacks;

  const size_t want = size_t(frames) * kOutChannels;
  const size_t r = read_.load(std::memory_order_relaxed);
  const size_t w = write_.load(std::memory_order_acquire);
  // Both counts are even, so n is a whole number of stereo frames.
  const size_t n = std::min(w - r, want);

  if (n > 0) {
    const size_t pos = r & kRingMask;
    const size_t first = std::min(n, kRingFloats - pos);
    std::memcpy(out, ring_.get() + pos, first * sizeof(float));
    if (n > first) {
      std::memcpy(out + first, ring_.get(), (n - first) * sizeof(float));
    }
  }
  // Publish the consumed samples only after they are copied out.
  read_.store(r + n, std::memory_order_release);

  // Underrun fades, per stereo frame. A missing frame fades the last sample out to zero over the fade length; the first
  // audio after a gap fades in over the same time. Both are a few milliseconds, so the ear hears no step.
  const size_t audio_frames = n / kOutChannels;
  const uint32_t fade = uint32_t(std::max(REXCVAR_GET(audio_underrun_fade_ms), 0)) * 48u;  // 48 frames per ms
  for (int32_t i = 0; i < frames; ++i) {
    float* frame = out + size_t(i) * kOutChannels;
    if (size_t(i) < audio_frames) {
      if (silent_) {
        silent_ = false;
        silent_frames_ = 0;
        fade_in_left_ = fade;
      }
      if (fade_in_left_ > 0) {
        const float gain = float(fade - fade_in_left_) / float(fade);
        frame[0] *= gain;
        frame[1] *= gain;
        --fade_in_left_;
      }
      last_sample_[0] = frame[0];
      last_sample_[1] = frame[1];
    } else {
      silent_ = true;
      fade_in_left_ = 0;
      float gain = 0.0f;
      if (silent_frames_ < fade) {
        gain = 1.0f - float(silent_frames_) / float(fade);
        ++silent_frames_;
      }
      frame[0] = last_sample_[0] * gain;
      frame[1] = last_sample_[1] * gain;
      ++window_.silent_frames;
    }
  }
  window_.frames += uint64_t(frames);
  consumed_frames_ += size_t(frames);

  if (!pace_on_) {
    TopUpPermits(r + n);
  }

  if (now - window_start_ >= std::chrono::seconds(10)) {
    LogWindow(now);
  }
}

void S4AAudioDriver::PacerLoop() {
  using Clock = std::chrono::steady_clock;
  const auto to_ns = [](Clock::time_point t) {
    return uint64_t(std::chrono::duration_cast<std::chrono::nanoseconds>(t.time_since_epoch()).count());
  };
  audio_pace_state state;
  audio_pace_init(&state, to_ns(Clock::now()));
  uint64_t mixes = 0, skips = 0, restarts = 0;
  size_t queue_max = 0;
  auto window_start = Clock::now();

  while (running_.load(std::memory_order_acquire)) {
    const auto now = Clock::now();
    const uint64_t now_ns = to_ns(now);
    // Device alive: the last pull came within 50 ms (the same rule as WaitForQueueRoom).
    const int64_t last = last_pull_ns_.load(std::memory_order_acquire);
    const bool has_device = last != 0 && now_ns - uint64_t(last) <= 50'000'000ull;
    // Blocks the device has ahead, plus permits released that the game has not made into blocks yet: a permit
    // released counts as queued at once, so the cadence does not release a burst while the game is still working.
    const size_t w = write_.load(std::memory_order_acquire);
    const size_t r = read_.load(std::memory_order_acquire);
    const uint32_t ring_blocks = uint32_t((w - std::min(w, r)) / kBlockFloats);
    const uint32_t outstanding = uint32_t(std::max(permits_outstanding_.load(std::memory_order_relaxed), 0));
    const uint32_t queued = ring_blocks + outstanding;
    queue_max = std::max(queue_max, size_t(queued));

    const audio_pace_decision decision = audio_pace_decide(&state, now_ns, queued, has_device);
    if (decision.reanchored) {
      ++restarts;
    }
    switch (decision.action) {
      case AUDIO_PACE_ACTION_MIX:
        if (semaphore_->Release(1, nullptr)) {
          permits_outstanding_.fetch_add(1, std::memory_order_relaxed);
          ++mixes;
        } else {
          // The semaphore is full (the queue is at its maximum): do not spin on it.
          std::this_thread::sleep_for(std::chrono::microseconds(500));
        }
        break;
      case AUDIO_PACE_ACTION_SKIP:
        ++skips;
        break;
      case AUDIO_PACE_ACTION_SLEEP:
        std::this_thread::sleep_until(Clock::time_point(std::chrono::nanoseconds(decision.deadline_ns)));
        break;
    }

    if (now - window_start >= std::chrono::seconds(10)) {
      REXLOG_INFO("[aaudio pace] 10 s: {} blocks released by the clock, {} skipped (queue at HI), {} restarts, "
                  "queue max {} blocks (ring + permits), device {}",
                  mixes, skips, restarts, queue_max, has_device ? "pulling" : "silent");
      pace_mixes_.fetch_add(mixes, std::memory_order_relaxed);
      pace_skips_.fetch_add(skips, std::memory_order_relaxed);
      pace_restarts_.fetch_add(restarts, std::memory_order_relaxed);
      mixes = skips = restarts = 0;
      queue_max = 0;
      window_start = now;
    }
  }
}

void S4AAudioDriver::TopUpPermits(size_t read_after) {
  // Sample frames the device took, silence included, in whole blocks (the game makes one block per permit).
  const size_t blocks_consumed = consumed_frames_ / kChannelSamples;
  consumed_frames_ -= blocks_consumed * kChannelSamples;

  // Blocks the device still has ahead in the ring. Permits in flight count too, so the top-up does not release twice.
  const size_t w = write_.load(std::memory_order_acquire);
  const int32_t queued = int32_t((w - read_after) / kBlockFloats);
  window_.min_queue = std::min(window_.min_queue, size_t(queued));
  window_.max_queue = std::max(window_.max_queue, size_t(queued));

  // With the target on, the invariant is: blocks queued plus permits outstanding (released, not yet made into blocks)
  // are held at audio_target_depth. A block the device takes drops the queue by one, so the deficit already is the one
  // permit that replaces it, and after a gap it refills the queue in one go. Adding one permit per block played as well
  // would count each block twice: the extra permits accumulate across callbacks and the queue grows past the target
  // (the 2026-12-04 log: 41 to 51 blocks against a target of 20). With the target off (0), one permit per block played.
  // The semaphore's own maximum caps any single release (Release fails when the count would pass it).
  const int32_t target = REXCVAR_GET(audio_target_depth);
  const int32_t outstanding = permits_outstanding_.load(std::memory_order_relaxed);
  const int32_t want = target > 0 ? std::max<int32_t>(0, target - queued - outstanding)
                                  : int32_t(blocks_consumed);

  int32_t released = 0;
  for (int32_t i = 0; i < want; ++i) {
    if (!semaphore_->Release(1, nullptr)) {
      break;  // the semaphore is full: the queue is at its maximum
    }
    ++released;
  }
  permits_outstanding_.fetch_add(released, std::memory_order_relaxed);
  window_.released += uint64_t(released);
}

void S4AAudioDriver::LogWindow(std::chrono::steady_clock::time_point now) {
  const double max_gap_ms = double(window_.max_gap_us) / 1000.0;
  const uint64_t frames_with_audio = window_.frames - window_.silent_frames;
  const double silence_pct =
      window_.frames ? 100.0 * double(window_.silent_frames) / double(window_.frames) : 0.0;
  // S4ep1-nx (2026-12-03): the XRun count the system keeps for this stream (underruns it saw), next to the counters here.
  const int32_t xruns = stream_ ? AAudioStream_getXRunCount(stream_) : -1;
  const double room_wait_ms = double(room_wait_us_.exchange(0, std::memory_order_relaxed)) / 1000.0;
  REXLOG_INFO("[aaudio] 10 s: {} callbacks, {} frames with audio, {} of silence ({:.1f} %); queue {}-{} blocks "
              "(target {} + margin {}); the game's worker waited {:.1f} ms for room; {} permits released by the top-up; "
              "longest gap between callbacks {:.2f} ms; XRuns so far {}",
              window_.callbacks, frames_with_audio, window_.silent_frames, silence_pct,
              window_.min_queue == SIZE_MAX ? 0 : window_.min_queue, window_.max_queue,
              REXCVAR_GET(audio_target_depth), REXCVAR_GET(audio_android_queue_margin), room_wait_ms,
              window_.released, max_gap_ms, xruns);
  window_ = Window{};
  window_start_ = now;
}

void S4AAudioDriver::ErrorCallback(AAudioStream* /*stream*/, void* user_data, aaudio_result_t error) {
  REXLOG_WARN("[aaudio] stream error: {}", AAudio_convertResultToText(error));
  if (error != AAUDIO_ERROR_DISCONNECTED) {
    return;
  }
  auto* self = static_cast<S4AAudioDriver*>(user_data);
  if (!self || !self->running_.load(std::memory_order_acquire)) {
    return;
  }
  // One reopen at a time. AAudio does not allow closing or reopening from its own error callback, so this thread does it.
  if (self->reopening_.exchange(true, std::memory_order_acq_rel)) {
    return;
  }
  std::lock_guard<std::mutex> lock(self->control_);
  if (self->reopen_thread_.joinable()) {
    // The previous reopen has set reopening_ back to false, so it is at its last line. Joining it here is safe.
    self->reopen_thread_.join();
  }
  self->reopen_thread_ = std::thread([self]() {
    {
      std::lock_guard<std::mutex> inner(self->control_);
      self->CloseStream();
      if (self->running_.load(std::memory_order_acquire)) {
        if (self->OpenStream()) {
          REXLOG_INFO("[aaudio] stream reopened after a disconnect");
        } else {
          REXLOG_ERROR("[aaudio] stream could not be reopened: the game will play silence");
        }
      }
    }
    self->reopening_.store(false, std::memory_order_release);
  });
}

// ---------------------------------------------------------------------------
//  S4AAudioSystem
// ---------------------------------------------------------------------------

S4AAudioSystem::S4AAudioSystem(rex::runtime::FunctionDispatcher* function_dispatcher)
    : AudioSystem(function_dispatcher) {}

S4AAudioSystem::~S4AAudioSystem() = default;

rex::X_STATUS S4AAudioSystem::CreateDriver(size_t index, rex::thread::Semaphore* semaphore,
                                      rex::audio::AudioDriver** out_driver) {
  auto driver = std::make_unique<S4AAudioDriver>(memory_, semaphore);
  if (driver->Initialize()) {
    *out_driver = driver.release();
    return rex::X_STATUS(0);  // success (the SDK macro needs X_STATUS unqualified, which this namespace does not have)
  }

  // AAudio would not open or start: the SDL driver the SDK already has, so the game still makes sound.
  REXLOG_WARN("[aaudio] AAudio did not start for client {}: falling back to the SDL audio driver", index);
  auto sdl = std::make_unique<rex::audio::sdl::SDLAudioDriver>(memory_, semaphore);
  if (!sdl->Initialize()) {
    sdl->Shutdown();
    return rex::X_STATUS(0xC0000001u);  // X_STATUS_UNSUCCESSFUL
  }
  *out_driver = sdl.release();
  return rex::X_STATUS(0);  // success (the SDK macro needs X_STATUS unqualified, which this namespace does not have)
}

void S4AAudioSystem::DestroyDriver(rex::audio::AudioDriver* driver) {
  if (auto* aaudio = dynamic_cast<S4AAudioDriver*>(driver)) {
    aaudio->Shutdown();
    delete aaudio;
    return;
  }
  if (auto* sdl = dynamic_cast<rex::audio::sdl::SDLAudioDriver*>(driver)) {
    sdl->Shutdown();
    delete sdl;
  }
}

void ConfigureAudioBackend(rex::RuntimeConfig& config) {
  if (!REXCVAR_GET(s4_android_aaudio)) {
    return;
  }
  config.audio_factory = [](rex::runtime::FunctionDispatcher* function_dispatcher)
      -> std::unique_ptr<rex::system::IAudioSystem> {
    return std::make_unique<S4AAudioSystem>(function_dispatcher);
  };
  REXLOG_INFO("[aaudio] audio output: AAudio (s4_android_aaudio on)");
}

}  // namespace s4::audio
