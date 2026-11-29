// S111 YXSLOTS: the host unit's stand-in for the five ReXGlue headers that src\guest_read.h, src\mouse_hit.h and
// src\mouse_layout.h include (rex/memory/utils.h, rex/system/kernel_state.h, rex/system/xmemory.h, rex/cvar.h, rex/logging.h).
// The production headers are compiled UNCHANGED: only what they call is here, over a plain byte buffer of fake guest memory.
#pragma once

#include <cstdint>
#include <cstring>
#include <vector>

#define REXCVAR_DECLARE(type, name) extern type name
#define REXCVAR_GET(name) (name)
#define REXLOG_WARN(...) ((void)0)
#define REXLOG_INFO(...) ((void)0)

namespace rex::memory {
constexpr uint32_t kMemoryProtectRead = 1;
constexpr uint32_t kMemoryAllocationCommit = 1;
struct HeapAllocationInfo {
  uint32_t state = 0, protect = 0;
};
template <typename T>
inline T load_and_swap(const uint8_t* p) {
  static_assert(sizeof(T) == 4, "the unit reads words");
  return (uint32_t(p[0]) << 24) | (uint32_t(p[1]) << 16) | (uint32_t(p[2]) << 8) | uint32_t(p[3]);
}
}  // namespace rex::memory

namespace rex_stub {
struct Heap {
  uint32_t base = 0, size = 0;
  uint32_t heap_base() const { return base; }
  uint32_t heap_size() const { return size; }
  bool QueryProtect(uint32_t, uint32_t* p) const {
    *p = rex::memory::kMemoryProtectRead;
    return true;
  }
  bool QueryRegionInfo(uint32_t, rex::memory::HeapAllocationInfo* i) const {
    i->state = i->protect = 1;
    return true;
  }
};
struct Memory {
  Heap heap;
  std::vector<uint8_t> bytes;
  Heap* LookupHeap(uint32_t a) { return a >= heap.base && a - heap.base < heap.size ? &heap : nullptr; }
  template <typename P>
  P TranslateVirtual(uint32_t a) {
    return reinterpret_cast<P>(bytes.data() + (a - heap.base));
  }
};
inline Memory& Mem() {
  static Memory m;
  return m;
}
}  // namespace rex_stub

#define REX_KERNEL_MEMORY() (&rex_stub::Mem())
