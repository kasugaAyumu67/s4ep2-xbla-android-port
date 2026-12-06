// S4ep1-nx (2026-11-15): the game-speed line. The frame pacer's per-frame step (sub_82488958) is counted here, for the
// pacer fix in the Present hook (s4::g_pacer_entries, gpu/d3d/hooks/draw.cpp) and for one log line every 10 s of real
// time: 600 pacer steps in 10 s is full speed. Trimmed for 0.5.0 from the slow-motion investigation's counters (the
// main loop, deadline waits, D3D interrupts and swap-done callbacks; docs/progress-log.md, 2026-11-15).
#include <rex/bottleneck.h>
#include <rex/cvar.h>
#include <rex/graphics/command_processor.h>
#include <rex/ui/presentation_pacer.h>
#include <rex/hook.h>
#include <rex/platform.h>
#include <rex/logging.h>
#include <rex/system/xmemory.h>

#include "s4/s4_pacer.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <string>
#include <thread>

#if REX_PLATFORM_ANDROID
#include <dlfcn.h>
#include <sys/types.h>
#include <unistd.h>
#endif

REX_EXTERN(__imp__sub_82488958);

namespace s4 {
void AspectProbeOnce(uint8_t* base);  // src/s4/s4_aspect_probe.cpp
}  // namespace s4

namespace {
std::atomic<uint32_t> g_pacer{0};

int64_t NowNs() {
  return std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now().time_since_epoch())
      .count();
}

#if REX_PLATFORM_ANDROID
// S4ep1-nx (Android): the frame cap. The game's frame thread steps on the Present's event and again on its 16.667 ms
// deadline, whichever comes first. The Present hook that holds back the second step (s4_pacer_fix, draw.cpp) is
// Renut's and is not built for Android, so a late frame gets two steps close together: the [s4 speed] line measured
// 770-800 steps in 10 s at a steady 60 swaps a second (600 is full speed), so the game's logic ran about 1.3x.
// This holds each step to at least one 60 Hz period after the previous one. It only delays a step that would come
// early; a frame longer than 16.67 ms is not changed.
REXCVAR_DEFINE_BOOL(s4_pacer_cap, false, "S4ep1-nx",
                    "Android: the frame thread takes no two steps less than one 60 Hz period apart, so the game "
                    "runs at 60 steps a second (it ran about 1.3x without this). Default off: on the 2026-12-02 "
                    "Poco log it held about 97 percent of the steps and the guest swaps fell from about 60 to about "
                    "45 a second. On: the cap as tested.");

// S4ep1-nx (Android): the Performance Hint API is loaded with dlsym, so the game still links for API 28 (minSdk 29).
REXCVAR_DEFINE_BOOL(s4_perf_hint, true, "S4ep1-nx",
                    "Android: report the guest's own work per frame (not the frame interval, which holds the pacer's "
                    "wait) to the Performance Hint API, so the system raises the frame thread's clocks when the work "
                    "nears 16.67 ms. Android 13 or newer; older systems log that there is no hint.");
// S4ep1-nx (2026-12-03): the cap's deadlines. On (default): a fixed grid of 60 Hz deadlines (ShiftGlue's
// PresentationDeadlineScheduler, see sdk/include/rex/ui/presentation_pacer.h). Off: the 2026-12-02 rule, where each
// step's earliest time is the previous step's entry plus one period. That rule drifts later with every held step, and
// the Poco log of 2026-12-02 showed it holding 97 percent of the steps and the swaps falling from 60 to 45 a second.
// Only used when s4_pacer_cap is on. Still untested on the device: compare the [s4 cap] and [fps] lines both ways.
REXCVAR_DEFINE_BOOL(s4_pacer_cap_fixed_grid, true, "S4ep1-nx",
                    "Android: with s4_pacer_cap on, hold steps to a fixed 60 Hz grid (no drift). Off = the earlier rule "
                    "(each step at least one period after the previous step's entry).");
// S4ep1-nx (Android): the Present hold of s4_pacer_fix (Renut's draw.cpp), ported to the game's own Present wrapper
// (sub_8249E2F8), which both Renut and the Vulkan path run.
REXCVAR_DEFINE_BOOL(s4_android_pacer_hold, true, "S4ep1-nx",
                    "Android: a Present that comes after a deadline step does not wake the frame thread again (the "
                    "Switch's s4_pacer_fix, for the Vulkan path). Off = the game's own rule.");

constexpr int64_t kFramePeriodNs = 16666667;  // 60 Hz
int64_t g_cap_last_enter_ns = 0;              // frame thread only, like the frame stats below
uint32_t g_cap_held = 0;                      // steps that were delayed, per 10 s window
int64_t g_cap_waited_ns = 0;                  // time spent delaying them, per 10 s window
int64_t g_cap_step_wait_ns = 0;               // the wait of the step being entered now (0 if none)

// Sleeps until the deadline, then spins the last 500 us (ShiftGlue's SleepUntil, same tail as its presenter). The sleep
// alone overshoots by up to about a millisecond on Android, which would move the next step's deadline.
void SleepUntilDeadline(std::chrono::steady_clock::time_point deadline) {
  using Clock = std::chrono::steady_clock;
  constexpr auto kSpin = std::chrono::microseconds(500);
  if (Clock::now() < deadline - kSpin) {
    std::this_thread::sleep_until(deadline - kSpin);
  }
  while (Clock::now() < deadline) {
    std::this_thread::yield();
  }
}

// Returns the time of this step: the entry time, or the time after the wait if the step was too early.
int64_t CapFrameStep(int64_t enter_ns) {
  g_cap_step_wait_ns = 0;
  if (REXCVAR_GET(s4_pacer_cap_fixed_grid)) {
    static rex::ui::PresentationDeadlineScheduler scheduler;  // frame thread only
    const rex::ui::PresentationPacingDecision plan = scheduler.Plan(enter_ns, 60);
    if (plan.wait_ns > 0) {
      SleepUntilDeadline(std::chrono::steady_clock::time_point(std::chrono::nanoseconds(plan.deadline_ns)));
      const int64_t after_ns = NowNs();
      g_cap_held++;
      g_cap_step_wait_ns = after_ns - enter_ns;
      g_cap_waited_ns += g_cap_step_wait_ns;
      enter_ns = after_ns;
    }
    g_cap_last_enter_ns = enter_ns;
    return enter_ns;
  }
  if (g_cap_last_enter_ns != 0) {
    const int64_t earliest = g_cap_last_enter_ns + kFramePeriodNs;
    if (enter_ns < earliest) {
      SleepUntilDeadline(std::chrono::steady_clock::time_point(std::chrono::nanoseconds(earliest)));
      const int64_t after_ns = NowNs();
      g_cap_held++;
      g_cap_step_wait_ns = after_ns - enter_ns;
      g_cap_waited_ns += g_cap_step_wait_ns;
      enter_ns = after_ns;
    }
  }
  g_cap_last_enter_ns = enter_ns;
  return enter_ns;
}
#endif

#if REX_PLATFORM_ANDROID
// Performance Hint API (Android 13+), loaded at run time (see s4_perf_hint). The frame thread (the one that enters the
// pacer) gets a session with its own thread id. What is reported is the guest's work per frame, the time between two
// pacer steps minus the pacer's own wait: Android's guidance is to report the actual work of the critical path, and
// the old report (the whole interval, pacer wait included) would have told the system the frame was nearly idle.
struct APerformanceHintManager;
struct APerformanceHintSession;
using PfnHintGetManager = APerformanceHintManager* (*)();
using PfnHintCreateSession = APerformanceHintSession* (*)(APerformanceHintManager*, const int32_t*, size_t, int64_t);
using PfnHintReport = int (*)(APerformanceHintSession*, int64_t);
PfnHintGetManager g_hint_get_manager = nullptr;
PfnHintCreateSession g_hint_create_session = nullptr;
PfnHintReport g_hint_report = nullptr;
APerformanceHintSession* g_hint_session = nullptr;
pid_t g_hint_tid = 0;
bool g_hint_tried = false;

void CreateHintSession(pid_t tid) {
  void* lib = dlopen("libandroid.so", RTLD_NOW);
  if (lib) {
    g_hint_get_manager = reinterpret_cast<PfnHintGetManager>(dlsym(lib, "APerformanceHint_getManager"));
    g_hint_create_session = reinterpret_cast<PfnHintCreateSession>(dlsym(lib, "APerformanceHint_createSession"));
    g_hint_report = reinterpret_cast<PfnHintReport>(dlsym(lib, "APerformanceHint_reportActualWorkDuration"));
  }
  if (!g_hint_get_manager || !g_hint_create_session || !g_hint_report) {
    REXLOG_INFO("[s4 hint] no Performance Hint API on this system (Android 13 or newer); no hint");
    return;
  }
  APerformanceHintManager* manager = g_hint_get_manager();
  if (!manager) {
    REXLOG_INFO("[s4 hint] no performance hint manager on this device; no hint");
    return;
  }
  const int32_t tids[1] = {static_cast<int32_t>(tid)};
  g_hint_session = g_hint_create_session(manager, tids, 1, 16666667);
  if (g_hint_session) {
    g_hint_tid = tid;
    REXLOG_INFO("[s4 hint] session created for the frame thread {}, target 16.67 ms, reporting the guest's own work",
                tid);
  } else {
    REXLOG_WARN("[s4 hint] APerformanceHint_createSession failed; no hint");
  }
}

void ReportPerformanceHint(int64_t work_ns) {
  if (!REXCVAR_GET(s4_perf_hint)) return;
  const pid_t tid = gettid();
  if (!g_hint_tried) {
    g_hint_tried = true;
    CreateHintSession(tid);
  }
  if (!g_hint_session || tid != g_hint_tid || work_ns <= 0) return;
  g_hint_report(g_hint_session, work_ns);
}
#endif

// S4ep1-nx (2026-12-03): one line per 10 s with the stage times (rex/bottleneck.h), and which limits it crosses. The
// thresholds are the ones the port's own logs have used; they say where to look, they do not decide the cause.
REXCVAR_DEFINE_BOOL(s4_bottleneck_log, REX_PLATFORM_ANDROID ? true : false, "S4ep1-nx",
                    "Every 10 s: the [bottleneck] lines (the stage times and the limits crossed). Log only.");

void ReportBottlenecks() {
  if (!REXCVAR_GET(s4_bottleneck_log)) return;
  using S = rex::bottleneck::Stage;
  uint64_t v[static_cast<uint32_t>(S::kCount)] = {};
  rex::bottleneck::TakeAll(v);
  auto at = [&](S s) { return v[static_cast<uint32_t>(s)]; };
  static uint64_t memexport_last = 0;
  const uint64_t memexport_total = rex::graphics::MemexportSkipCount();
  const uint64_t memexport = memexport_total - memexport_last;
  memexport_last = memexport_total;

  const double wall_ns = 10e9;
  const double steps = at(S::kFrameSteps) ? double(at(S::kFrameSteps)) : 1.0;
  const double guest_ms = double(at(S::kGuestWork)) / 1e6 / steps;
  const double pacer_ms = double(at(S::kPacerWait)) / 1e6 / steps;
  const double present_pct = 100.0 * double(at(S::kPresentAcquire) + at(S::kPresentWait)) / wall_ns;
  const double busy_pct = 100.0 * double(at(S::kAudioBusy)) / wall_ns;
  const uint64_t xma = at(S::kXmaFrames), xma_odd = at(S::kXmaNot48k);
  const uint64_t gaps20 = at(S::kDeviceGap20), gaps40 = at(S::kDeviceGap40), silence = at(S::kAudioSilence);
  const uint64_t steps10 = at(S::kFrameSteps);

  REXLOG_INFO("[bottleneck] 10 s numbers: guest work {:.2f} ms per step (pacer wait {:.2f} ms); steps {} (600 = full "
              "speed); presenter acquire+present {:.1f} % of the time; audio producer busy {:.1f} %; audio silence {} "
              "frames; device gaps over 20 ms {}, over 40 ms {}; XMA {} frames, {} not at 48 kHz; memexport skipped {}",
              guest_ms, pacer_ms, steps10, present_pct, busy_pct, silence, gaps20, gaps40, xma, xma_odd, memexport);

  std::string limits;
  auto flag = [&](const std::string& text) {
    limits += limits.empty() ? "" : "; ";
    limits += text;
  };
  if (guest_ms > 8.0) flag("game CPU: guest work above 8 ms a step");
  if (present_pct > 30.0) flag("presenter waits: acquire and present take over 30 % of the time (display or FIFO)");
  if (busy_pct > 50.0) flag("audio producer busy above 50 %");
  if (gaps20 > 0) flag("device audio gaps over 20 ms (the callback is late)");
  if (gaps40 > 0) flag("device audio gaps over 40 ms");
  if (silence > 0) flag("audio silence from missing frames");
  if (xma_odd > 0) flag("XMA frames at a rate other than 48 kHz (not resampled in the decoder)");
  if (memexport > 0) flag("memexport draws skipped (the GPU lacks a feature)");
  if (steps10 > 650) flag("pacer steps above 650 per 10 s (logic faster than 60 Hz)");
  if (steps10 > 0 && steps10 < 550) flag("pacer steps below 550 per 10 s (logic slower than 60 Hz)");
  REXLOG_INFO("[bottleneck] 10 s limits: {}", limits.empty() ? std::string("none over the thresholds") : limits);
}

void MaybeReport() {
  static std::atomic<int64_t> next{0};
  const int64_t now = std::chrono::duration_cast<std::chrono::milliseconds>(
                          std::chrono::steady_clock::now().time_since_epoch())
                          .count();
  int64_t due = next.load(std::memory_order_relaxed);
  if (due == 0) {
    next.compare_exchange_strong(due, now + 10000);
    return;
  }
  if (now < due || !next.compare_exchange_strong(due, now + 10000))
    return;
  REXLOG_INFO("[s4 speed] 10 s: pacer steps {} (600 = full speed); Presents that woke the frame thread {}, held back {}, "
              "Presents with no frame-thread object {}",
              g_pacer.exchange(0), s4::g_present_wakes.exchange(0), s4::g_present_skips.exchange(0),
              s4::g_present_no_obj.exchange(0));
  ReportBottlenecks();
#if REX_PLATFORM_ANDROID
  REXLOG_INFO("[s4 cap] 10 s: frame cap {} (60 Hz); steps held back {}, waited {:.1f} ms in total",
              REXCVAR_GET(s4_pacer_cap) ? "on" : "off", g_cap_held, double(g_cap_waited_ns) / 1e6);
  g_cap_held = 0;
  g_cap_waited_ns = 0;
#endif
}

// Frame split for the frame thread, every 5 s: the time between two pacer entries (the frame interval), the time
// spent inside the pacer (its own waits), and the rest (the guest's CPU work). The Android frame cap's wait is
// subtracted too, so the guest work line stays the guest's own time. Log only; the cap is the only behavior here.
struct FrameStats {
  uint32_t frames = 0;
  int64_t interval_sum = 0, interval_max = 0;
  int64_t pacer_sum = 0, pacer_max = 0;
  int64_t work_sum = 0, work_max = 0;
  uint32_t over_33ms = 0;  // frames whose interval passed 33.3 ms (two 60 Hz periods): a visible hitch
};
FrameStats g_frame_stats;
int64_t g_frame_report_due_ns = 0;
int64_t g_frame_prev_entry_ns = 0;  // the previous step's entry, after its cap wait
int64_t g_frame_prev_pacer_ns = 0;  // the previous step's time inside the pacer

// Returns the guest's work for the interval (the time not spent in the pacer or the cap's wait).
int64_t AddFrameSample(int64_t interval_ns, int64_t pacer_ns, int64_t cap_ns) {
  FrameStats& st = g_frame_stats;
  st.frames++;
  if (interval_ns > 33333333) st.over_33ms++;
  const int64_t own_ns = pacer_ns + cap_ns;
  const int64_t work_ns = interval_ns > own_ns ? interval_ns - own_ns : 0;
  st.interval_sum += interval_ns;
  st.interval_max = std::max(st.interval_max, interval_ns);
  st.pacer_sum += pacer_ns;
  st.pacer_max = std::max(st.pacer_max, pacer_ns);
  st.work_sum += work_ns;
  st.work_max = std::max(st.work_max, work_ns);
  // S4ep1-nx (2026-12-03): the per-step totals for the [bottleneck] line.
  rex::bottleneck::Add(rex::bottleneck::Stage::kGuestWork, uint64_t(work_ns));
  rex::bottleneck::Add(rex::bottleneck::Stage::kPacerWait, uint64_t(pacer_ns));
  rex::bottleneck::Add(rex::bottleneck::Stage::kFrameSteps, 1);

  const int64_t now = NowNs();
  if (g_frame_report_due_ns == 0) {
    g_frame_report_due_ns = now + 5000000000LL;
    return work_ns;
  }
  if (now < g_frame_report_due_ns) return work_ns;
  g_frame_report_due_ns = now + 5000000000LL;
  if (st.frames == 0) return work_ns;
  auto ms = [](int64_t ns) { return double(ns) / 1e6; };
  const double n = double(st.frames);
  REXLOG_INFO("[s4 frame] 5 s: {} frames; interval mean {:.2f} worst {:.2f} ms; pacer wait mean {:.2f} worst {:.2f} ms; "
              "guest work mean {:.2f} worst {:.2f} ms; over 33 ms {}",
              st.frames, ms(st.interval_sum) / n, ms(st.interval_max), ms(st.pacer_sum) / n, ms(st.pacer_max),
              ms(st.work_sum) / n, ms(st.work_max), st.over_33ms);
  st = FrameStats{};
  return work_ns;
}

}  // namespace

REX_HOOK_RAW(sub_82488958) {
  s4::AspectProbeOnce(base);  // S4ep1-nx (2026-12-05): log only, once
  g_pacer.fetch_add(1, std::memory_order_relaxed);
  s4::g_pacer_entries.fetch_add(1, std::memory_order_release);
  MaybeReport();
  const int64_t raw_enter_ns = NowNs();
  // The interval since the previous step's entry holds that step's pacer wait and this frame's guest work; the cap
  // waits of this step come after raw_enter_ns, so they are not in it.
  if (g_frame_prev_entry_ns != 0) {
    const int64_t work_ns = AddFrameSample(raw_enter_ns - g_frame_prev_entry_ns, g_frame_prev_pacer_ns, 0);
#if REX_PLATFORM_ANDROID
    ReportPerformanceHint(work_ns);
#else
    (void)work_ns;
#endif
  }
  int64_t enter_ns = raw_enter_ns;
#if REX_PLATFORM_ANDROID
  if (REXCVAR_GET(s4_pacer_cap)) {
    enter_ns = CapFrameStep(enter_ns);
  }
#endif
  __imp__sub_82488958(ctx, base);
  const int64_t leave_ns = NowNs();
  g_frame_prev_entry_ns = enter_ns;
  g_frame_prev_pacer_ns = leave_ns - enter_ns;
}

#if REX_PLATFORM_ANDROID
// S4ep1-nx (Android): s4_pacer_fix for the Vulkan path. The game's Present wrapper (sub_8249E2F8) draws the frame, then
// wakes the frame thread through the object at 0x82586118 (sub_82223E98 and sub_82488738 set its event and deadline).
// On a late frame the pacer has already made a deadline step, so the wake would step the frame thread twice close
// together. Here such a Present runs with the object word cleared, so its tail does not wake the thread; the word is
// put back afterwards unless the game changed it. Renut's draw.cpp does the same check before the wake.
REXCVAR_DEFINE_BOOL(s4_android_pacer_hold_alternate, false, "S4ep1-nx",
                    "Android: the alternate Present hold rule (never two held in a row). Off = the original rule. Tested 2026-12-04: "
                    "steps fell from about 700 to about 300 per 10 s, so it stays off.");
REXCVAR_DEFINE_BOOL(s4_android_pacer_hold_log, false, "S4ep1-nx",
                    "Android diagnostic: log each held Present (the 10 s line counts them anyway).");
REX_EXTERN(__imp__sub_8249E2F8);
namespace {
constexpr uint32_t kFrameObjSlot = 0x82586118;
uint32_t g_hold_entries_at_last = 0;
bool g_hold_last_held = false;  // the previous Present was held back (s4_android_pacer_hold_alternate)
bool g_hold_last_woke = false;  // the previous Present woke the frame thread (original rule)
}  // namespace

REX_HOOK_RAW(sub_8249E2F8) {
  auto* slot = rex::memory::GuestPtr<rex::be_u32*>(base, kFrameObjSlot);
  const uint32_t obj = uint32_t(*slot);
  const uint32_t entries = s4::g_pacer_entries.load(std::memory_order_acquire);
  const uint32_t since = entries - g_hold_entries_at_last;
  g_hold_entries_at_last = entries;
  // Original rule (default): hold when a step happened since the last Present, and two steps if that one woke.
  // Alternate rule (s4_android_pacer_hold_alternate, 2026-12-04): never two held in a row. Its first try, on the
  // 2026-12-04 log, cut the pacer steps from about 700 to about 300 per 10 s and the game fell to 5-11 fps.
  const bool enabled = REXCVAR_GET(s4_android_pacer_hold) && obj != 0;
  const bool hold = REXCVAR_GET(s4_android_pacer_hold_alternate)
                        ? enabled && since > 0 && !g_hold_last_held
                        : enabled && since > (g_hold_last_woke ? 1u : 0u);
  g_hold_last_held = hold;
  g_hold_last_woke = obj != 0 && !hold;
  if (hold) {
    s4::g_present_skips.fetch_add(1, std::memory_order_relaxed);
    if (REXCVAR_GET(s4_android_pacer_hold_log)) {
      REXLOG_INFO("[s4 hold] Present held back: {} pacer steps since the last one", since);
    }
    *slot = rex::be_u32(0);
    __imp__sub_8249E2F8(ctx, base);
    if (uint32_t(*slot) == 0) *slot = rex::be_u32(obj);
    return;
  }
  if (obj != 0) {
    s4::g_present_wakes.fetch_add(1, std::memory_order_relaxed);
  } else {
    s4::g_present_no_obj.fetch_add(1, std::memory_order_relaxed);
  }
  __imp__sub_8249E2F8(ctx, base);
}
#endif
