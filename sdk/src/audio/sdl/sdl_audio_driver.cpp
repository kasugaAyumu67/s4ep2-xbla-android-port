/**
 ******************************************************************************
 * Xenia : Xbox 360 Emulator Research Project                                 *
 ******************************************************************************
 * Copyright 2020 Ben Vanik. All rights reserved.                             *
 * Released under the BSD license - see LICENSE in the root for more details. *
 ******************************************************************************
 *
 * @modified    Tom Clay, 2026 - Adapted for ReXGlue runtime
 */

#include <algorithm>
#include <atomic>
#include <array>
#include <chrono>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <thread>
#include <vector>

#include <rex/assert.h>
#include <rex/audio/conversion.h>
#include <rex/audio/downmix.h>
#include <rex/audio/flags.h>
#include <rex/audio/sdl/sdl_audio_driver.h>
#include <rex/bottleneck.h>
#include <rex/cvar.h>
#include <rex/dbg.h>
#include <rex/filesystem.h>
#include <rex/logging.h>
#include <rex/platform.h>
#include <rex/perf/counter.h>
#include <SDL3/SDL.h>
#if REX_PLATFORM_ANDROID
#include <SDL3/SDL_system.h>
#include <sys/resource.h>
#include <sys/types.h>
#include <unistd.h>
#include <cerrno>
#endif

REXCVAR_DEFINE_BOOL(audio_mute, false, "Audio", "Mute audio output");
REXCVAR_DEFINE_INT32(audio_sdl_burst_frames, 0, "Audio",
                     "Diagnostic: the SDL driver pulls the game's frames N at a time, with N "
                     "releases in a row, like the Switch driver with 4-frame buffers; "
                     "0 or 1 = one by one, as usual");
#if REX_PLATFORM_ANDROID
// S4ep1-nx (Android only): open the output as stereo even when the device reports more channels. The Poco X8 Pro Max
// reports 6 ch at 48 kHz; this tests the multichannel path against stereo. Not compiled for other platforms.
REXCVAR_DEFINE_BOOL(audio_sdl_force_stereo, false, "Audio",
                    "Android diagnostic: open the output as stereo even when the device reports more channels.");
// S4ep1-nx (Android only): SDL's AAudio low-latency mode (SDL_HINT_ANDROID_LOW_LATENCY_AUDIO, on in SDL by default)
// gives a buffer of a few milliseconds, so a short CPU hiccup in the game becomes a gap. Off (default): AAudio's
// normal mode, a bigger buffer. LibertyRecompAndroid 0.5.9.3 made the same change for its audio stutter.
REXCVAR_DEFINE_BOOL(audio_android_low_latency, false, "Audio",
                    "Android: SDL's AAudio low-latency mode. Off = normal mode with a bigger buffer (fewer gaps, "
                    "about 20 to 40 ms more delay). On = SDL's default.");
#endif
// S4ep1-nx: the queue depth the driver keeps ready. Each frame the device takes releases one permit for the worker to make
// one more; without this, after a gap the queue never refills (the release only replaces the frame just played), so the
// next jitter in the game's audio becomes another gap. Android: 6 frames (about 32 ms, was 3 = 16 ms: the device log of
// 2026-12-02 showed the queue at 0 to 8 with 12 percent silence, so a 16 ms cushion did not absorb the producer's jitter).
// Capped by audio_maxqframes (8), so the lead can never exceed 43 ms. 0 = the old behaviour (one release per frame
// played, no top-up), used on the other platforms.
REXCVAR_DEFINE_INT32(audio_target_depth, REX_PLATFORM_ANDROID ? 20 : 0, "Audio",
                     "Frames the driver keeps queued ahead of the device, topped up after a gap (0 = off, one release per "
                     "frame played).");
// S4ep1-nx (2026-12-02): a short fade at each underrun and at each resume. A frame that is missing and replaced by
// silence is a step from the last sample to zero, which the ear hears as a click; the resume is a step back. The
// fade-out runs the last sample down to zero over this many milliseconds, and the fade-in brings the first audio back
// up over the same time. Army of Two's audio fader, vbagx 3.0.1 and AudioFree use the same ramps. 0 = off (as before).
REXCVAR_DEFINE_INT32(audio_underrun_fade_ms, REX_PLATFORM_ANDROID ? 3 : 0, "Audio",
                     "Milliseconds of fade-out at an underrun and fade-in at the resume (0 = none, as before).");
#if REX_PLATFORM_ANDROID
// S4ep1-nx (2026-12-02, device log sonic4_2_.log): the device asks for audio every 16 to 20 ms, and in every 10 s window the
// longest gap between two of its callbacks was about 64 ms (the audio producer waited for it: "waiting for the device
// worst 63 ms", with the producer 3 percent busy). The callback runs on AAudio's own thread, which the Audio Worker's
// nice -16 does not reach. On: that thread is set to nice -16 once, from inside the callback (THREAD_PRIORITY_AUDIO).
REXCVAR_DEFINE_BOOL(audio_android_callback_nice, true, "Audio",
                    "Android: the SDL audio callback thread (AAudio's) at nice -16, once, from its first callback.");
#endif
REXCVAR_DEFINE_BOOL(audio_sdl_pump, false, "Audio",
                    "Diagnostic: a thread requests a game frame every 5.333 ms (like the pump of the "
                    "Switch driver) and SDL stops releasing the semaphore on consumption");
REXCVAR_DEFINE_INT32(audio_dump_output_s, 0, "Audio",
                     "Diagnostic: seconds of what the SDL driver delivers to the device (including the "
                     "silences from missing frames) that are saved to audio_output.wav (Android: in the app's "
                     "external storage folder); 0 = none");
REXCVAR_DEFINE_INT32(audio_dump_output_from_s, 0, "Audio",
                     "Diagnostic: seconds of SDL output skipped before the dump");

namespace rex::audio::sdl {

namespace {

// Permits the driver has released to the worker that it has not yet turned into queued frames (released minus frames
// submitted). The semaphore's own count is not readable, so this is the driver's estimate.
std::atomic<int32_t> g_permits{0};
uint64_t g_topped_up = 0;  // permits released beyond the one per frame played, per 10 s window

// Releases the permits that bring the queue back to the target depth. With the target on, the deficit is the whole answer:
// a frame the device took drops the queue by one, so it is already in the deficit (adding `consumed` as well would count
// it twice and fill the queue to the semaphore's maximum). With the target off (0), one permit per frame played
// (`consumed`). Returns the number released.
int32_t ReleaseWithTopUp(rex::thread::Semaphore* semaphore, size_t queued, int32_t consumed) {
  const int32_t target = REXCVAR_GET(audio_target_depth);
  const int32_t permits = g_permits.load(std::memory_order_relaxed);
  const int32_t deficit = target - int32_t(queued) - permits;
  const int32_t want = target > 0 ? std::max<int32_t>(0, deficit) : consumed;
  int32_t released = 0;
  for (int32_t i = 0; i < want; ++i) {
    if (!semaphore->Release(1, nullptr)) break;  // the semaphore is full: the queue is at its maximum
    ++released;
  }
  g_permits.fetch_add(released, std::memory_order_relaxed);
  g_topped_up += uint64_t(std::max<int32_t>(0, released - consumed));
  return released;
}

// Diagnostic audio_dump_output_s and the silence report: only SDL's audio thread uses them.
struct DumpOutput {
  std::vector<float> samples;
  uint64_t skipped = 0;  // samples per channel skipped before starting
  bool written = false;
};
DumpOutput dump_output;
uint64_t frames_with_data = 0;
uint64_t frames_of_silence = 0;
std::chrono::steady_clock::time_point last_report_output{};

// Device-side statistics for the 10 s line (S4ep1-nx): the gap between two device callbacks is how late the device
// was served (a gap is an underflow on the device side, which SDL's own underflow message does not show: it is
// compiled out in SDL's AAudio backend), the bytes each callback asks for is the device buffer (a few ms in the
// low-latency mode, tens in the normal one), and the guest queue depth shows how far the game is ahead.
struct DeviceWindow {
  uint64_t callbacks = 0;
  uint32_t channels = 0;
  int64_t min_request = INT64_MAX, max_request = 0;
  int64_t max_gap_us = 0;
  uint32_t gaps_20ms = 0, gaps_40ms = 0;  // S4ep1-nx: device callback gaps over 20 and 40 ms (per window)
  size_t min_queue = SIZE_MAX, max_queue = 0;
  std::chrono::steady_clock::time_point last_callback{};
};
DeviceWindow device_window;

// Where the dump goes. On Android the executable folder is /system/bin (read-only), so the dump would never be
// written; there it goes to the app's external storage (the same folder as the log), or the internal storage.
std::filesystem::path DumpFolder() {
#if REX_PLATFORM_ANDROID
  const char* external = SDL_GetAndroidExternalStoragePath();
  if (external && *external) return std::filesystem::path(external);
  if (const char* internal = SDL_GetAndroidInternalStoragePath()) return std::filesystem::path(internal);
  return std::filesystem::path("/data/local/tmp/sonic4");
#else
  return rex::filesystem::GetExecutableFolder();
#endif
}

void RecordOutput(const float* data, int bytes, uint32_t channels) {
  const int32_t seconds = REXCVAR_GET(audio_dump_output_s);
  if (seconds <= 0 || dump_output.written || !channels || bytes <= 0) {
    return;
  }
  const size_t samples = size_t(bytes) / sizeof(float);
  const uint64_t skip = uint64_t(std::max(REXCVAR_GET(audio_dump_output_from_s), 0)) * 48000;
  if (dump_output.skipped < skip) {
    dump_output.skipped += samples / channels;
    return;
  }
  dump_output.samples.insert(dump_output.samples.end(), data, data + samples);
  if (dump_output.samples.size() < size_t(seconds) * 48000 * channels) {
    return;
  }
  dump_output.written = true;
  const auto path = DumpFolder() / "audio_output.wav";
  std::ofstream file(path, std::ios::binary | std::ios::trunc);
  if (file) {
    const uint32_t bytes_data = uint32_t(dump_output.samples.size() * sizeof(float));
    const auto u32 = [&](uint32_t v) { file.write(reinterpret_cast<const char*>(&v), 4); };
    const auto u16 = [&](uint16_t v) { file.write(reinterpret_cast<const char*>(&v), 2); };
    file.write("RIFF", 4);
    u32(36 + bytes_data);
    file.write("WAVEfmt ", 8);
    u32(16);
    u16(3);  // IEEE float
    u16(uint16_t(channels));
    u32(48000);
    u32(48000 * channels * 4);
    u16(uint16_t(channels * 4));
    u16(32);
    file.write("data", 4);
    u32(bytes_data);
    file.write(reinterpret_cast<const char*>(dump_output.samples.data()), bytes_data);
    REXAPU_INFO("[audio] SDL output dump: {} samples per channel, {} channels, in {}",
                dump_output.samples.size() / channels, channels, path.string());
  }
  dump_output.samples = std::vector<float>();
}

// S4ep1-nx (2026-12-02): the underrun ramps (see audio_underrun_fade_ms). Called once per device frame, on SDL's audio
// thread only. Silent frames: the last output sample decays linearly to zero. Frames of audio after silence: the
// first samples rise linearly from zero. Output frames of the normal path only (the burst diagnostic is left as it was).
struct UnderrunFade {
  static constexpr uint32_t kMaxChannels = 8;
  float last[kMaxChannels] = {};  // the last sample frame of the last audio output, per channel
  uint32_t silent_frames = 0;     // sample frames of silence so far (capped at the fade length)
  uint32_t fade_in_left = 0;      // sample frames of the fade-in still to apply
  bool silent = true;             // the last output was silence (true at start)
};
UnderrunFade underrun_fade;

void ApplyUnderrunFade(float* data, uint32_t channels, uint32_t frames, bool silent_frame) {
  const uint32_t length = uint32_t(std::max(REXCVAR_GET(audio_underrun_fade_ms), 0)) * 48u;  // 48 samples per ms
  if (length == 0 || channels == 0 || channels > UnderrunFade::kMaxChannels) {
    return;
  }
  UnderrunFade& f = underrun_fade;
  if (silent_frame) {
    for (uint32_t i = 0; i < frames; ++i) {
      const float gain = f.silent_frames < length ? 1.0f - float(f.silent_frames) / float(length) : 0.0f;
      for (uint32_t c = 0; c < channels; ++c) {
        data[i * channels + c] = f.last[c] * gain;
      }
      if (f.silent_frames < length) {
        ++f.silent_frames;
      }
    }
    f.silent = true;
    f.fade_in_left = 0;
    return;
  }
  if (f.silent) {
    f.silent = false;
    f.silent_frames = 0;
    f.fade_in_left = length;
  }
  for (uint32_t i = 0; i < frames && f.fade_in_left > 0; ++i, --f.fade_in_left) {
    const float gain = float(length - f.fade_in_left) / float(length);
    for (uint32_t c = 0; c < channels; ++c) {
      data[i * channels + c] *= gain;
    }
  }
  if (frames > 0) {
    for (uint32_t c = 0; c < channels; ++c) {
      f.last[c] = data[(frames - 1) * channels + c];
    }
  }
}

void CountFrame(bool silence) {
  ++(silence ? frames_of_silence : frames_with_data);
  const auto now = std::chrono::steady_clock::now();
  if (now - last_report_output < std::chrono::seconds(10)) {
    return;
  }
  if (last_report_output.time_since_epoch().count() != 0) {
    const auto& w = device_window;
    // S4ep1-nx (2026-12-03): the window totals for the [bottleneck] line.
    rex::bottleneck::Add(rex::bottleneck::Stage::kDeviceGap20, w.gaps_20ms);
    rex::bottleneck::Add(rex::bottleneck::Stage::kDeviceGap40, w.gaps_40ms);
    rex::bottleneck::Add(rex::bottleneck::Stage::kAudioSilence, frames_of_silence);
    REXAPU_INFO("[audio] SDL in 10 s: {} frames with data and {} of silence from missing frames", frames_with_data,
                frames_of_silence);
    REXAPU_INFO("[audio] target depth {}: {} permits released beyond one per frame played in 10 s",
                REXCVAR_GET(audio_target_depth), g_topped_up);
    g_topped_up = 0;
    if (w.callbacks && w.channels) {
      // bytes -> milliseconds at 48 kHz, 4 bytes a sample, the device's channel count.
      const double ms_per_byte = 1000.0 / (48000.0 * 4.0 * w.channels);
      REXAPU_INFO("[audio] device: {} callbacks; request {}-{} bytes ({:.1f}-{:.1f} ms of audio); longest gap between "
                  "callbacks {:.2f} ms; game queue {}-{} frames (low-latency {})",
                  w.callbacks, w.min_request, w.max_request, w.min_request * ms_per_byte,
                  w.max_request * ms_per_byte, double(w.max_gap_us) / 1000.0, w.min_queue, w.max_queue,
#if REX_PLATFORM_ANDROID
                  REXCVAR_GET(audio_android_low_latency) ? "on" : "off");
#else
                  "n/a");
#endif
      REXAPU_INFO("[audio] device gaps: {} over 20 ms, {} over 40 ms (the audio callback thread nice -16: {})",
                  w.gaps_20ms, w.gaps_40ms,
#if REX_PLATFORM_ANDROID
                  REXCVAR_GET(audio_android_callback_nice) ? "requested" : "off");
#else
                  "n/a");
#endif
    }
  }
  device_window = DeviceWindow{};
  frames_with_data = 0;
  frames_of_silence = 0;
  last_report_output = now;
}

}  // namespace

SDLAudioDriver::SDLAudioDriver(memory::Memory* memory, rex::thread::Semaphore* semaphore)
    : AudioDriver(memory), semaphore_(semaphore) {}

SDLAudioDriver::~SDLAudioDriver() {
  if (pump_.joinable()) {
    active_pump_ = false;
    pump_.join();
  }
  assert_true(frames_queued_.empty());
  assert_true(frames_unused_.empty());
}

bool SDLAudioDriver::Initialize() {
  // The permits the system released before this driver existed are counted from the start (see ReleaseWithTopUp).
  g_permits.store(int32_t(initial_permits()), std::memory_order_relaxed);
  // Set audio category for proper OS audio handling
  SDL_SetHint(SDL_HINT_AUDIO_CATEGORY, "playback");
#if REX_PLATFORM_ANDROID
  // The hint has to be set before the audio subsystem starts (SDL's own documentation).
  SDL_SetHint(SDL_HINT_ANDROID_LOW_LATENCY_AUDIO, REXCVAR_GET(audio_android_low_latency) ? "1" : "0");
  REXAPU_INFO("audio: SDL Android low-latency mode {}", REXCVAR_GET(audio_android_low_latency) ? "on" : "off");
#endif

  // Set app name for audio device identification
  SDL_SetAppMetadataProperty(SDL_PROP_APP_METADATA_NAME_STRING, "rexglue");

  if (!SDL_InitSubSystem(SDL_INIT_AUDIO)) {
    REXAPU_ERROR("SDL_InitSubSystem(SDL_INIT_AUDIO) failed: {}", SDL_GetError());
    return false;
  }
  sdl_initialized_ = true;

  SDL_AudioSpec desired_spec = {};
  SDL_AudioSpec obtained_spec = {};
  desired_spec.freq = frame_frequency_;
  desired_spec.format = SDL_AUDIO_F32LE;
  desired_spec.channels = frame_channels_;
  sdl_device_channels_ = frame_channels_;
  sdl_stream_ = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &desired_spec,
                                          SDLCallback, this);
  if (!sdl_stream_) {
    REXAPU_ERROR("SDL_OpenAudioDeviceStream() failed: {}", SDL_GetError());
    return false;
  }

  SDL_AudioDeviceID sdl_device = SDL_GetAudioStreamDevice(sdl_stream_);
  if (!sdl_device) {
    REXAPU_ERROR("SDL_GetAudioStreamDevice() failed: {}", SDL_GetError());
    return false;
  }

  if (!SDL_GetAudioDeviceFormat(sdl_device, &obtained_spec, NULL)) {
    REXAPU_WARN("SDL_GetAudioDeviceFormat() failed: {}", SDL_GetError());
    obtained_spec = desired_spec;
  }

  // A 1-channel device gets the stereo fold too, then SDL collapses to mono.
  // Handing it a 6ch stream instead would use SDL's own downmix.
#if REX_PLATFORM_ANDROID
  const bool force_stereo = REXCVAR_GET(audio_sdl_force_stereo);
#else
  const bool force_stereo = false;
#endif
  if (obtained_spec.channels <= 2 || force_stereo) {
    SDL_DestroyAudioStream(sdl_stream_);
    sdl_stream_ = nullptr;
    desired_spec.channels = 2;
    sdl_device_channels_ = 2;
    sdl_stream_ = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &desired_spec,
                                            SDLCallback, this);
    if (!sdl_stream_) {
      REXAPU_ERROR("SDL_OpenAudioDeviceStream() stereo fallback failed: {}", SDL_GetError());
      return false;
    }
    sdl_device = SDL_GetAudioStreamDevice(sdl_stream_);
    if (!sdl_device) {
      REXAPU_ERROR("SDL_GetAudioStreamDevice() failed after stereo fallback: {}", SDL_GetError());
      return false;
    }
  }

  // The endpoint layout decides which mix the callback runs, and it is the
  // first thing worth knowing when a report says the balance is wrong on one
  // speaker setup and right on another.
  const char* device_name = SDL_GetAudioDeviceName(sdl_device);
  REXAPU_INFO("audio endpoint '{}': {} ch, {} Hz, format 0x{:04X}; submitting {} ch",
              device_name ? device_name : "?", obtained_spec.channels, obtained_spec.freq,
              static_cast<uint32_t>(obtained_spec.format), static_cast<int>(sdl_device_channels_));

  if (!SDL_ResumeAudioDevice(sdl_device)) {
    REXAPU_ERROR("SDL_ResumeAudioDevice() failed: {}", SDL_GetError());
    return false;
  }

  if (REXCVAR_GET(audio_sdl_pump)) {
    active_pump_ = true;
    pump_ = std::thread([this]() { Pump(); });
    REXAPU_INFO("audio: diagnostic pump at 187.5 Hz active");
  }

  return true;
}

void SDLAudioDriver::Pump() {
  using Clock = std::chrono::steady_clock;
  const auto interval =
      std::chrono::nanoseconds(1'000'000'000ll * channel_samples_ / frame_frequency_);
  auto deadline = Clock::now() + interval;
  while (active_pump_.load(std::memory_order_relaxed)) {
    const auto now = Clock::now();
    if (now < deadline) {
      std::this_thread::yield();  // no sleep: on Windows it can overshoot by several ms
      continue;
    }
    size_t in_queue;
    {
      std::unique_lock<std::mutex> guard(frames_mutex_);
      in_queue = frames_queued_.size();
    }
    if (in_queue <= 6) {
      semaphore_->Release(1, nullptr);
    }
    if (in_queue < 2) {
      semaphore_->Release(1, nullptr);
    }
    deadline += interval;
    if (now >= deadline) {
      deadline = now + interval;
    }
  }
}

void SDLAudioDriver::SubmitFrame(uint32_t frame_ptr) {
  const auto input_frame = memory_->TranslateVirtual<float*>(frame_ptr);
  float* output_frame;
  {
    std::unique_lock<std::mutex> guard(frames_mutex_);
    if (frames_unused_.empty()) {
      output_frame = new float[frame_samples_];
    } else {
      output_frame = frames_unused_.top();
      frames_unused_.pop();
    }
  }

  std::memcpy(output_frame, input_frame, frame_samples_ * sizeof(float));

  static uint32_t sdl_submit_count = 0;
  if (sdl_submit_count < 10) {
    REXAPU_DEBUG("SDLAudioDriver::SubmitFrame: frame_ptr={:08X} queued_count={}", frame_ptr,
                 frames_queued_.size() + 1);
    sdl_submit_count++;
  }

  g_permits.fetch_sub(1, std::memory_order_relaxed);
  {
    std::unique_lock<std::mutex> guard(frames_mutex_);
    frames_queued_.push(output_frame);
    PROFILE_BUFFER_QUEUE_DEPTH(static_cast<int64_t>(frames_queued_.size()));
  }
}

void SDLAudioDriver::Shutdown() {
  if (pump_.joinable()) {
    active_pump_ = false;
    pump_.join();
  }
  if (sdl_stream_) {
    SDL_DestroyAudioStream(sdl_stream_);
    sdl_stream_ = nullptr;
  }
  if (sdl_initialized_) {
    SDL_QuitSubSystem(SDL_INIT_AUDIO);
    sdl_initialized_ = false;
  }
  std::unique_lock<std::mutex> guard(frames_mutex_);
  while (!frames_unused_.empty()) {
    delete[] frames_unused_.top();
    frames_unused_.pop();
  }
  while (!frames_queued_.empty()) {
    delete[] frames_queued_.front();
    frames_queued_.pop();
  }
}

void SDLAudioDriver::SDLCallback(void* userdata, SDL_AudioStream* stream, int additional_amount,
                                 [[maybe_unused]] int total_amount) {
  SCOPE_profile_cpu_f("apu");
  if (!userdata || !stream) {
    REXAPU_ERROR("SDLAudioDriver::SDLCallback called with nullptr.");
    return;
  }
  const auto driver = static_cast<SDLAudioDriver*>(userdata);
#if REX_PLATFORM_ANDROID
  // S4ep1-nx: once, on the first call, from this thread (see audio_android_callback_nice).
  static bool callback_priority_tried = false;
  if (!callback_priority_tried) {
    callback_priority_tried = true;
    if (REXCVAR_GET(audio_android_callback_nice)) {
      const pid_t tid = gettid();
      if (setpriority(PRIO_PROCESS, static_cast<id_t>(tid), -16) == 0) {
        REXAPU_INFO("[audio] SDL callback thread tid {} at nice -16", tid);
      } else {
        REXAPU_WARN("[audio] SDL callback thread: setpriority(-16) refused for tid {}: errno {}", tid, errno);
      }
    }
  }
#endif
  const int sample_count =
      static_cast<int>(channel_samples_ * std::max<uint8_t>(driver->sdl_device_channels_, 1));
  const int len = static_cast<int>(sizeof(float) * sample_count);
  float* data = SDL_stack_alloc(float, sample_count);
  if (!data) {
    REXAPU_ERROR("SDLAudioDriver::SDLCallback failed to allocate {} samples", sample_count);
    return;
  }
  // Snapshot once. A change mid-callback would split the frame across two mixes.
  {
    // Device-side statistics for the 10 s line (see DeviceWindow). The callback runs on SDL's audio thread only.
    const auto now = std::chrono::steady_clock::now();
    DeviceWindow& w = device_window;
    w.callbacks++;
    w.channels = driver->sdl_device_channels_;
    w.min_request = std::min<int64_t>(w.min_request, additional_amount);
    w.max_request = std::max<int64_t>(w.max_request, additional_amount);
    if (w.last_callback.time_since_epoch().count() != 0) {
      const int64_t gap_us = std::chrono::duration_cast<std::chrono::microseconds>(now - w.last_callback).count();
      w.max_gap_us = std::max(w.max_gap_us, gap_us);
      if (gap_us >= 20000) w.gaps_20ms++;
      if (gap_us >= 40000) w.gaps_40ms++;
    }
    w.last_callback = now;
    size_t depth;
    {
      std::unique_lock<std::mutex> guard(driver->frames_mutex_);
      depth = driver->frames_queued_.size();
    }
    w.min_queue = std::min(w.min_queue, depth);
    w.max_queue = std::max(w.max_queue, depth);
  }
  const StereoFold fold = GetStereoFold();
  const SurroundMix mix = GetSurroundMix();
  const float gain = GetOutputGain();
  const int32_t burst = REXCVAR_GET(audio_sdl_burst_frames);
  if (burst > 1) {
    // Diagnostic: up to N frames at once, each with its release, into a private buffer SDL feeds from.
    // The game then gets the calls in bursts, as on the Switch.
    while (additional_amount > 0) {
      if (driver->read_burst_ >= driver->burst_.size()) {
        driver->burst_.clear();
        driver->read_burst_ = 0;
        std::unique_lock<std::mutex> guard(driver->frames_mutex_);
        for (int32_t k = 0; k < burst && !driver->frames_queued_.empty(); ++k) {
          float* buffer = driver->frames_queued_.front();
          driver->frames_queued_.pop();
          const size_t start = driver->burst_.size();
          driver->burst_.resize(start + size_t(sample_count));
          if (REXCVAR_GET(audio_mute)) {
            std::fill(driver->burst_.begin() + start, driver->burst_.end(), 0.0f);
          } else if (driver->sdl_device_channels_ == 2) {
            conversion::sequential_6_BE_to_interleaved_2_LE(driver->burst_.data() + start, buffer,
                                                            channel_samples_, fold, gain);
          } else {
            conversion::sequential_6_BE_to_interleaved_6_LE(driver->burst_.data() + start, buffer,
                                                            channel_samples_, mix, gain);
          }
          driver->frames_unused_.push(buffer);
          if (!driver->active_pump_.load(std::memory_order_relaxed)) {
            auto ret = driver->semaphore_->Release(1, nullptr);
            assert_true(ret);
          }
        }
      }
      if (driver->read_burst_ >= driver->burst_.size()) {
        // Nothing queued: silence without a release, as in the normal path.
        std::memset(data, 0, len);
        if (!SDL_PutAudioStreamData(stream, data, len)) {
          break;
        }
        RecordOutput(data, len, driver->sdl_device_channels_);
        CountFrame(true);
        additional_amount -= len;
        continue;
      }
      if (!SDL_PutAudioStreamData(stream, driver->burst_.data() + driver->read_burst_, len)) {
        break;
      }
      RecordOutput(driver->burst_.data() + driver->read_burst_, len, driver->sdl_device_channels_);
      CountFrame(false);
      driver->read_burst_ += size_t(sample_count);
      additional_amount -= len;
    }
    SDL_stack_free(data);
    return;
  }
  while (additional_amount > 0) {
    static uint32_t sdl_callback_count = 0;
    std::unique_lock<std::mutex> guard(driver->frames_mutex_);
    if (driver->frames_queued_.empty()) {
      if (sdl_callback_count < 10) {
        REXAPU_DEBUG("SDLCallback: no frames queued (silence)");
        sdl_callback_count++;
      }
      std::memset(data, 0, len);
      ApplyUnderrunFade(data, driver->sdl_device_channels_, channel_samples_, true);
      if (!SDL_PutAudioStreamData(stream, data, len)) {
        REXAPU_ERROR("SDL_PutAudioStreamData() failed while filling silence: {}", SDL_GetError());
        break;
      }
      RecordOutput(data, len, driver->sdl_device_channels_);
      CountFrame(true);
      if (!driver->active_pump_.load(std::memory_order_relaxed)) {
        ReleaseWithTopUp(driver->semaphore_, 0, 0);
      }
      additional_amount -= len;
    } else {
      auto buffer = driver->frames_queued_.front();
      driver->frames_queued_.pop();
      if (REXCVAR_GET(audio_mute)) {
        std::memset(data, 0, len);
      } else {
        switch (driver->sdl_device_channels_) {
          case 2:
            conversion::sequential_6_BE_to_interleaved_2_LE(data, buffer, channel_samples_, fold,
                                                            gain);
            break;
          case 6:
            conversion::sequential_6_BE_to_interleaved_6_LE(data, buffer, channel_samples_, mix,
                                                            gain);
            break;
          default:
            assert_unhandled_case(driver->sdl_device_channels_);
            break;
        }
      }
      ApplyUnderrunFade(data, driver->sdl_device_channels_, channel_samples_, false);
      if (!SDL_PutAudioStreamData(stream, data, len)) {
        REXAPU_ERROR("SDL_PutAudioStreamData() failed: {}", SDL_GetError());
        driver->frames_unused_.push(buffer);
        break;
      }
      RecordOutput(data, len, driver->sdl_device_channels_);
      CountFrame(false);
      driver->frames_unused_.push(buffer);

      if (!driver->active_pump_.load(std::memory_order_relaxed)) {
        ReleaseWithTopUp(driver->semaphore_, driver->frames_queued_.size(), 1);
      }
      additional_amount -= len;
    }
  }
  SDL_stack_free(data);
}

}  // namespace rex::audio::sdl
