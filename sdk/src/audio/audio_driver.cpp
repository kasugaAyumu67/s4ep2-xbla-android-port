/**
 ******************************************************************************
 * Xenia : Xbox 360 Emulator Research Project                                 *
 ******************************************************************************
 * Copyright 2013 Ben Vanik. All rights reserved.                             *
 * Released under the BSD license - see LICENSE in the root for more details. *
 ******************************************************************************
 *
 * @modified    Tom Clay, 2026 - Adapted for ReXGlue runtime
 */

#include <rex/audio/audio_driver.h>

#include <atomic>

namespace rex::audio {

namespace {
std::atomic<uint32_t> g_pending_initial_permits{0};
}  // namespace

void AudioDriver::SetPendingInitialPermits(uint32_t count) {
  g_pending_initial_permits.store(count, std::memory_order_release);
}

AudioDriver::AudioDriver(memory::Memory* memory)
    : memory_(memory), initial_permits_(g_pending_initial_permits.exchange(0, std::memory_order_acq_rel)) {}

AudioDriver::~AudioDriver() = default;

}  // namespace rex::audio
