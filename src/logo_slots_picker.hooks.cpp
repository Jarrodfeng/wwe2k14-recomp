// logo_slots_picker.hooks.cpp: the strong definitions of logo_slots_picker.h (hooks, mid-asm and JNI functions), moved here by tools\compile\hook_units.py.
// Hooks of logo_slots_picker.h are written here, not in the header; after the move this file is ordinary source (edit it by hand).
#include "logo_slots_picker.h"

//@ hook_units: mark replaces=1 wrap=0 lines=165
// sub_8294E360 (r3 the manager, r4 bytes): a buffer the logo picker may use holds N slots (BufferBytes: 0x64582C and 0xD00000 alike).
REX_HOOK_RAW(sub_8294E360) {
  namespace lp = wwe2k14::logo_slots::picker;
  if (lp::On()) ctx.r4.u64 = lp::BufferBytes(ctx.r4.u32, wwe2k14::logo_slots::Count());
  __imp__sub_8294E360(ctx, base);
}

// sub_8299C3D0 (slot 27; three picker classes share it): the original, then the logo class's count is N.
REX_HOOK_RAW(sub_8299C3D0) {
  namespace lp = wwe2k14::logo_slots::picker;
  const uint32_t self = ctx.r3.u32;
  __imp__sub_8299C3D0(ctx, base);
  if (lp::On() && lp::Ld(base, self) == lp::kVtable) lp::St(base, self + lp::kOffCount, wwe2k14::logo_slots::Count());
}

// sub_8299DCF0 (slot 24): row i's used word = slot i's word +0, i < N.
// SKIP-ORIGINAL: with Count() above 20 the row walk is ours over N slots (the original walks 20); at 20 the original runs
REX_HOOK_RAW(sub_8299DCF0) {
  namespace lp = wwe2k14::logo_slots::picker;
  if (!lp::On()) return __imp__sub_8299DCF0(ctx, base);
  const uint32_t self = ctx.r3.u32, blob = lp::Ld(base, self + lp::kOffBlob), n = wwe2k14::logo_slots::Count();
  for (uint32_t i = 0; i < n; ++i) lp::St(base, self + lp::kOffUsed + 4 * i, lp::Ld(base, lp::SlotAt(blob, i)));
}

// sub_8299DD28 (slot 25): row i's stamp = sub_8341A278(slot i) while the count (signed, as the game compares it) is above i, i < N.
// SKIP-ORIGINAL: with Count() above 20 the stamp walk is ours over N slots (the original stops at 20); at 20 the original runs
REX_HOOK_RAW(sub_8299DD28) {
  namespace lp = wwe2k14::logo_slots::picker;
  if (!lp::On()) return __imp__sub_8299DD28(ctx, base);
  const uint32_t self = ctx.r3.u32, blob = lp::Ld(base, self + lp::kOffBlob), n = wwe2k14::logo_slots::Count();
  const uint64_t lr = ctx.lr;
  for (uint32_t i = 0; i < n && int32_t(lp::Ld(base, self + lp::kOffCount)) > int32_t(i); ++i)
    lp::St(base, self + lp::kOffStamp + 4 * i, lp::Call(sub_8341A278, ctx, base, 0x8299DD64u, {lp::SlotAt(blob, i)}));
  ctx.lr = lr;
}

// sub_8299DEC0 (slot 45): the manager reads the file into the blob, BlobBytes(N) bytes (the original's tail call).
// SKIP-ORIGINAL: with Count() above 20 the original's tail call is made here with the size BlobBytes(N); at 20 the original runs
REX_HOOK_RAW(sub_8299DEC0) {
  namespace lp = wwe2k14::logo_slots::picker;
  if (!lp::On()) return __imp__sub_8299DEC0(ctx, base);
  const uint32_t self = ctx.r3.u32;
  ctx.r3.u64 = self + lp::kOffSave;
  ctx.r4.u64 = 1;
  ctx.r5.u64 = lp::Ld(base, self + lp::kOffBlob);
  ctx.r6.u64 = wwe2k14::logo_slots::BlobBytes(wwe2k14::logo_slots::Count());
  sub_8291D610(ctx, base);
}

// sub_8299DF88 (slot 55): the manager's request with the size BlobBytes(N) (the original's tail call).
// SKIP-ORIGINAL: with Count() above 20 the original's tail call is made here with the size BlobBytes(N); at 20 the original runs
REX_HOOK_RAW(sub_8299DF88) {
  namespace lp = wwe2k14::logo_slots::picker;
  if (!lp::On()) return __imp__sub_8299DF88(ctx, base);
  ctx.r3.u64 = ctx.r3.u32 + lp::kOffSave;
  ctx.r4.u64 = 1;
  ctx.r5.u64 = 0;
  ctx.r6.u64 = 1;
  ctx.r7.u64 = 0;
  ctx.r8.u64 = wwe2k14::logo_slots::BlobBytes(wwe2k14::logo_slots::Count());
  sub_8291D480(ctx, base);
}

// sub_8299DF08 (slot 53): the chosen slot's sum, the blob's sums and trailer, then the save of BlobBytes(N) bytes.
// SKIP-ORIGINAL: with Count() above 20 the original's three calls are made here, the save sized BlobBytes(N); at 20 the original runs
REX_HOOK_RAW(sub_8299DF08) {
  namespace lp = wwe2k14::logo_slots::picker;
  if (!lp::On()) return __imp__sub_8299DF08(ctx, base);
  const uint32_t self = ctx.r3.u32, blob = lp::Ld(base, self + lp::kOffBlob);
  const uint64_t lr = ctx.lr;
  lp::Call(sub_8341A288, ctx, base, 0x8299DF4Cu, {lp::SlotAt(blob, lp::Chosen(base, self))});
  lp::Call(sub_8341A528, ctx, base, 0x8299DF54u, {blob});
  lp::Call(sub_8291D590, ctx, base, 0x8299DF6Cu,
           {self + lp::kOffSave, 1u, blob, wwe2k14::logo_slots::BlobBytes(wwe2k14::logo_slots::Count())});
  ctx.lr = lr;
}

// sub_8299DFA8 (slot 56): as the original over N slots: a new file first when the manager's +1420 asks (cleared, header, each slot's
// creation header with word 7), the chosen slot marked used, the working slot summed and copied in, the blob's sums, the N used words,
// then the save of BlobBytes(N) bytes.
// SKIP-ORIGINAL: with Count() above 20 the save into the chosen slot is ours over N slots (the original's steps in order); at 20 it runs
REX_HOOK_RAW(sub_8299DFA8) {
  namespace lp = wwe2k14::logo_slots::picker;
  namespace ls = wwe2k14::logo_slots;
  if (!lp::On()) return __imp__sub_8299DFA8(ctx, base);
  const uint32_t self = ctx.r3.u32, work = lp::Ld(base, self + lp::kOffWork), blob = lp::Ld(base, self + lp::kOffBlob);
  const uint32_t n = ls::Count(), bytes = ls::BlobBytes(n), mgr = lp::Ld(base, lp::kMgrWord);
  const uint64_t lr = ctx.lr;
  if (lp::Ld(base, mgr + lp::kMgrNewFile) != 0) {
    std::memset(rex::memory::GuestPtr(base, blob), 0, bytes);
    lp::St(base, blob + 4, lp::kBlobVersion);
    lp::St(base, blob, lp::kBlobMagic);
    for (uint32_t i = 0; i < n; ++i) {
      const uint32_t head = lp::SlotAt(blob, i) + 8;
      lp::Call(sub_827D9FF8, ctx, base, 0x8299E010u, {head});
      lp::St(base, head, lp::kBlobVersion);
    }
    lp::St(base, mgr + lp::kMgrNewFile, 0);
  }
  const uint32_t slot = lp::SlotAt(blob, lp::Chosen(base, self));
  lp::St(base, slot, 1);
  lp::Call(sub_8341A288, ctx, base, 0x8299E054u, {work});
  std::memcpy(rex::memory::GuestPtr(base, slot), rex::memory::GuestPtr(base, work), ls::kSlotBytes);
  lp::Call(sub_8341A528, ctx, base, 0x8299E088u, {blob});
  for (uint32_t i = 0; i < n; ++i) lp::St(base, self + lp::kOffUsed + 4 * i, lp::Ld(base, lp::SlotAt(blob, i)));
  lp::Call(sub_8291D590, ctx, base, 0x8299E0C4u, {self + lp::kOffSave, 1u, blob, bytes});
  ctx.lr = lr;
}

// sub_8299E8A0 (from the ctor): the original's 20 names, then names 21..N in the side table, made from row 0's stem.
REX_HOOK_RAW(sub_8299E8A0) {
  namespace lp = wwe2k14::logo_slots::picker;
  namespace ls = wwe2k14::logo_slots;
  const uint32_t self = ctx.r3.u32;
  __imp__sub_8299E8A0(ctx, base);
  if (!lp::On()) return;
  const uint32_t names = lp::Names(base);
  if (!names) return;
  const std::string stem =
      lp::NameStem(reinterpret_cast<const char*>(rex::memory::GuestPtr(base, self + lp::kOffNames)), lp::kNameBytes);
  for (uint32_t i = ls::kConsoleSlots; i < ls::Count(); ++i) {
    char row[lp::kNameBytes];
    lp::MakeName(stem, i, row);
    std::memcpy(rex::memory::GuestPtr(base, names + (i - ls::kConsoleSlots) * lp::kNameBytes), row, lp::kNameBytes);
  }
}

// sub_8299E2F8 (slot 26, r4 the row): a used row 20 or later answers its name in the side table; every other row is the original's.
// SKIP-ORIGINAL: a used row 20 or later answers its name from the side table (the class keeps 20); every other row runs the original
REX_HOOK_RAW(sub_8299E2F8) {
  namespace lp = wwe2k14::logo_slots::picker;
  namespace ls = wwe2k14::logo_slots;
  const uint32_t self = ctx.r3.u32, row = ctx.r4.u32, names = lp::g_names.load();
  if (lp::On() && row >= ls::kConsoleSlots && row < ls::Count() && names && lp::Ld(base, self + lp::kOffUsed + 4 * row) != 0) {
    ctx.r3.u64 = names + (row - ls::kConsoleSlots) * lp::kNameBytes;
    return;
  }
  __imp__sub_8299E2F8(ctx, base);
}

// sub_8299E488 (slot 47): for a chosen slot 20 or later, as the original with the name from the side table: the slot copied to the
// working slot, its name after it, and the first entry of the 120-entry list equal to the key word set to that name's address.
// SKIP-ORIGINAL: a chosen slot 20 or later is copied here with its side-table name (the class keeps 20); every other slot runs the original
REX_HOOK_RAW(sub_8299E488) {
  namespace lp = wwe2k14::logo_slots::picker;
  namespace ls = wwe2k14::logo_slots;
  const uint32_t self = ctx.r3.u32, chosen = lp::Chosen(base, self);
  if (!lp::On() || chosen < ls::kConsoleSlots) return __imp__sub_8299E488(ctx, base);
  const uint32_t work = lp::Ld(base, self + lp::kOffWork), blob = lp::Ld(base, self + lp::kOffBlob);
  std::memcpy(rex::memory::GuestPtr(base, work), rex::memory::GuestPtr(base, lp::SlotAt(blob, chosen)), ls::kSlotBytes);
  const uint32_t name = work + ls::kSlotBytes, names = lp::g_names.load();
  if (names)
    std::memcpy(rex::memory::GuestPtr(base, name),
                rex::memory::GuestPtr(base, names + (chosen - ls::kConsoleSlots) * lp::kNameBytes), lp::kNameBytes);
  else
    std::memset(rex::memory::GuestPtr(base, name), 0, lp::kNameBytes);
  const uint32_t key = lp::Ld(base, self + lp::kOffListKey);
  for (uint32_t k = 0; k < lp::kListLen; ++k) {
    if (lp::Ld(base, self + lp::kOffList + 4 * k) == key) {
      lp::St(base, self + lp::kOffList + 4 * k, name);
      break;
    }
  }
  ctx.r3.u64 = name;  // the original returns its last memcpy's r3 (the destination)
}
