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

#pragma once

#include <rex/kernel.h>
#include <rex/memory.h>

namespace rex::audio {

class AudioDriver {
 public:
  explicit AudioDriver(memory::Memory* memory);
  virtual ~AudioDriver();

  virtual void SubmitFrame(uint32_t samples_ptr) = 0;

  // S4ep1-nx: the semaphore permits the system released for this client before the driver was created. Each permit is
  // one guest frame the worker may make, so a driver that counts the permits it has handed out starts from this value.
  uint32_t initial_permits() const { return initial_permits_; }

  // Called by AudioSystem::RegisterClient and Restore, under its global lock, just before CreateDriver. The next driver
  // constructed takes the value as its initial_permits() and the pending value is cleared.
  static void SetPendingInitialPermits(uint32_t count);

 protected:
  inline uint8_t* TranslatePhysical(uint32_t guest_address) const {
    return memory_->TranslatePhysical(guest_address);
  }

  memory::Memory* memory_ = nullptr;
  uint32_t initial_permits_ = 0;
};

}  // namespace rex::audio
