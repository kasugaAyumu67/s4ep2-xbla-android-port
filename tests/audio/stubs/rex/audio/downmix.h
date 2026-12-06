// Test stub (tests/audio): the stereo fold and output gain. Real: sdk/include/rex/audio/downmix.h.
#pragma once
namespace rex::audio {
struct StereoFold {};
StereoFold GetStereoFold();
float GetOutputGain();
}  // namespace rex::audio
