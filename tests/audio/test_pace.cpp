// S4ep1-nx (Android, 2026-12-04): real-time test of the clock pacer (audio_android_pace). Not deterministic: it runs
// wall-clock for 3 s with a producer thread (the game's audio worker: one block per permit) and a device thread that
// pulls 256 sample frames every 5.33 ms. Two devices: one that pulls a block each time, and one that pulls two blocks
// at once every other period (the case that made pairs of blocks on the PS3 build).
// Build (from the repo root):
//   g++ -std=c++17 -O2 -Wno-format -I tests/audio/stubs -I app/src -o /tmp/pace tests/audio/test_pace.cpp \
//       app/src/android/s4_aaudio_driver.cpp -pthread
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <thread>
#include <vector>
#define private public
#include "android/s4_aaudio_driver.h"
#undef private
#include <rex/thread.h>
#include <rex/audio/downmix.h>

using s4::audio::S4AAudioDriver;

namespace rex::memory { uint8_t* g_arena = nullptr; }
extern bool audio_android_pace_value;  // defined by the driver

struct FakeStream { int dummy; };
static FakeStream g_stream;
static aaudio_data_callback_result_t (*g_data_cb)(AAudioStream*, void*, void*, int32_t) = nullptr;
static void* g_data_user = nullptr;
aaudio_result_t AAudio_createStreamBuilder(AAudioStreamBuilder** b) { *b = reinterpret_cast<AAudioStreamBuilder*>(0x1); return AAUDIO_OK; }
const char* AAudio_convertResultToText(aaudio_result_t) { return "ok"; }
void AAudioStreamBuilder_setFormat(AAudioStreamBuilder*, int) {}
void AAudioStreamBuilder_setChannelCount(AAudioStreamBuilder*, int32_t) {}
void AAudioStreamBuilder_setSampleRate(AAudioStreamBuilder*, int32_t) {}
void AAudioStreamBuilder_setDirection(AAudioStreamBuilder*, int) {}
void AAudioStreamBuilder_setSharingMode(AAudioStreamBuilder*, int) {}
void AAudioStreamBuilder_setPerformanceMode(AAudioStreamBuilder*, int) {}
void AAudioStreamBuilder_setFramesPerDataCallback(AAudioStreamBuilder*, int32_t) {}
void AAudioStreamBuilder_setUsage(AAudioStreamBuilder*, int32_t) {}
void AAudioStreamBuilder_setContentType(AAudioStreamBuilder*, int32_t) {}
void AAudioStreamBuilder_setDataCallback(AAudioStreamBuilder*, AAudioStream_dataCallback cb, void* u) { g_data_cb = cb; g_data_user = u; }
void AAudioStreamBuilder_setErrorCallback(AAudioStreamBuilder*, AAudioStream_errorCallback, void*) {}
aaudio_result_t AAudioStreamBuilder_openStream(AAudioStreamBuilder*, AAudioStream** s) { *s = reinterpret_cast<AAudioStream*>(&g_stream); return AAUDIO_OK; }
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

static int g_failures = 0;
#define CHECK(cond, msg) do { if (!(cond)) { ++g_failures; std::printf("FAIL: %s\n", msg); } } while (0)

namespace rex::audio { StereoFold GetStereoFold() { return StereoFold{}; } float GetOutputGain() { return 1.0f; } }
int32_t audio_target_depth_value = 20;
int32_t audio_underrun_fade_ms_value = 3;
bool audio_mute_value = false;
bool audio_android_low_latency_value = false;
bool audio_android_callback_nice_value = false;
int32_t audio_android_prefill_value = 3;

static constexpr uint32_t kFrameAddr = 0x1000;
static uint8_t g_guest[1 << 20];

// One run: returns the blocks the clock released, the queue's max, and the number of NaN samples.
struct RunResult { uint64_t released = 0; size_t queue_max = 0; uint64_t nan = 0; uint64_t pulled_blocks = 0; uint64_t pairs = 0; };

static RunResult RunDevice(int pattern /*0 = one block per pull, 1 = two blocks every other pull*/, double seconds, bool pace) {
  using Clock = std::chrono::steady_clock;
  rex::memory::g_arena = g_guest;
  rex::thread::Semaphore sem;
  sem.count = 3; sem.max = 16;
  rex::audio::AudioDriver::SetPendingInitialPermits(3);
  S4AAudioDriver drv(nullptr, &sem);
  audio_android_pace_value = pace;
  CHECK(drv.Initialize(), "Initialize");
  CHECK(drv.pace_on_.load() == pace, "pacer state as asked");

  std::atomic<bool> stop{false};
  std::atomic<uint64_t> produced{0};
  std::vector<double> make_times;  // seconds, when each block was made (producer thread only)
  const auto start_mark = std::chrono::steady_clock::now();
  // Producer: the game's audio worker. A permit is a block to make.
  std::thread producer([&] {
    while (!stop.load()) {
      if (sem.count.load() > 0) {
        sem.count.fetch_sub(1);
        float* f = reinterpret_cast<float*>(g_guest + kFrameAddr);
        for (int i = 0; i < 6 * 256; ++i) f[i] = 0.001f * float(produced.load() % 1000 + 1);
        drv.SubmitFrame(kFrameAddr);
        produced.fetch_add(1);
        make_times.push_back(std::chrono::duration<double>(std::chrono::steady_clock::now() - start_mark).count());
      } else {
        std::this_thread::sleep_for(std::chrono::microseconds(100));
      }
    }
  });

  RunResult res;
  std::vector<float> out(512 * 2);  // room for the pair pattern (512 frames)
  const auto t0 = Clock::now();
  const auto period = std::chrono::nanoseconds(5333333);
  uint64_t n = 0;
  auto next = t0;
  while (std::chrono::duration<double>(Clock::now() - t0).count() < seconds) {
    next += period;
    std::this_thread::sleep_until(next);
    // Pattern 1 pulls nothing on odd periods and two blocks on even ones (the same average).
    const bool pull = pattern == 0 || (n % 2 == 0);
    const int frames = pattern == 0 ? 256 : (n % 2 == 0 ? 512 : 0);
    if (pull && frames > 0) {
      std::memset(out.data(), 0, out.size() * sizeof(float));
      g_data_cb(reinterpret_cast<AAudioStream*>(&g_stream), g_data_user, out.data(), frames);
      for (int i = 0; i < frames * 2; ++i) if (!std::isfinite(out[i])) res.nan++;
      res.pulled_blocks += frames / 256;
    }
    const size_t w = drv.write_.load(), r = drv.read_.load();
    res.queue_max = std::max(res.queue_max, (w - r) / S4AAudioDriver::kBlockFloats);
    ++n;
  }
  stop.store(true);
  producer.join();
  drv.Shutdown();
  res.released = produced.load();
  // Pairs: blocks made less than 2.5 ms after the previous one (one period is 5.33 ms).
  uint64_t pairs = 0;
  for (size_t i = 1; i < make_times.size(); ++i) if (make_times[i] - make_times[i - 1] < 0.0025) ++pairs;
  res.pairs = pairs;
  return res;
}

int main() {
  const double kSeconds = 3.0;
  // A/B: the same two devices with the clock pacer off (the pull-driven top-up, the old path) and on.
  RunResult off_pairs = RunDevice(1, kSeconds, false);
  std::printf("pacer OFF, pairs every other pull: %llu blocks made, %llu pairs (<2.5 ms apart), queue max %zu\n",
              (unsigned long long)off_pairs.released, (unsigned long long)off_pairs.pairs, off_pairs.queue_max);
  RunResult a = RunDevice(0, kSeconds, true);
  const double expect = 187.5 * kSeconds;
  std::printf("one block per pull: %llu blocks made in %.1f s (expect ~%.0f), queue max %zu, pulled %llu\n",
              (unsigned long long)a.released, kSeconds, expect, a.queue_max, (unsigned long long)a.pulled_blocks);
  CHECK(std::fabs(double(a.released) - expect) <= expect * 0.03, "cadence within 3 % of 187.5 blocks/s");
  CHECK(a.queue_max <= 22, "queue stays near HI (20 blocks) on a steady device");
  CHECK(a.nan == 0, "no NaN");

  RunResult b = RunDevice(1, kSeconds, true);
  std::printf("pacer ON,  pairs every other pull: %llu blocks made, %llu pairs (<2.5 ms apart), queue max %zu\n",
              (unsigned long long)b.released, (unsigned long long)b.pairs, b.queue_max);
  CHECK(b.pairs * 20 <= b.released + 20, "pacer on: pairs under 5 % of the blocks");
  CHECK(std::fabs(double(b.released) - expect) <= expect * 0.05, "pairs do not change the cadence (within 5 %)");
  CHECK(b.queue_max <= 22, "queue bounded when the device pulls pairs");
  CHECK(b.nan == 0, "no NaN with pairs");

  std::printf(g_failures ? "FAILED: %d\n" : "ALL PACE CHECKS PASSED (0 failures)\n", g_failures);
  return g_failures ? 1 : 0;
}
