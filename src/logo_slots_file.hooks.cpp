// logo_slots_file.hooks.cpp: the strong definitions of logo_slots_file.h (hooks, mid-asm and JNI functions), moved here by tools\compile\hook_units.py.
// Hooks of logo_slots_file.h are written here, not in the header; after the move this file is ordinary source (edit it by hand).
#include "logo_slots_file.h"

//@ hook_units: mark replaces=1 wrap=0 lines=133
// sub_833D0978 (r3 the blob): the new-file init. Its two callers overwrite r3 after it (0x833AFCF0, 0x833D129C).
// SKIP-ORIGINAL: with Count() above 20 NewBlob makes n fresh slots as the original makes 20; at 20 the original runs
REX_HOOK_RAW(sub_833D0978) {
  namespace lf = wwe2k14::logo_slots_file;
  const uint32_t n = wwe2k14::logo_slots::Count();
  if (n == wwe2k14::logo_slots::kConsoleSlots) return __imp__sub_833D0978(ctx, base);
  lf::NewBlob(lf::At(base, ctx.r3.u32), n);
}

// sub_833D0D10 (r3 the holder, r4 write): the slot sums; with r4 the changed slots dated and summed and the trailing word stored.
// SKIP-ORIGINAL: with Count() above 20 SumSlots sums n slots as the original sums 20; at 20 the original runs
REX_HOOK_RAW(sub_833D0D10) {
  namespace lf = wwe2k14::logo_slots_file;
  const uint32_t n = wwe2k14::logo_slots::Count();
  if (n == wwe2k14::logo_slots::kConsoleSlots) return __imp__sub_833D0D10(ctx, base);
  const uint32_t holder = ctx.r3.u32;
  const bool write = ctx.r4.u32 != 0;
  const uint8_t* dirty = write ? lf::At(base, holder + wwe2k14::logo_slots::HolderDirty(n)) : nullptr;
  ctx.r3.u64 = lf::SumSlots(lf::At(base, holder), n, dirty, write, write ? lf::NowUtc() : lf::Date{});
}

// sub_833D11A0 (r3 the blob): the Paint Tool's file check, 1 = good.
// SKIP-ORIGINAL: with Count() above 20 CheckBlob checks the trailer over n slots as the original over 20; at 20 the original runs
REX_HOOK_RAW(sub_833D11A0) {
  namespace lf = wwe2k14::logo_slots_file;
  const uint32_t n = wwe2k14::logo_slots::Count();
  if (n == wwe2k14::logo_slots::kConsoleSlots) return __imp__sub_833D11A0(ctx, base);
  const uint32_t blob = ctx.r3.u32;
  const bool good = lf::CheckBlob(lf::At(base, blob), n);
  uint32_t m = 0;
  {
    std::lock_guard<std::mutex> lock(lf::Reads().m);
    m = lf::Reads().pads.Take(blob);
  }
  // A padded file the Paint Tool loads into its holder (r3, its read's destination): the added slots marked changed, so its next save
  // dates and sums them as the game's new-file path does (a damaged file goes to the game's damaged message instead: nothing marked).
  if (good && m != 0) lf::MarkAdded(lf::At(base, blob + wwe2k14::logo_slots::HolderDirty(n)), m, n);
  ctx.r3.u64 = good ? 1 : 0;
}

// sub_8341A528 (r3 the blob or 0): every slot's sum and the trailing word. Its r3 out is the stride (0x50468) as the game's leaves it.
// SKIP-ORIGINAL: with Count() above 20 StoreAllSums stores n slots' sums as the original stores 20; at 20 the original runs
REX_HOOK_RAW(sub_8341A528) {
  namespace lf = wwe2k14::logo_slots_file;
  const uint32_t n = wwe2k14::logo_slots::Count();
  if (n == wwe2k14::logo_slots::kConsoleSlots) return __imp__sub_8341A528(ctx, base);
  const uint32_t blob = ctx.r3.u32;
  if (blob == 0) return;  // SKIP-ORIGINAL: the original returns at once for a 0 blob (0x8341A53C), r3 stays 0
  lf::StoreAllSums(lf::At(base, blob), n);
  ctx.r3.u64 = lf::kSlotBytes;
}

// Mid-asm hook (config\logo_slots_file_hooks.toml) at 0x829038B4 in sub_82903850, the boot check, right after `ori r21,r10,22568` set r21 =
// 0x645828 (the stock trailer offset): r21 = the run's trailer offset. sub_82903850 reads [blob + r21] before (r18, 0x8290399C) and after
// (r11, 0x829039A4) the sums of sub_8341A528 and marks the file 2 when equal, 1 when not; at n slots the stock offset is slot 21's used word
// (never written by the sums), so without this every grown file would pass. At 20 it writes 0x645828, the value r21 already holds.
void wwe2k14_logo_boot_trailer(PPCRegister& r21) { r21.u64 = wwe2k14::logo_slots::TrailerOffset(wwe2k14::logo_slots::Count()); }

// sub_8290CF00 (r3 the save manager, r4 its heap id): the logo buffer at +32284, allocated and cleared at the run's blob size, returned.
// At n slots it does the game's steps with that size (0x8290CF14..0x8290CF70): heap select, the usable check, bytes or 16-byte units
// (tag 2), the store, heap restore, the clear.
// SKIP-ORIGINAL: with Count() above 20 the game's steps run here with BlobBytes(n); at 20 the original runs
REX_HOOK_RAW(sub_8290CF00) {
  namespace lf = wwe2k14::logo_slots_file;
  const uint32_t n = wwe2k14::logo_slots::Count();
  if (n == wwe2k14::logo_slots::kConsoleSlots) return __imp__sub_8290CF00(ctx, base);
  const uint32_t manager = ctx.r3.u32, heap = ctx.r4.u32, bytes = lf::BlobBytes(n);
  wwe2k14::scene_director::Caller call(ctx, base);
  const uint32_t previous = call(sub_82C2D8C0, {manager});
  const uint32_t mapped = call(sub_82C2DE28, {heap});
  const uint32_t p = call(sub_82C2E1E0, {mapped}) != 0 ? call(sub_82C2DCD8, {bytes, 2, 0})
                                                        : call(sub_82C2F5A8, {(bytes + 15u) >> 4, 2, 0});
  lf::St(base, manager + lf::kManagerLogoBuffer, p);
  call(sub_82C2DE28, {previous});
  call(sub_82CEBA60, {p, bytes});
  ctx.r3.u64 = bytes;
}

// sub_8291C120: the save task's size by kind (kind 4 = the logo file, 0x64582C; its one caller sub_8291F0E8 checks free space).
REX_HOOK_RAW(sub_8291C120) {
  __imp__sub_8291C120(ctx, base);
  ctx.r3.u64 = wwe2k14::logo_slots_file::Size(ctx.r3.u64, wwe2k14::logo_slots::Count());
}

// sub_829635E0: a second size by kind (the logo kind returns 0x64582C at 0x82963634).
REX_HOOK_RAW(sub_829635E0) {
  __imp__sub_829635E0(ctx, base);
  ctx.r3.u64 = wwe2k14::logo_slots_file::Size(ctx.r3.u64, wwe2k14::logo_slots::Count());
}

// The save manager's requests: a size of 0x64582C (only the logo file has it) becomes the run's. Before the first create / write of a
// grown logo file in the run, the smaller file on disk is backed up (BackupBeforeGrownWrite).
REX_HOOK_RAW(sub_8291D480) {
  ctx.r8.u64 = wwe2k14::logo_slots_file::Size(ctx.r8.u64, wwe2k14::logo_slots::Count());
  wwe2k14::logo_slots_file::BackupBeforeGrownWrite(ctx.r8.u32, wwe2k14::logo_slots::Count());
  __imp__sub_8291D480(ctx, base);
}
REX_HOOK_RAW(sub_8291D590) {
  ctx.r6.u64 = wwe2k14::logo_slots_file::Size(ctx.r6.u64, wwe2k14::logo_slots::Count());
  wwe2k14::logo_slots_file::BackupBeforeGrownWrite(ctx.r6.u32, wwe2k14::logo_slots::Count());
  __imp__sub_8291D590(ctx, base);
}
REX_HOOK_RAW(sub_8291D610) {
  ctx.r6.u64 = wwe2k14::logo_slots_file::Size(ctx.r6.u64, wwe2k14::logo_slots::Count());
  __imp__sub_8291D610(ctx, base);
}

// sub_8291A820 (r3 the task): the save read / write task's step; a smaller logo file read into the n-slot buffer (see ReadStepBefore).
REX_HOOK_RAW(sub_8291A820) {
  namespace lf = wwe2k14::logo_slots_file;
  const uint32_t n = wwe2k14::logo_slots::Count();
  if (n == wwe2k14::logo_slots::kConsoleSlots) return __imp__sub_8291A820(ctx, base);
  const uint32_t task = ctx.r3.u32;
  lf::ReadStepBefore(base, task, n);
  __imp__sub_8291A820(ctx, base);
  lf::ReadStepAfter(base, task, n);
}

// sub_829034F0 (r3 the save manager, r4 the block count): the boot checks' reader (4 blocks into [+104], size [+108]; four callers,
// sub_82903850 the logo file's). Ours when the game's could overflow (BootReadOurs); a smaller logo file read into the n-slot logo
// buffer (its blocks made BlobBytes(m), m < n) is made the n-slot blob before sub_82903850 sums it.
// SKIP-ORIGINAL: when BootReadOurs, BootRead (the original step for step, each block bounded by the logo buffer) answers instead
REX_HOOK_RAW(sub_829034F0) {
  namespace lf = wwe2k14::logo_slots_file;
  if (!lf::BootReadOurs()) return __imp__sub_829034F0(ctx, base);
  const uint32_t n = wwe2k14::logo_slots::Count(), manager = ctx.r3.u32, blocks = ctx.r4.u32;
  uint32_t made = 0;
  const bool ok = lf::BootRead(ctx, base, manager, blocks, n, &made);
  ctx.r3.u64 = ok ? 1 : 0;  // SKIP-ORIGINAL: BootRead is the original step for step with each block bounded by the logo buffer
  if (!ok || blocks != lf::kFileBlocks || lf::Ld(base, manager + lf::kBootBufferBytes) != lf::BlobBytes(n)) return;
  const uint32_t m = wwe2k14::logo_slots::SlotsOfBytes(made);
  if (m != 0 && m < n) lf::PadFile(lf::At(base, lf::Ld(base, manager + lf::kBootBuffer)), m, n);
}
