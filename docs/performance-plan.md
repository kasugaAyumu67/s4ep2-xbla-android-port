# Performance plan (Android port)

Based on: the Android log of 2026-12-01 (Poco X8 Pro Max, Mali-G925, 2772x1280), and a comparison with the original
S4ep1-nx tree (S4ep1-nx-main, the Switch/Renut version) in docs/progress-log.md and app/src/s4/.

## What the device log shows

- Guest swaps: 35 to 54 per second in the first minute, then a plateau of 11 to 13 per second for about four minutes.
  The plateau is sustained, not a series of hitches.
- Pipeline creation during play: 122 "Creating graphics pipeline state" lines; 61 of them on thread t7817.
- The shipped shader cache was not used in this session (no "[shaders] copied the shipped" line). Every pipeline was
  created from scratch.
- Memexport draws were not skipped in this session. The skip path logs an error once; the log has no such line.
- Audio: no silence, no missing frames. Disk reads: about 40 MB in total, worst 4.6 ms. Neither is the bottleneck.
- The menu saved handheld height 360, and the rate stayed at 11 to 13 per second. The bottleneck is not the pixel count.
- vsync was switched off in the menu at 13:23:03.

## What the original NX project found (and the port does not have)

1. The game's frame pacer (sub_82488958) interacts with the Present wrapper (sub_82223E98). With a frame later than
   16.7 ms it gives a deadline step and then a Present step, so the frame thread steps twice in the same window. The
   NX fix (s4_pacer_fix, app/src/renut_engine/gpu/d3d/hooks/draw.cpp) holds back a Present that follows a deadline
   step. Measured on the Switch: the game ran up to 1.45x in the GPU dips, and the step rate went from 77 to 87 a
   second down to 60 at 60 fps (progress-log.md, Switch test 2).
2. Runtime shader compiles caused the stutter (43 draws waited for a compile, 7.7 s in all, in test 1). The fix was a
   variant cache shipped with the game (deko3d_shaders.bin). The Android equivalent is shipped_shaders, which the
   port already has, but it was not active in this session.
3. The resolution scale was wrong for 1920x1080 targets (Renut scales by height / 720). That is specific to Renut.

## Why the port does not have item 1

- app/CMakeLists-android.cmake does not compile draws.cpp (the Renut Present hook) or s4_speed_diag.cpp (the pacer
  counter). The Android build uses the Xenos GPU plugin on Vulkan, not Renut.
- The Android log has no "[s4 speed]" or pacer line. That is consistent with the hook not running.

## Plan

Phase 1: measure (no behavior change)
- Compile s4_speed_diag.cpp on Android, so the pacer counter (steps and entries) is logged every 10 s.
- Add per-5 s lines: guest CPU time per frame, time in the command processor, time waiting in present, pipeline
  creations and their total time, and the number of memexport draws skipped (currently logged once).
- Add a frame-time histogram for frames over 33 ms.

Phase 2: test (menu A/B, same scene, 60 s each, one numbered log per run)
- Handheld height 360 against 540. If the rate does not move, the bottleneck is not on the GPU pixel side.
- VSync on against off.
- The same scene twice in a row: pipeline creations should fall in the second run if the shipped cache works.

Phase 3: port the NX fixes that apply to Vulkan
- Port the pacer hold (s4_pacer_fix) to Android, behind a cvar, so it can be switched off. Needs a Present hook on the
  Vulkan path. Verify with the pacer counter from phase 1.
- Make sure the shipped shader cache is active on Android and creates the stored pipelines at start-up.

Phase 4: CPU and GPU work, once phases 1 to 3 show which one limits
- If the guest thread is at 100 %: profile the hot guest code (banjo_hot_* is already in the port; check the PGO
  build), and try the Android Performance Hint API (Android 13+), as Liberty Recompiled does on Mali.
- If the GPU is the limit: the memexport compute fallback (untested), the RGBA16 fallback for 10_11_11 and 11_11_10,
  and fillModeNonSolid (currently off, so line and point primitives draw solid).

## Not portable as is

The NX Renut optimizations (banjo_ring_*, masseffect_native_*, the EDRAM memo, the vertex persistent ring) are tied
to the deko3d/Renut backend. The Android build does not use them. Their ideas could be re-done for Vulkan later, but
they are not a first step.

## Status

### Phase 3 (first step): frame cap on Android, changed, NOT yet run on a device

- app/src/s4/s4_speed_diag.cpp: the pacer hook holds each frame step to at least one 60 Hz period after the previous
  one (cvar s4_pacer_cap, default on). It is the Android port of the NX pacer fix's effect (the NX fix holds back a
  Present; the Android build has no Present hook, so the cap works at the pacer). The [s4 cap] and "over 33 ms" lines
  show its effect. See progress-log.md, 2026-12-02, for the evidence and the test.
- Still open in phase 3: the stored-pipeline skip (vertex_shader_not_found) and the shipped shader cache step.

### Phase 1 (measure): changed, NOT yet built or run on a device

- app/CMakeLists-android.cmake: adds src/s4/s4_speed_diag.cpp, so the frame pacer step count is logged every 10 s
  ([s4 speed]). Its Present counters (woke / held back) stay at 0 on Android: the Present hook that feeds them is in
  Renut (draw.cpp), which is not built for Android.
- sdk/src/graphics/guest_swap_count.cpp and sdk/include/rex/graphics/command_processor.h: NoteMemexportSkip() and
  MemexportSkipCount(), defined in rexcore like the guest swap counter.
- sdk/src/graphics/vulkan/command_processor.cpp: the Android memexport skip path calls NoteMemexportSkip() on every
  skipped draw (it still logs the error once).
- app/src/android/s4_fps_android.cpp: LogGuestRate() logs "[fps] memexport draws skipped: N total" every 5 s.

Also in phase 1: the presenter's per-stage breakdown (PaintAndPresent breakdown, every 600 frames) was already in the
code, behind present_painted_profile, which was on only for Switch. It is now on for Android too
(sdk/src/ui/vulkan/vulkan_presenter.cpp, REX_PRESENT_PAINTED_DEFAULT_PROFILE). It covers the GPU feed side: acquire,
record, queue submit and present, each with mean and worst time.

Not done yet in phase 1: a per-frame CPU time of the game itself, and the frame-time histogram.

Verification: the host compiler cannot check these files (the SDK needs simde and other third-party headers). They
must be built with the Android NDK toolchain and run on the device before the numbers are trusted.

### Log of 2026-12-01 (sonic4_1_.log): the presenter is busy, the game is not

- PaintAndPresent: 600 paints every 5 s (about 120 a second); mean 8.3 ms a paint. Acquire is the largest chunk (6.1 to
  6.9 ms mean, up to 19 ms). The thread is busy almost all the time.
- The game's guest swaps: 12 to 15 a second in the plateau. Pacer steps: 630 to 670 every 10 s.
- The same signature as the Switch note (about 8.6 ms a paint, GPU idle during the feed): the NX project found it on
  the console too.

### Changes in the next step (phase 1b and the first test of phase 2)

- Counter: "[presenter] guest output in the 600 paints: N new, M repeated". Approximate: a new image is one whose slot
  changed. Repeats are the paints that redraw the last game frame.
- present_sealed_lazy_refresh is now on by default on Android (was off everywhere). It removes the empty
  vkQueueSubmit on every refresh; the seal happens only when the guest image is destroyed. Turn it off by setting
  present_sealed_lazy_refresh = false in the config if it breaks the picture.

### What to check in the next log

- The breakdown: does the mean PaintAndPresent time fall from 8.3 ms? Does "pipeline" or "effects" change?
- The guest swaps per second: does the plateau of 12 to 15 rise?
- The repeated count: if it is most of the 120 paints, the presenter is redrawing the same frame and the game is the
  limit.
- Picture: any tearing, a black frame, or a crash at a level change or resize.

### Not done here

- The shipped shader cache: no shipped_shaders folder is on the device (no "[shaders] copied" line). That is a data
  step: copy the shipped_shaders folder from the game folder to the app's external storage. No code change.
- The pacer hold (s4_pacer_fix) on Android: needs a Present hook on the guest side for the Vulkan path. Next after
  this test.

### Status 2026-12-02 (late): changes made, NOT built or run

Phase 1 (measure): unchanged from the earlier entry; the pacer and Present counters now show real values on Android.
Phase 3 (first step): the frame cap (s4_pacer_cap) stays off. Added instead: s4_android_pacer_hold (the Switch's Present
hold at sub_8249E2F8, for Vulkan) and the Performance Hint on the guest's own work (s4_perf_hint).
Audio: audio_android_prefill (3 frames) and audio_android_nice (nice -16 on the Audio Worker).
Shipped shaders: a data step (copy shipped_shaders to the app's external files folder).
Details and the checks for each line of the next log: progress-log.md, 2026-12-02 (late).
