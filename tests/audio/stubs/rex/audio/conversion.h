// Test stub (tests/audio): planar 6 channels to interleaved stereo. Real: sdk/include/rex/audio/conversion.h. The stub
// only checks the shape (channel 0 and 1 of each sample), not the big-endian swap or the fold, which the real code does.
#pragma once
#include <cstddef>
#include <rex/audio/downmix.h>
namespace rex::audio::conversion {
inline void sequential_6_BE_to_interleaved_2_LE(float* dst, const float* src, size_t samples, const StereoFold&,
                                                float gain) {
  for (size_t i = 0; i < samples; ++i) {
    dst[2 * i] = src[i] * gain;
    dst[2 * i + 1] = src[samples + i] * gain;
  }
}
}  // namespace rex::audio::conversion
