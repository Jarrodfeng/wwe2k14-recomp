// wwe2k14 - S113 LOGOSLOTS-C (docs\research\s113\LOGOSLOTS_C.md; LOGOSLOTS section 1 family C): the 10-a-page logo picker class
// (vtable 0x82050C50, ctor sub_8299E930; built by the two save-data screen controllers sub_82968558 / sub_8296B378, case 3 of their
// item kind) takes the run's slot count from src\logo_slots.h. With Count() == 20 every hook runs the game's original and nothing else.
// With a larger count (100):
//   sub_8294E360 (the save-data buffer manager's buffer: alloc + clear, r4 bytes): a request of at least 0x64582C and below
//     BlobBytes(N) becomes BlobBytes(N) (logo_slots_picker_core.h BufferBytes). Its four callers pass 0x64582C (sub_82968558 +0x204,
//     sub_8296CB88 +0x10C) or 0xD00000 (the second controller's ctor sub_8296B8C8 and sub_8296A4D0); the second controller's picker
//     state sub_8296B378 builds the logo picker on its 0xD00000 buffer (41 slots), so both sizes must hold N slots.
//   sub_8299C3D0 (slot 27, the item count, shared with vtables 0x820506E0 / 0x82050A80): the logo class's count is N, so the base's
//     page setup sub_829B81A0 makes N / 10 pages. The base's row tables hold 230 rows (logo_slots_picker_core.h kPickerMaxSlots).
//   sub_8299DCF0 (slot 24) / sub_8299DD28 (slot 25): the per-row used words and stamps over N slots, not 20.
//   sub_8299E8A0 (from the ctor): the class's 20 row names are kept where they are; names 21..N go to one side table of guest memory
//     (made once, the same text for every picker of the run), read by sub_8299E2F8 (slot 26, the row text) and sub_8299E488 (slot 47,
//     the chosen slot copied to the working slot with its name) for rows 20 and up.
//   sub_8299DEC0 / sub_8299DF88 / sub_8299DF08 / sub_8299DFA8 (slots 45 / 55 / 53 / 56: read, the manager's open, save, save into the
//     chosen slot): the save manager is asked for BlobBytes(N); the new-file init and the used-word copy walk N slots. sub_8341A528 (the
//     blob's slot sums and trailer) is family A's; it is called as the game calls it.
// Not here (family A, LOGOSLOTS section 1): sub_8296CB88 +0x130 reads the file with the size 0x64582C (sub_8291D610), so the read
// must be sized by A before the switch goes to 100.
#pragma once

#include <atomic>
#include <cstdint>
#include <cstring>
#include <initializer_list>
#include <mutex>
#include <string>

#include <rex/hook.h>
#include <rex/ppc/context.h>
#include <rex/system/kernel_state.h>
#include <rex/system/xmemory.h>

#include "feed_seen.h"  // the location param of the guest-read helper below (empty outside coverage)
#include "logo_slots.h"
#include "logo_slots_picker_core.h"

REX_EXTERN(__imp__sub_8294E360);  // the manager's logo buffer: frees the old, allocates and clears r4 bytes at [[0x839294F4]+4]
REX_EXTERN(__imp__sub_8299C3D0);  // slot 27: [r3+34908] = 20
REX_EXTERN(__imp__sub_8299DCF0);  // slot 24: [r3+35924+4i] = slot i's used word, 20 slots
REX_EXTERN(__imp__sub_8299DD28);  // slot 25: [r3+36844+4i] = sub_8341A278(slot i) while i < count, 20 slots
REX_EXTERN(__imp__sub_8299DEC0);  // slot 45: tail sub_8291D610(r3+276, 1, blob, 0x64582C)
REX_EXTERN(__imp__sub_8299DF08);  // slot 53: the chosen slot's sum, the blob's sums, sub_8291D590(r3+276, 1, blob, 0x64582C)
REX_EXTERN(__imp__sub_8299DF88);  // slot 55: tail sub_8291D480(r3+276, 1, 0, 1, 0, 0x64582C)
REX_EXTERN(__imp__sub_8299DFA8);  // slot 56: the working slot saved into the chosen slot (a new file first when the manager asks)
REX_EXTERN(__imp__sub_8299E8A0);  // from the ctor: the 20 row names "%s %02d" at r3+38368, 70 bytes each
REX_EXTERN(__imp__sub_8299E2F8);  // slot 26: row r4's text (its name when used, else the text 40354)
REX_EXTERN(__imp__sub_8299E488);  // slot 47: the chosen slot and its name copied to the working slot
REX_EXTERN(sub_8341A278);         // a slot's stamp (r3 = slot) -> r3
REX_EXTERN(sub_8341A288);         // a slot's own sum (r3 = slot)
REX_EXTERN(sub_8341A528);         // the blob's slot sums and trailer (r3 = blob); family A sizes it
REX_EXTERN(sub_827D9FF8);         // a new slot's 56-byte creation header (r3 = slot + 8)
REX_EXTERN(sub_8291D480);         // the save manager's requests (r3 = the request object at picker+276)
REX_EXTERN(sub_8291D590);
REX_EXTERN(sub_8291D610);

namespace wwe2k14::logo_slots::picker {

inline uint32_t Ld(uint8_t* base, uint32_t at WWE_FEED_LOC_PARAM) {
  WWE_FEED_NOTE(at, 4);
  const uint8_t* q = rex::memory::GuestPtr(base, at);
  return (uint32_t(q[0]) << 24) | (uint32_t(q[1]) << 16) | (uint32_t(q[2]) << 8) | uint32_t(q[3]);
}
inline void St(uint8_t* base, uint32_t at, uint32_t v) {
  uint8_t* q = rex::memory::GuestPtr(base, at);
  q[0] = uint8_t(v >> 24), q[1] = uint8_t(v >> 16), q[2] = uint8_t(v >> 8), q[3] = uint8_t(v);
}

inline bool On() { return Count() > kConsoleSlots; }
inline uint32_t SlotAt(uint32_t blob, uint32_t i) { return blob + kHeaderBytes + i * kSlotBytes; }
inline uint32_t Chosen(uint8_t* base, uint32_t self) { return Ld(base, self + kOffSelB) + Ld(base, self + kOffSelA); }

// One guest call as the original makes it (r3.. in order, lr = the original's return address); -> r3.
inline uint32_t Call(void (*fn)(PPCContext&, uint8_t*), PPCContext& ctx, uint8_t* base, uint32_t lr, std::initializer_list<uint32_t> args) {
  PPCRegister* regs[] = {&ctx.r3, &ctx.r4, &ctx.r5, &ctx.r6, &ctx.r7, &ctx.r8};
  size_t i = 0;
  for (uint32_t a : args) regs[i++]->u64 = a;
  ctx.lr = lr;
  fn(ctx, base);
  return ctx.r3.u32;
}

// The side table of row names 21..N (guest memory, made once; 0 only when its 5,600-byte system-heap allocation fails: a used row 20 or
// later then takes the game's own path, which answers text at +38368 + 70 row, past the class's 20 names: a wrong name, read only).
inline std::atomic<uint32_t> g_names{0};
inline std::mutex g_names_mu;
inline uint32_t Names(uint8_t* base) {
  std::lock_guard<std::mutex> lock(g_names_mu);
  if (!g_names.load()) {
    const uint32_t a = REX_KERNEL_MEMORY()->SystemHeapAlloc(kSideNames * kNameBytes);
    if (a) std::memset(rex::memory::GuestPtr(base, a), 0, kSideNames * kNameBytes);
    g_names.store(a);
  }
  return g_names.load();
}

}  // namespace wwe2k14::logo_slots::picker

// hooks: logo_slots_picker.hooks.cpp
