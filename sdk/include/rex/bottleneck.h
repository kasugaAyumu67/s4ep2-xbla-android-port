// S4ep1-nx (2026-12-03): one place for the stage times and counts that the FPS and audio lines report, so one line per
// 10 s can say where the time goes. Defined in rexcore (src/core/bottleneck.cpp): the presenter, the audio code and the
// game's own code are different shared libraries, and each reads and writes the same counters here.
// Log support only: no call here changes what the game or the audio does.
#pragma once

#include <cstdint>

namespace rex::bottleneck {

enum class Stage : uint32_t {
  kGuestWork,        // ns: the guest's own CPU work per frame step (the frame thread)
  kPacerWait,        // ns: time the frame thread spends in the game's pacer
  kPresentAcquire,   // ns: the presenter's acquire (summed over the window)
  kPresentWait,      // ns: the presenter's wait for an old send, plus vkQueuePresentKHR
  kPresentTotal,     // ns: the presenter's whole PaintAndPresent (summed over the window)
  kAudioBusy,        // ns: the audio producer's time making frames
  kAudioWait,        // ns: the audio worker's wait for the device
  kDeviceGap20,      // count: device callback gaps over 20 ms
  kDeviceGap40,      // count: device callback gaps over 40 ms
  kAudioSilence,     // count: frames of silence from missing frames
  kXmaFrames,        // count: XMA frames decoded
  kXmaNot48k,        // count: XMA frames decoded at a rate other than 48 kHz
  kMemexportSkips,   // count: memexport draws skipped
  kFrameSteps,       // count: frame thread steps (the pacer entries, with a previous step)
  kCount
};

// Adds to a stage (ns or count, by stage).
void Add(Stage stage, uint64_t value);

// Reads and clears every stage, for the 10 s line.
void TakeAll(uint64_t out[static_cast<uint32_t>(Stage::kCount)]);

}  // namespace rex::bottleneck
