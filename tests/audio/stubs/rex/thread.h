#pragma once
#include <atomic>
#include <cstdint>
namespace rex::thread {
// Test semaphore: a count with a maximum. Release(n) fails if it would exceed the maximum, as the real one does.
// Atomic since S4ep1-nx (2026-12-04): the clock pacer releases from its own thread (test_pace.cpp).
class Semaphore { public:
  std::atomic<int32_t> count{0}; int32_t max = 8;
  bool Release(int32_t n, int32_t* prev) {
    (void)prev;
    int32_t cur = count.load();
    do {
      if (cur + n > max) return false;
    } while (!count.compare_exchange_weak(cur, cur + n));
    return true;
  }
};
}
