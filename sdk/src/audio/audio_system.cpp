/**
 ******************************************************************************
 * Xenia : Xbox 360 Emulator Research Project                                 *
 ******************************************************************************
 * Copyright 2022 Ben Vanik. All rights reserved.                             *
 * Released under the BSD license - see LICENSE in the root for more details. *
 ******************************************************************************
 *
 * @modified    Tom Clay, 2026 - Adapted for ReXGlue runtime
 */

#include <rex/assert.h>
#include <rex/audio/audio_driver.h>
#include <rex/audio/audio_system.h>
#include <rex/audio/flags.h>
#include <rex/audio/xma/decoder.h>
#include <rex/dbg.h>
#include <rex/logging.h>
#include <rex/math.h>
#include <rex/memory/ring_buffer.h>
#include <rex/platform.h>
#include <rex/stream.h>
#include <rex/string/buffer.h>
#include <rex/system/thread_state.h>
#include <rex/thread.h>
#include <rex/bottleneck.h>
#include <rex/cvar.h>
#include <rex/platform.h>
#include <rex/logging.h>
#include <algorithm>
#include <chrono>
#include <cstdint>
#if REX_PLATFORM_ANDROID
#include <sys/resource.h>
#include <sys/types.h>
#include <unistd.h>
#include <cerrno>
#endif

REXCVAR_DEFINE_INT32(
    audio_maxqframes, REX_PLATFORM_ANDROID ? 32 : 8, "Audio",
    "Max buffered audio frames (range 4-64). Lower reduces latency but may cause stuttering.");
// S4ep1-nx (Android): the game's audio frames are made only when the device takes one, so the queue starts empty and
// the device gets a gap whenever the worker wakes late. Frames made ahead at start (the semaphore's first count), up to
// audio_maxqframes. Default 3 on Android (about 16 ms), 0 elsewhere (no change).
REXCVAR_DEFINE_INT32(audio_android_prefill, REX_PLATFORM_ANDROID ? 3 : 0, "Audio",
                     "Android: audio frames the worker makes ahead when playback starts (0 = none, as before). "
                     "Each frame is 5.33 ms; the queue depth also limits it (audio_maxqframes).");
// S4ep1-nx (Android): the Audio Worker at THREAD_PRIORITY_AUDIO (nice -16, setpriority). SCHED_FIFO (the PC path,
// set_priority(15)) is refused to an Android app, so on Android it was never applied. Off = as before.
REXCVAR_DEFINE_BOOL(audio_android_nice, REX_PLATFORM_ANDROID ? true : false, "Audio",
                    "Android: the Audio Worker thread at nice -16 (Process.THREAD_PRIORITY_AUDIO), so the game's other "
                    "threads do not delay its frames.");
// S4ep1-nx (Android): the producer's own timing, every 10 s: how long each game audio frame takes to make (the guest
// callback), how long the worker waits for the device to ask for one, and the share of wall time it is busy. A frame
// is 5.33 ms of audio: a mean callback near or above that means the game cannot make audio as fast as the device
// plays it. Log only.
REXCVAR_DEFINE_BOOL(audio_android_producer_stats, REX_PLATFORM_ANDROID ? true : false, "Audio",
                    "Android: every 10 s, the audio worker's frame time, wait time and busy share (log only).");
REXCVAR_DEFINE_BOOL(audio_diag_critical_priority, false, "Audio",
                    "Diagnostic (PC only): Audio Worker and XMA Decoder at time-critical priority, "
                    "as on the Switch, where they run above the game threads and do not yield the "
                    "core while they have work");

// As with normal Microsoft, there are like twelve different ways to access
// the audio APIs. Early games use XMA*() methods almost exclusively to touch
// decoders. Later games use XAudio*() and direct memory writes to the XMA
// structures (as opposed to the XMA* calls), meaning that we have to support
// both.
//
// For ease of implementation, most audio related processing is handled in
// AudioSystem, and the functions here call off to it.
// The XMA*() functions just manipulate the audio system in the guest context
// and let the normal AudioSystem handling take it, to prevent duplicate
// implementations. They can be found in xboxkrnl_audio_xma.cc

namespace rex::audio {

namespace {
constexpr std::chrono::milliseconds kWorkerShutdownTimeout{500};
std::atomic<HookBeforeFrame> g_hook_before_frame{nullptr};
}  // namespace

void SetHookBeforeFrame(HookBeforeFrame hook) {
  g_hook_before_frame.store(hook, std::memory_order_release);
}

AudioSystem::AudioSystem(runtime::FunctionDispatcher* function_dispatcher)
    : memory_(function_dispatcher->memory()),
      function_dispatcher_(function_dispatcher),
      worker_running_(false) {
  std::memset(clients_, 0, sizeof(clients_));

  queued_frames_ = std::min(
      static_cast<uint32_t>(kMaximumQueuedFrames),
      std::max(static_cast<uint32_t>(REXCVAR_GET(audio_maxqframes)), static_cast<uint32_t>(4)));

#if REX_PLATFORM_ANDROID
  // S4ep1-nx: the frames made ahead at start (audio_android_prefill). Released per client in RegisterClient, so the count
  // a driver starts from is the one released here, not a side effect of a Release that is refused (see RegisterClient).
  initial_permits_ = std::min(queued_frames_, static_cast<uint32_t>(std::max(REXCVAR_GET(audio_android_prefill), 0)));
#else
  initial_permits_ = queued_frames_;
#endif

  for (size_t i = 0; i < kMaximumClientCount; ++i) {
    client_semaphores_[i] = rex::thread::Semaphore::Create(0, queued_frames_);
    assert_not_null(client_semaphores_[i]);
    wait_handles_[i] = client_semaphores_[i].get();
  }
  shutdown_event_ = rex::thread::Event::CreateAutoResetEvent(false);
  assert_not_null(shutdown_event_);
  wait_handles_[kMaximumClientCount] = shutdown_event_.get();

  xma_decoder_ = std::make_unique<rex::audio::XmaDecoder>(function_dispatcher_);

  resume_event_ = rex::thread::Event::CreateAutoResetEvent(false);
  assert_not_null(resume_event_);
}

AudioSystem::~AudioSystem() {
  if (xma_decoder_) {
    xma_decoder_->Shutdown();
  }
}

X_STATUS AudioSystem::Setup(system::KernelState* kernel_state) {
  X_STATUS result = xma_decoder_->Setup(kernel_state);
  if (result) {
    return result;
  }

  worker_running_ = true;
  worker_thread_ = system::object_ref<system::XHostThread>(
      new system::XHostThread(kernel_state, 128 * 1024, 0, [this]() {
        WorkerThreadMain();
        return 0;
      }));

  worker_thread_->set_name("Audio Worker");
  worker_thread_->Create();
#if REX_PLATFORM_WIN32
  // Diagnostic audio_diag_critical_priority: as on the Switch, above the game threads
  // (THREAD_PRIORITY_TIME_CRITICAL = 15).
  if (REXCVAR_GET(audio_diag_critical_priority) && worker_thread_->thread()) {
    worker_thread_->thread()->set_priority(15);
  }
#endif

  return X_STATUS_SUCCESS;
}

namespace {
// Producer statistics for audio_android_producer_stats (worker thread only).
struct ProducerStats {
  std::chrono::steady_clock::time_point window_start{};
  uint64_t frames = 0;
  uint64_t busy_ns = 0, worst_busy_ns = 0;
  uint64_t wait_ns = 0, worst_wait_ns = 0;
  void Report(std::chrono::steady_clock::time_point now) {
    if (window_start.time_since_epoch().count() == 0) {
      window_start = now;
      return;
    }
    const double wall_ms = std::chrono::duration<double, std::milli>(now - window_start).count();
    if (wall_ms < 10000.0) return;
    const double n = frames ? double(frames) : 1.0;
    // S4ep1-nx (2026-12-03): the window totals for the [bottleneck] line.
    rex::bottleneck::Add(rex::bottleneck::Stage::kAudioBusy, busy_ns);
    rex::bottleneck::Add(rex::bottleneck::Stage::kAudioWait, wait_ns);
    REXAPU_INFO("[audio] producer 10 s: {} frames made ({:.1f} a second, 187.5 needed); callback mean {:.2f} ms, "
                "worst {:.2f} ms (5.33 ms of audio per frame); waiting for the device mean {:.2f} ms, worst {:.2f} ms; "
                "busy {:.1f} percent of wall time",
                frames, frames * 1000.0 / wall_ms, busy_ns / 1e6 / n, worst_busy_ns / 1e6, wait_ns / 1e6 / n,
                worst_wait_ns / 1e6, 100.0 * (busy_ns / 1e6) / wall_ms);
    *this = ProducerStats{};
    window_start = now;
  }
};
ProducerStats g_producer;
}  // namespace

void AudioSystem::WorkerThreadMain() {
#if REX_PLATFORM_ANDROID
  // S4ep1-nx: THREAD_PRIORITY_AUDIO for this thread (see audio_android_nice). Whether the device grants nice -16 to an
  // app is not known beforehand: the [audio] line says which (accepted, or refused with errno).
  if (REXCVAR_GET(audio_android_nice)) {
    const pid_t tid = gettid();
    if (setpriority(PRIO_PROCESS, static_cast<id_t>(tid), -16) == 0) {
      REXAPU_INFO("[audio] worker thread tid {} at nice -16 (THREAD_PRIORITY_AUDIO)", tid);
    } else {
      REXAPU_WARN("[audio] setpriority(-16) refused for tid {}: errno {}", tid, errno);
    }
  }
#endif
  // Initialize driver and ringbuffer.
  Initialize();

  // Main run loop.
  uint32_t diag_pump_count = 0;
  while (worker_running_) {
    // These handles signify the number of submitted samples. Once we reach
    // 64 samples, we wait until our audio backend releases a semaphore
    // (signaling a sample has finished playing)
    const auto wait_start = std::chrono::steady_clock::now();
    auto result = rex::thread::WaitAny(wait_handles_, rex::countof(wait_handles_), true,
                                       std::chrono::milliseconds(500));
    if (REXCVAR_GET(audio_android_producer_stats) && result.first == rex::thread::WaitResult::kSuccess) {
      const auto waited = uint64_t(std::chrono::duration_cast<std::chrono::nanoseconds>(
                                       std::chrono::steady_clock::now() - wait_start).count());
      g_producer.wait_ns += waited;
      g_producer.worst_wait_ns = std::max(g_producer.worst_wait_ns, waited);
    }
    if (result.first == rex::thread::WaitResult::kFailed) {
      REXAPU_WARN("AudioWorker: WaitAny failed");
      continue;
    }

    if (result.first == rex::thread::WaitResult::kTimeout) {
      if (diag_pump_count < 5) {
        REXAPU_NOISY_DEBUG("AudioWorker: WaitAny timed out (no semaphore signals)");
      }
    }

    if (result.first == thread::WaitResult::kSuccess && result.second == kMaximumClientCount) {
      // Shutdown event signaled.
      if (paused_) {
        pause_fence_.Signal();
        thread::Wait(resume_event_.get(), false);
      }

      continue;
    }

    // Number of clients pumped
    bool pumped = false;
    if (result.first == rex::thread::WaitResult::kSuccess) {
      auto index = result.second;

      auto global_lock = global_critical_region_.Acquire();
      uint32_t client_callback = clients_[index].callback;
      uint32_t client_callback_arg = clients_[index].wrapped_callback_arg;
      if (client_callback) {  // (UnregisterClient waits for this callback: see there)
        dispatch_thread_ = std::this_thread::get_id();
        dispatching_client_.store(int(index), std::memory_order_release);
      }
      global_lock.unlock();

      if (client_callback) {
        if (diag_pump_count < 10) {
          REXAPU_DEBUG("AudioWorker: dispatching callback {:08X} with arg {:08X} for client {}",
                       client_callback, client_callback_arg, index);
        }
        if (const HookBeforeFrame hook = g_hook_before_frame.load(std::memory_order_acquire)) {
          hook(index);
        }
        SCOPE_profile_cpu_i("apu", "rex::audio::AudioSystem->client_callback");
        uint64_t args[] = {client_callback_arg};
        const auto call_start = std::chrono::steady_clock::now();
        function_dispatcher_->Execute(worker_thread_->thread_state(), client_callback, args,
                                      rex::countof(args));
        if (REXCVAR_GET(audio_android_producer_stats)) {
          const auto busy = uint64_t(std::chrono::duration_cast<std::chrono::nanoseconds>(
                                         std::chrono::steady_clock::now() - call_start).count());
          g_producer.frames++;
          g_producer.busy_ns += busy;
          g_producer.worst_busy_ns = std::max(g_producer.worst_busy_ns, busy);
          g_producer.Report(std::chrono::steady_clock::now());
        }
        dispatching_client_.store(-1, std::memory_order_release);
        if (diag_pump_count < 10) {
          REXAPU_DEBUG("AudioWorker: callback returned for client {}", index);
        }
        diag_pump_count++;
      } else {
        REXAPU_DEBUG("AudioWorker: semaphore signaled for client {} but callback is 0", index);
      }

      pumped = true;
    }

    if (!worker_running_) {
      break;
    }

    if (!pumped) {
      SCOPE_profile_cpu_i("apu", "Sleep");
      rex::thread::Sleep(std::chrono::milliseconds(500));
    }
  }
  worker_running_ = false;

  // TODO(benvanik): call module API to kill?
}

int AudioSystem::FindFreeClient() {
  for (size_t i = 0; i < kMaximumClientCount; i++) {
    auto& client = clients_[i];
    if (!client.in_use) {
      return i;
    }
  }

  return -1;
}

void AudioSystem::Initialize() {}

void AudioSystem::Shutdown() {
  if (!worker_running_) {
    return;
  }

  // Shut down XMA decoder first - its worker can stall in FFmpeg
  if (xma_decoder_) {
    xma_decoder_->Shutdown();
  }

  worker_running_ = false;
  shutdown_event_->Set();
  if (worker_thread_) {
    // The worker may be stuck inside a guest callback that is itself blocked on
    // guest objects (e.g. KeWaitForMultipleObjects), so terminating is the last
    // resort. Give it a chance to unwind first: TerminateThread abandons any
    // lock the thread holds, including the CRT heap lock.
    rex::thread::Thread* host_thread = worker_thread_->thread();
    bool exited = host_thread && rex::thread::Wait(host_thread, false, kWorkerShutdownTimeout) ==
                                     rex::thread::WaitResult::kSuccess;
    if (!exited) {
      REXAPU_WARN("Audio worker did not exit within {} ms; terminating",
                  kWorkerShutdownTimeout.count());
      worker_thread_->Terminate(0);
    }
    worker_thread_.reset();
  }

  // Destroy all active client drivers (closes SDL audio devices, stopping
  // callback threads) before the semaphores they reference are destroyed.
  for (size_t i = 0; i < kMaximumClientCount; i++) {
    if (clients_[i].in_use) {
      DestroyDriver(clients_[i].driver);
      if (clients_[i].wrapped_callback_arg) {
        memory()->SystemHeapFree(clients_[i].wrapped_callback_arg);
      }
      clients_[i] = {nullptr, 0, 0, 0, false};
    }
  }
}

X_STATUS AudioSystem::RegisterClient(uint32_t callback, uint32_t callback_arg, size_t* out_index) {
  REXAPU_DEBUG("AudioSystem::RegisterClient: callback={:08X} callback_arg={:08X}", callback,
               callback_arg);
  auto global_lock = global_critical_region_.Acquire();

  auto index = FindFreeClient();
  assert_true(index >= 0);
  REXAPU_DEBUG("AudioSystem::RegisterClient: using client index={} queued_frames={}", index,
               queued_frames_);

  auto client_semaphore = client_semaphores_[index].get();
  // S4ep1-nx: release exactly initial_permits_ (zero is not a valid release, so none is made then). The old code released
  // the whole queue, which the semaphore refused on Android (prefill + queue > maximum): the prefill worked only by that
  // refusal, and the driver's count started at zero while 3 permits were really there.
  if (initial_permits_ > 0) {
    auto ret = client_semaphore->Release(initial_permits_, nullptr);
    assert_true(ret);
  }
  AudioDriver::SetPendingInitialPermits(initial_permits_);

  AudioDriver* driver;
  auto result = CreateDriver(index, client_semaphore, &driver);
  if (XFAILED(result)) {
    return result;
  }
  assert_not_null(driver);

  uint32_t ptr = memory()->SystemHeapAlloc(0x4);
  memory::store_and_swap<uint32_t>(memory()->TranslateVirtual(ptr), callback_arg);

  clients_[index] = {driver, callback, callback_arg, ptr, true};
  REXLOG_INFO("[audio] render driver client {} registered (callback {:08X})", index, callback);

  if (out_index) {
    *out_index = index;
  }

  return X_STATUS_SUCCESS;
}

void AudioSystem::SubmitFrame(size_t index, uint32_t samples_ptr) {
  SCOPE_profile_cpu_f("apu");

  static uint32_t submit_count = 0;
  if (submit_count < 10) {
    REXAPU_DEBUG("AudioSystem::SubmitFrame called: index={} samples_ptr={:08X}", index,
                 samples_ptr);
    submit_count++;
  }

  auto global_lock = global_critical_region_.Acquire();
  assert_true(index < kMaximumClientCount);
  // banjo-nx: a frame for a client that is no longer registered has nowhere to go. Banjo destroys and recreates
  // its audio renderer about ten seconds into start-up; a callback of the old client that was still running when
  // it was unregistered arrived here and called through a null driver (the console's start-up crash of 2026-10-14,
  // twice out of two starts at 1020 MHz, where that callback takes longest).
  if (index >= kMaximumClientCount || clients_[index].driver == nullptr) [[unlikely]] {
    static std::atomic<uint32_t> dropped{0};
    if (dropped.fetch_add(1, std::memory_order_relaxed) < 8)
      REXLOG_WARN("[audio] frame for render driver client {} dropped: it is not registered", index);
    return;
  }
  (clients_[index].driver)->SubmitFrame(samples_ptr);
}

void AudioSystem::UnregisterClient(size_t index) {
  SCOPE_profile_cpu_f("apu");

  auto global_lock = global_critical_region_.Acquire();
  assert_true(index < kMaximumClientCount);
  // banjo-nx: the console's kernel does not return from this call while the client's callback is running; here the
  // worker thread may be in the middle of it (it took the callback under this lock and released the lock to run
  // it). Wait for that callback to return before the driver and the callback's argument go away: the lock is given
  // up while waiting, since the callback itself submits its frame under it. Bounded, in case the callback is
  // waiting for something the caller holds, and not when the callback itself unregisters.
  if (dispatching_client_.load(std::memory_order_acquire) == int(index) &&
      std::this_thread::get_id() != dispatch_thread_) {
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(250);
    bool returned = false;
    for (;;) {
      global_lock.unlock();
      rex::thread::Sleep(std::chrono::microseconds(200));
      global_lock.lock();
      if (dispatching_client_.load(std::memory_order_acquire) != int(index)) {
        returned = true;
        break;
      }
      if (std::chrono::steady_clock::now() >= deadline) break;
    }
    REXLOG_INFO("[audio] render driver client {}: unregistered while its callback was running; {}", index,
                returned ? "waited for it to return" : "it did not return within 250 ms");
  }
  REXLOG_INFO("[audio] render driver client {} unregistered (callback {:08X}, driver {})", index,
              clients_[index].callback, clients_[index].driver ? "present" : "none");
  if (clients_[index].driver == nullptr) {  // (not registered: nothing to destroy)
    clients_[index] = {nullptr, 0, 0, 0, false};
    return;
  }
  DestroyDriver(clients_[index].driver);
  memory()->SystemHeapFree(clients_[index].wrapped_callback_arg);
  clients_[index] = {nullptr, 0, 0, 0, false};

  // Drain the semaphore of its count.
  auto client_semaphore = client_semaphores_[index].get();
  rex::thread::WaitResult wait_result;
  do {
    wait_result = rex::thread::Wait(client_semaphore, false, std::chrono::milliseconds(0));
  } while (wait_result == rex::thread::WaitResult::kSuccess);
  assert_true(wait_result == rex::thread::WaitResult::kTimeout);
}

bool AudioSystem::Save(stream::ByteStream* stream) {
  stream->Write(kAudioSaveSignature);

  // Count the number of used clients first.
  // Any gaps should be handled gracefully.
  uint32_t used_clients = 0;
  for (size_t i = 0; i < kMaximumClientCount; i++) {
    if (clients_[i].in_use) {
      used_clients++;
    }
  }

  stream->Write(used_clients);
  for (uint32_t i = 0; i < kMaximumClientCount; i++) {
    auto& client = clients_[i];
    if (!client.in_use) {
      continue;
    }

    stream->Write(i);
    stream->Write(client.callback);
    stream->Write(client.callback_arg);
    stream->Write(client.wrapped_callback_arg);
  }

  return true;
}

bool AudioSystem::Restore(stream::ByteStream* stream) {
  if (stream->Read<uint32_t>() != kAudioSaveSignature) {
    REXAPU_ERROR("AudioSystem::Restore - Invalid magic value!");
    return false;
  }

  uint32_t num_clients = stream->Read<uint32_t>();
  for (uint32_t i = 0; i < num_clients; i++) {
    auto id = stream->Read<uint32_t>();
    assert_true(id < kMaximumClientCount);

    auto& client = clients_[id];

    // Reset the semaphore and recreate the driver ourselves.
    if (client.driver) {
      UnregisterClient(id);
    }

    client.callback = stream->Read<uint32_t>();
    client.callback_arg = stream->Read<uint32_t>();
    client.wrapped_callback_arg = stream->Read<uint32_t>();

    client.in_use = true;

    auto client_semaphore = client_semaphores_[id].get();
    if (initial_permits_ > 0) {
      auto ret = client_semaphore->Release(initial_permits_, nullptr);
      assert_true(ret);
    }
    AudioDriver::SetPendingInitialPermits(initial_permits_);

    AudioDriver* driver = nullptr;
    auto status = CreateDriver(id, client_semaphore, &driver);
    if (XFAILED(status)) {
      REXAPU_ERROR(
          "AudioSystem::Restore - Call to CreateDriver failed with status "
          "{:08X}",
          status);
      return false;
    }

    assert_not_null(driver);
    client.driver = driver;
  }

  return true;
}

void AudioSystem::Pause() {
  if (paused_) {
    return;
  }
  paused_ = true;

  // Kind of a hack, but it works.
  shutdown_event_->Set();
  pause_fence_.Wait();

  xma_decoder_->Pause();
}

void AudioSystem::Resume() {
  if (!paused_) {
    return;
  }
  paused_ = false;

  resume_event_->Set();

  xma_decoder_->Resume();
}

}  // namespace rex::audio
