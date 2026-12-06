#pragma once
#include <cstdint>
namespace rex::thread {
// Test semaphore: a count with a maximum. Release(n) fails if it would exceed the maximum, as the real one does.
class Semaphore { public:
  int32_t count = 0; int32_t max = 8;
  bool Release(int32_t n, int32_t* prev) { (void)prev; if (count + n > max) return false; count += n; return true; }
};
}
