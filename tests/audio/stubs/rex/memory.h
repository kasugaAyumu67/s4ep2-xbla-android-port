// Test stub (tests/audio): the guest memory the driver reads frames from. TranslateVirtual maps a guest address into
// g_arena, which the test fills. The real one is rex::memory::Memory in sdk/include/rex/memory.h.
#pragma once
#include <cstdint>
namespace rex::memory {
extern uint8_t* g_arena;
class Memory {
 public:
  template <typename T>
  T TranslateVirtual(uint32_t addr) const {
    return reinterpret_cast<T>(g_arena + addr);
  }
};
}  // namespace rex::memory
