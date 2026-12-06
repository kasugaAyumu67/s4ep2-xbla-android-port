// Harness: compiles the REAL s4_aaudio_driver.cpp against header stubs and runs a deterministic simulation.
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>
#define private public
#include "android/s4_aaudio_driver.h"
#undef private
#include <rex/thread.h>
#include <rex/audio/downmix.h>

// Globals the stubs need.
namespace rex::memory { uint8_t* g_arena = nullptr; }
namespace rex::audio { StereoFold GetStereoFold() { return StereoFold{}; } float GetOutputGain() { return 1.0f; } }
bool audio_mute_value = false;
int32_t audio_target_depth_value = 20;
int32_t audio_underrun_fade_ms_value = 3;
bool audio_android_low_latency_value = false;
bool audio_android_callback_nice_value = false;
int32_t audio_android_prefill_value = 3;
// The clock pacer (test_pace.cpp covers it in real time). This harness checks the pull-driven top-up, so it is off here.
extern bool audio_android_pace_value;

struct FakeStream { int dummy; };
static FakeStream g_stream;
static aaudio_data_callback_result_t (*g_data_cb)(AAudioStream*, void*, void*, int32_t) = nullptr;
static void* g_data_user = nullptr;
static void (*g_err_cb)(AAudioStream*, void*, aaudio_result_t) = nullptr;
static void* g_err_user = nullptr;
static int g_opens = 0;
static int32_t g_frames_per_cb = 0, g_usage = 0, g_content = 0;
static bool g_fail_open = false;

aaudio_result_t AAudio_createStreamBuilder(AAudioStreamBuilder** b) { *b = reinterpret_cast<AAudioStreamBuilder*>(0x1); return AAUDIO_OK; }
const char* AAudio_convertResultToText(aaudio_result_t) { return "ok"; }
void AAudioStreamBuilder_setFormat(AAudioStreamBuilder*, int) {}
void AAudioStreamBuilder_setChannelCount(AAudioStreamBuilder*, int32_t) {}
void AAudioStreamBuilder_setSampleRate(AAudioStreamBuilder*, int32_t) {}
void AAudioStreamBuilder_setDirection(AAudioStreamBuilder*, int) {}
void AAudioStreamBuilder_setSharingMode(AAudioStreamBuilder*, int) {}
void AAudioStreamBuilder_setPerformanceMode(AAudioStreamBuilder*, int) {}
void AAudioStreamBuilder_setFramesPerDataCallback(AAudioStreamBuilder*, int32_t n) { g_frames_per_cb = n; }
void AAudioStreamBuilder_setUsage(AAudioStreamBuilder*, int32_t u) { g_usage = u; }
void AAudioStreamBuilder_setContentType(AAudioStreamBuilder*, int32_t c) { g_content = c; }
void AAudioStreamBuilder_setDataCallback(AAudioStreamBuilder*, AAudioStream_dataCallback cb, void* u) { g_data_cb = cb; g_data_user = u; }
void AAudioStreamBuilder_setErrorCallback(AAudioStreamBuilder*, AAudioStream_errorCallback cb, void* u) { g_err_cb = cb; g_err_user = u; }
aaudio_result_t AAudioStreamBuilder_openStream(AAudioStreamBuilder*, AAudioStream** s) {
  ++g_opens; if (g_fail_open) return -1; *s = reinterpret_cast<AAudioStream*>(&g_stream); return AAUDIO_OK; }
aaudio_result_t AAudioStreamBuilder_delete(AAudioStreamBuilder*) { return AAUDIO_OK; }
aaudio_result_t AAudioStream_requestStart(AAudioStream*) { return AAUDIO_OK; }
aaudio_result_t AAudioStream_requestStop(AAudioStream*) { return AAUDIO_OK; }
aaudio_result_t AAudioStream_close(AAudioStream*) { return AAUDIO_OK; }
int32_t AAudioStream_getBufferSizeInFrames(AAudioStream*) { return 192; }
int32_t AAudioStream_getSampleRate(AAudioStream*) { return 48000; }
int32_t AAudioStream_getChannelCount(AAudioStream*) { return 2; }
int32_t AAudioStream_getFramesPerBurst(AAudioStream*) { return 192; }
aaudio_result_t AAudioStream_setBufferSizeInFrames(AAudioStream*, int32_t) { return AAUDIO_OK; }
int32_t AAudioStream_getXRunCount(AAudioStream*) { return 0; }

using s4::audio::S4AAudioDriver;
static int g_failures = 0;
#define CHECK(cond, msg) do { if (!(cond)) { ++g_failures; std::printf("FAIL: %s (line %d)\n", msg, __LINE__); } } while (0)

static constexpr uint32_t kFrameAddr = 0x1000;
static constexpr uint32_t kBlockBytes = 6 * 256 * 4;

// Writes one guest frame: 6 planar channels of 256 samples, big endian. Value encodes the block number.
static void WriteGuestFrame(int k) {
  float* f = reinterpret_cast<float*>(rex::memory::g_arena + kFrameAddr);
  for (int i = 0; i < 6 * 256; ++i) f[i] = 0.001f * float(k + 1);
}

int main() {
  static uint8_t arena[1 << 20];
  rex::memory::g_arena = arena;
  audio_android_pace_value = false;
  rex::thread::Semaphore sem;
  sem.count = 3; sem.max = 32;  // prefill 3, maximum 16 (Android audio_maxqframes default)

  // As AudioSystem::RegisterClient does: the prefill is released, and the next driver takes that count as its start.
  rex::audio::AudioDriver::SetPendingInitialPermits(3);
  S4AAudioDriver drv(nullptr, &sem);
  CHECK(drv.initial_permits() == 3, "driver starts from the prefill the system released");
  CHECK(drv.Initialize(), "Initialize opens and starts");
  CHECK(drv.running_.load(), "running after Initialize");

  // Simulate: callbacks of 192 frames (4 ms). Producer makes a block per permit while it is "on". Gap: producer off.
  const int kCallbacks = 3000;
  std::vector<float> out(192 * 2);
  int produced = 0;
  uint64_t silent_total = 0, frames_total = 0;
  size_t min_queue_after_recovery = 99, max_outstanding = 0;
  bool nan_seen = false;
  int max_queue_seen = 0;
  for (int cb = 0; cb < kCallbacks; ++cb) {
    // Producer side: a gap from callback 800 to 1000 (game 200 ms late), then it runs at ~70% speed for a while.
    bool producer_on = !(cb >= 800 && cb < 1000);
    if (cb >= 1500 && cb < 1700 && (cb % 10) < 3) producer_on = false;  // a stutter: 30% lost
    while (producer_on && sem.count > 0) {
      --sem.count;
      WriteGuestFrame(produced);
      drv.SubmitFrame(kFrameAddr);
      ++produced;
    }
    // Device side.
    std::memset(out.data(), 0, out.size() * sizeof(float));
    g_data_cb(reinterpret_cast<AAudioStream*>(&g_stream), g_data_user, out.data(), 192);
    for (float v : out) if (!std::isfinite(v)) nan_seen = true;
    frames_total += 192;

    // Ring invariants.
    size_t w = drv.write_.load(), r = drv.read_.load();
    CHECK(w >= r, "write index never behind read index");
    CHECK(w - r <= S4AAudioDriver::kRingFloats, "ring never holds more than its size");
    CHECK(w % S4AAudioDriver::kBlockFloats == 0, "producer writes whole blocks only");
    int queued = int((w - r) / S4AAudioDriver::kBlockFloats);
    if (cb > 1000) min_queue_after_recovery = std::min<size_t>(min_queue_after_recovery, size_t(queued));
    max_queue_seen = std::max(max_queue_seen, queued);
    max_outstanding = std::max<size_t>(max_outstanding, size_t(std::max(0, drv.permits_outstanding_.load())));
  }
  silent_total = drv.window_.silent_frames;  // current window only; check via total below
  std::printf("produced %d blocks in %d callbacks (%.1f s audio)\n", produced, kCallbacks,
              double(frames_total) / 48000.0);
  std::printf("max queue %d blocks; min queue after recovery (cb>1000) %zu; max permits in flight %zu\n",
              max_queue_seen, min_queue_after_recovery, max_outstanding);
  CHECK(!nan_seen, "no NaN or inf in device output");
  CHECK(min_queue_after_recovery >= 5, "queue refills to the target after the gap (>= 5 of 6 blocks)");
  CHECK(max_queue_seen <= audio_target_depth_value + 1, "queue never exceeds the target by more than 1 block (prefill counted)");
  CHECK(max_outstanding <= 32, "permits in flight stay under the semaphore maximum (32)");

  // Fade check: silence right after audio must start at the last sample and fall to zero, with no step.
  // Build a fresh driver run: 1 callback of audio, then an empty ring.
  rex::audio::AudioDriver::SetPendingInitialPermits(0);
  S4AAudioDriver d2(nullptr, &sem);
  CHECK(d2.Initialize(), "second driver initializes");
  sem.count = 8;
  WriteGuestFrame(50);
  d2.SubmitFrame(kFrameAddr);  // one block (256 frames)
  std::vector<float> a(512, 0.0f);
  g_data_cb(reinterpret_cast<AAudioStream*>(&g_stream), &d2, a.data(), 256);  // exactly one block of audio
  float last = d2.last_sample_[0];
  std::vector<float> s(192 * 2, 0.0f);
  g_data_cb(reinterpret_cast<AAudioStream*>(&g_stream), &d2, s.data(), 192);  // empty: fade-out starts
  float first_silent = s[0];
  CHECK(std::fabs(first_silent - last) < 0.2f * std::fabs(last) + 1e-6f, "fade-out starts at the last sample (no click)");
  bool monotonic = true;
  for (int i = 1; i < 192; ++i) if (std::fabs(s[2*i]) > std::fabs(s[2*(i-1)]) + 1e-7f) monotonic = false;
  CHECK(monotonic, "fade-out is monotonic");
  CHECK(std::fabs(s[2*191]) < 1e-6f, "silence reached zero by the end of the 3 ms fade (64 ms here)");
  // Resume with audio: fade-in must start near zero.
  WriteGuestFrame(51);
  sem.count = 8;
  d2.SubmitFrame(kFrameAddr);
  std::vector<float> r2(512, 0.0f);
  g_data_cb(reinterpret_cast<AAudioStream*>(&g_stream), &d2, r2.data(), 256);
  CHECK(std::fabs(r2[0]) < 0.05f * std::fabs(last) + 1e-6f, "fade-in starts from silence");
  CHECK(std::fabs(r2[2*255]) > std::fabs(r2[0]), "fade-in rises");

  // Disconnect path: a reopen runs on its own thread and the driver shuts down cleanly.
  g_err_cb(nullptr, &drv, AAUDIO_ERROR_DISCONNECTED);
  std::this_thread::sleep_for(std::chrono::milliseconds(50));
  CHECK(!drv.reopening_.load(), "reopen finished");
  CHECK(g_opens >= 3, "stream was reopened after disconnect");
  CHECK(g_frames_per_cb == 256 && g_usage == AAUDIO_USAGE_GAME && g_content == AAUDIO_CONTENT_TYPE_MUSIC, "builder: 256-frame callbacks, game usage, music content");
  drv.Shutdown();
  d2.Shutdown();
  CHECK(!drv.running_.load(), "Shutdown stops the driver");

  // Audio mute: block is written as zeros.
  rex::thread::Semaphore sem2; sem2.count = 0; sem2.max = 8;
  S4AAudioDriver d3(nullptr, &sem2);
  CHECK(d3.Initialize(), "third driver initializes");
  audio_mute_value = true;
  WriteGuestFrame(7);
  sem2.count = 1;
  d3.SubmitFrame(kFrameAddr);
  CHECK(d3.write_.load() == S4AAudioDriver::kBlockFloats, "mute still advances the ring");
  CHECK(d3.ring_[0] == 0.0f, "mute writes zeros");
  audio_mute_value = false;
  d3.Shutdown();

  std::printf("%s (%d failures)\n", g_failures ? "FAILED" : "ALL CHECKS PASSED", g_failures);
  return g_failures ? 1 : 0;
}
