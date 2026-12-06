/**
 * @file        rex/audio/xma/atomic_word.h
 * @brief       Atomic access to 32-bit words of XMA context memory
 *
 * @license     BSD 3-Clause License
 *              See LICENSE file in the project root for full license text.
 */

#pragma once

#include <atomic>
#include <cstdint>

namespace rex::audio::xma {

// std::atomic_ref<uint32_t> is not available in the Android NDK's libc++ in this build (C++23), so GCC and
// Clang use the compiler builtins. Other compilers keep std::atomic_ref.
#if defined(__GNUC__) || defined(__clang__)

constexpr int AtomicBuiltinOrder(std::memory_order order) {
  switch (order) {
    case std::memory_order_relaxed:
      return __ATOMIC_RELAXED;
    case std::memory_order_acquire:
      return __ATOMIC_ACQUIRE;
    case std::memory_order_release:
      return __ATOMIC_RELEASE;
    case std::memory_order_acq_rel:
      return __ATOMIC_ACQ_REL;
    default:
      return __ATOMIC_SEQ_CST;
  }
}

inline uint32_t AtomicLoadWord(const uint32_t* word, std::memory_order order) {
  return __atomic_load_n(word, AtomicBuiltinOrder(order));
}

inline void AtomicStoreWord(uint32_t* word, uint32_t value, std::memory_order order) {
  __atomic_store_n(word, value, AtomicBuiltinOrder(order));
}

// Like std::atomic::compare_exchange_weak: on failure, `expected` receives the current value.
inline bool AtomicCompareExchangeWeakWord(uint32_t* word, uint32_t& expected, uint32_t desired,
                                          std::memory_order success) {
  const std::memory_order failure =
      success == std::memory_order_acq_rel ? std::memory_order_acquire : success;
  return __atomic_compare_exchange_n(word, &expected, desired, /*weak=*/true,
                                     AtomicBuiltinOrder(success), AtomicBuiltinOrder(failure));
}

#else

inline uint32_t AtomicLoadWord(const uint32_t* word, std::memory_order order) {
  return std::atomic_ref<uint32_t>(*const_cast<uint32_t*>(word)).load(order);
}

inline void AtomicStoreWord(uint32_t* word, uint32_t value, std::memory_order order) {
  std::atomic_ref<uint32_t>(*word).store(value, order);
}

inline bool AtomicCompareExchangeWeakWord(uint32_t* word, uint32_t& expected, uint32_t desired,
                                          std::memory_order success) {
  return std::atomic_ref<uint32_t>(*word).compare_exchange_weak(expected, desired, success);
}

#endif

}  // namespace rex::audio::xma
