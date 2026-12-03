// wwe2k14 - S113 LOGOSLOTS-A (docs\research\s113\LOGOSLOTS_A.md; family A of docs\research\s113\LOGOSLOTS.md): the Create-a-Logo FILE
// and the SAVE MANAGER at the run's slot count (src\logo_slots.h Count(): 20 or 100, decided by the logo files on disk and the switch).
// Function-entry hooks (REX_HOOK_RAW) and one mid-asm hook (config\logo_slots_file_hooks.toml: needs a codegen run). With Count() == 20
// every hook runs the game's own function and changes nothing (the stock game, the backup); the one exception is the boot reader below
// with a bad logo file on disk. At 100:
//   sub_833D0978  the new-file init                  -> NewBlob over n (src\logo_slots_file_core.h)
//   sub_833D0D10  the Paint Tool's sums + trailer    -> SumSlots over n; the changed words at the holder + logo_slots::HolderDirty(n)
//   sub_833D11A0  the Paint Tool's file check        -> CheckBlob over n
//   sub_8341A528  the picker / boot check's sums     -> StoreAllSums over n
//   0x829038B4    (mid-asm, in sub_82903850, the boot check) r21 = TrailerOffset(n): its compare of the trailer before and after the sums
//   sub_8290CF00  the save manager's logo buffer     -> allocated and cleared at BlobBytes(n), its size returned
//   sub_8291C120 / sub_829635E0  the size of the logo save kind -> BlobBytes(n)
//   sub_8291D480 (r8) / sub_8291D590 (r6) / sub_8291D610 (r6): a size argument of 0x64582C -> BlobBytes(n) (the save-manager call sites
//                 listed in LOGOSLOTS_A, and families C / D / E's loaders). The picker's buffer sub_8294E360 is family C's.
//   sub_8291A820  the save read task: a smaller file (its first block's size x 4) is read whole, then made the n-slot blob in memory
//   sub_829034F0  the boot check's block reader: ours (BootRead), each block bounded by the logo buffer, a smaller file padded to n
// Install (from OnPostSetup, before the game starts) reads every profile's logo file's block headers so the count follows the file.
// The file on disk grows when the game next saves it (or by our launchers, their backup first).
#pragma once

#include <algorithm>
#include <cstdint>
#include <ctime>
#include <filesystem>
#include <mutex>
#include <string>

#include <rex/hook.h>
#include <rex/logging.h>
#include <rex/ppc/context.h>
#include <rex/system/xmemory.h>

#include "feed_seen.h"   // the location param of the guest-read helper below (empty outside coverage)
#include "guest_call.h"  // scene_director::Caller
#include "logo_slots.h"
#include "logo_slots_file_core.h"

REX_EXTERN(__imp__sub_833D0978);  // the new-file init (r3 the blob)
REX_EXTERN(__imp__sub_833D0D10);  // the slot sums (r3 the holder, r4 write): r3 the total
REX_EXTERN(__imp__sub_833D11A0);  // the Paint Tool's file check (r3 the blob): r3 1 / 0
REX_EXTERN(__imp__sub_8341A528);  // the picker / boot check's sums (r3 the blob or 0)
REX_EXTERN(__imp__sub_8290CF00);  // the save manager's logo buffer (r3 the manager, r4 its heap id): r3 the size
REX_EXTERN(__imp__sub_8291C120);  // the save task's size by kind: r3
REX_EXTERN(__imp__sub_829635E0);  // a second size by kind (r3 the object; kind at +1828): r3
REX_EXTERN(__imp__sub_8291D480);  // save-manager request (vtable slot +212; r8 the size)
REX_EXTERN(__imp__sub_8291D590);  // save-manager write (vtable slot +220; r5 the buffer, r6 the size)
REX_EXTERN(__imp__sub_8291D610);  // save-manager read (vtable slot +224; r5 the buffer, r6 the size)
REX_EXTERN(__imp__sub_8291A820);  // the save read / write task's step (r3 the task)
REX_EXTERN(__imp__sub_829034F0);  // the boot checks' block reader (r3 the manager, r4 the block count): r3 1 / 0
REX_EXTERN(sub_82C2D808);         // the device heap id (a global word)
REX_EXTERN(sub_82C2D8C0);         // thread heap select (returns the previous)
REX_EXTERN(sub_82C2DE28);         // thread heap restore / map
REX_EXTERN(sub_82C2E1E0);         // heap is usable
REX_EXTERN(sub_82C2DCD8);         // allocate bytes (r3 bytes, r4 tag, r5)
REX_EXTERN(sub_82C2F5A8);         // allocate 16-byte units (r3 units, r4 tag, r5)
REX_EXTERN(sub_82C2F718);         // allocate (r3 bytes, r4 tag, r5)
REX_EXTERN(sub_82C2EA58);         // free (r3, r4 0)
REX_EXTERN(sub_82CEBA60);         // clear (r3 dest, r4 bytes)
REX_EXTERN(sub_82901508);         // the save manager's file read (r3 the manager, r4 dest, r5 bytes): r3 1 / 0
REX_EXTERN(sub_82C41598);         // zlib uncompress (r3 dest, r4 &destLen (in: room, out: bytes made), r5 src, r6 src bytes)

namespace wwe2k14::logo_slots_file {

inline constexpr uint32_t kStockBlob = 0x64582C;           // the size every logo site passes (q imm 0x64582C)
inline constexpr uint32_t kManagerLogoBuffer = 32284;      // the save manager's logo buffer (sub_8290CF00)
inline constexpr uint32_t kBootBuffer = 104, kBootBufferBytes = 108;  // the boot reads' buffer and its size (sub_82900760)
inline constexpr uint32_t kZlib = 0x5A4C4942;              // "ZLIB", a block header's first word (sub_829034F0 +0x60..+0x78)
inline constexpr uint32_t kBootFrame = 224, kBootHeader = 96, kBootDestLen = 92;  // sub_829034F0's frame and its two locals
// The save read / write task (sub_8291A820): its state (4 = copy one inflated block), read mode, the destination, its room, the bytes
// copied so far, and the current block's header ("ZLIB", 12 30 00 00, LE packed size, LE full size).
inline constexpr uint32_t kTaskState = 72, kTaskReading = 64, kTaskDest = 32288, kTaskRoom = 32292, kTaskCopied = 34588,
                          kTaskBlockHeader = 34520;
inline constexpr uint32_t kCopyBlockState = 4;
inline constexpr uint32_t kFileBlocks = 4;                 // the game reads and writes the blob as 4 equal blocks (sub_82903850 r4 = 4)

static_assert(BlobBytes(wwe2k14::logo_slots::kConsoleSlots) == wwe2k14::logo_slots::BlobBytes(wwe2k14::logo_slots::kConsoleSlots) &&
                  BlobBytes(wwe2k14::logo_slots::kMaxSlots) == wwe2k14::logo_slots::BlobBytes(wwe2k14::logo_slots::kMaxSlots) &&
                  kSlotBytes == wwe2k14::logo_slots::kSlotBytes,
              "one layout with src\\logo_slots.h");

inline uint8_t* At(uint8_t* base, uint32_t guest) { return rex::memory::GuestPtr(base, guest); }
inline uint32_t Ld(uint8_t* base, uint32_t guest WWE_FEED_LOC_PARAM) {
  WWE_FEED_NOTE(guest, 4);
  return Be32(At(base, guest));
}
inline void St(uint8_t* base, uint32_t guest, uint32_t v) { Put32(At(base, guest), v); }

// Before the game starts: the logo files on disk decide the count with the switch (src\logo_slots.h).
inline std::filesystem::path& Root();
inline void Install(const std::filesystem::path& user_data_root) {
  Root() = user_data_root;
  const logo_slots::FileSlots f = logo_slots::ScanUserRoot(user_data_root);
  logo_slots::g_file_slots.store(f.slots, std::memory_order_release);
  logo_slots::g_bad_file.store(f.bad, std::memory_order_release);
  REXLOG_INFO("[wwe2k14][logo_slots] logo file on disk: {}{}", f.missing ? "none" : std::to_string(f.slots) + " slots",
              f.bad ? " (a logo file whose blocks are not 20 to 100 whole slots: its boot read is bounded by the buffer)" : "");
}

// The game's date for a changed slot: KeQuerySystemTime + RtlTimeToTimeFields (UTC; LOGOWRITE), the weekday + 1.
inline Date NowUtc() {
  const std::time_t t = std::time(nullptr);
  std::tm tm{};
#if defined(_WIN32)
  gmtime_s(&tm, &t);
#else
  gmtime_r(&t, &tm);
#endif
  Date d;
  d.year = uint32_t(tm.tm_year + 1900);
  d.month = uint8_t(tm.tm_mon + 1), d.day = uint8_t(tm.tm_mday), d.hour = uint8_t(tm.tm_hour);
  d.minute = uint8_t(tm.tm_min), d.second = uint8_t(tm.tm_sec), d.weekday = uint8_t(tm.tm_wday + 1);
  return d;
}

// A size argument: the stock blob's size becomes the run's; any other size is not the logo file's and passes unchanged.
inline uint64_t Size(uint64_t reg, uint32_t n) { return uint32_t(reg) == kStockBlob ? uint64_t(BlobBytes(n)) : reg; }

// The user data root (Install) and whether this run has made its backup (src\logo_slots.h BackupSmallLogoFiles).
inline std::filesystem::path& Root() {
  static std::filesystem::path r;
  return r;
}
inline std::atomic<bool> g_backup_done{false};

// Before the save manager is asked to create or write a logo file of n > 20 slots (sub_8291D480 / sub_8291D590 with the size BlobBytes(n);
// the request queues the write, so the file on disk is still the old one), the first time in the run: the backup, one log line a copy.
inline void BackupBeforeGrownWrite(uint32_t size, uint32_t n) {
  if (n <= logo_slots::kConsoleSlots || size != BlobBytes(n) || Root().empty() || g_backup_done.exchange(true)) return;
  const std::time_t t = std::time(nullptr);
  std::tm tm{};
#if defined(_WIN32)
  localtime_s(&tm, &t);
#else
  localtime_r(&t, &tm);
#endif
  char stamp[32];
  std::strftime(stamp, sizeof(stamp), "%Y%m%d_%H%M%S", &tm);
  for (const auto& p : logo_slots::BackupSmallLogoFiles(Root(), n, stamp))
    REXLOG_INFO("[wwe2k14][logo_slots] the logo file backed up before its first {}-slot write: {}", n, p.string());
}

// The save read tasks reading a smaller file (m slots) into an n-slot buffer (their room cut to BlobBytes(m) until the read ends).
struct SmallReads {
  std::mutex m;
  uint32_t task[8] = {}, slots[8] = {};
  PadRecords pads;  // the padded destinations, until the Paint Tool's check takes theirs
};
inline SmallReads& Reads() {
  static SmallReads r;
  return r;
}

// Before a read task's step: at its first block copy into an n-slot logo buffer, a first block of BlobBytes(m) / 4 (m < n; the game and
// our launchers write 4 equal blocks) means an m-slot file; the room is cut to BlobBytes(m) so the task ends after its 4 blocks (it asks
// for another block while copied < room).
inline void ReadStepBefore(uint8_t* base, uint32_t task, uint32_t n) {
  if (Ld(base, task + kTaskState) != kCopyBlockState || Ld(base, task + kTaskReading) == 0) return;
  if (Ld(base, task + kTaskRoom) != BlobBytes(n) || Ld(base, task + kTaskCopied) != 0) return;
  std::lock_guard<std::mutex> lock(Reads().m);
  Reads().pads.Forget(Ld(base, task + kTaskDest));  // a new read into this buffer: its old pad record (if any) is not this read's
  const uint32_t header = Ld(base, task + kTaskBlockHeader);
  if (header == 0) return;
  const uint32_t m = logo_slots::SlotsOfBytes(uint64_t(Le32(At(base, header) + 12)) * kFileBlocks);
  if (m == 0 || m >= n) return;
  for (size_t i = 0; i < 8; ++i)
    if (Reads().task[i] == 0 || Reads().task[i] == task) {
      Reads().task[i] = task, Reads().slots[i] = m;
      St(base, task + kTaskRoom, BlobBytes(m));
      return;
    }
}

// After the step: a small read that has copied its whole blob is made the n-slot blob, and the room and the count read back to n.
// [L] the requester sees the end only after this step returns (the step's own end path, sub_8290C470, signals no requester directly).
inline void ReadStepAfter(uint8_t* base, uint32_t task, uint32_t n) {
  std::lock_guard<std::mutex> lock(Reads().m);
  for (size_t i = 0; i < 8; ++i) {
    if (Reads().task[i] != task) continue;
    const uint32_t m = Reads().slots[i];
    if (Ld(base, task + kTaskRoom) != BlobBytes(m)) {  // a new request rewrote the room: that read is not ours any more
      Reads().task[i] = 0;
      return;
    }
    if (Ld(base, task + kTaskCopied) < BlobBytes(m)) return;
    PadFile(At(base, Ld(base, task + kTaskDest)), m, n);
    Reads().pads.Note(Ld(base, task + kTaskDest), m);  // the Paint Tool's check marks the added slots changed (MarkAdded)
    St(base, task + kTaskRoom, BlobBytes(n));
    St(base, task + kTaskCopied, BlobBytes(n));
    Reads().task[i] = 0;
    return;
  }
}

// The boot reader is ours whenever the game's could overflow: a run above 20 slots, or a bad logo file on disk. Else the game's own.
inline bool BootReadOurs() { return logo_slots::Count() > logo_slots::kConsoleSlots || logo_slots::g_bad_file.load(); }

// sub_829034F0 step for step (its listing 0x829034F0..0x82903684; its locals in a frame of its size on the guest stack), with ONE change:
// when the destination is this run's logo buffer ([+108] == BlobBytes(n)) each block's zlib room (destLen, which the game sets to the
// size the block header names, unbounded) is cut to the buffer room left, so no file overruns the buffer; a cut block leaves a blob whose
// trailing word does not match, which the boot check marks damaged as the game does. Returns the game's r3 (1 read, 0 failed); on 1 the
// bytes made (*made) and [+104] back at the buffer's start, as the game leaves them.
inline bool BootRead(PPCContext& ctx, uint8_t* base, uint32_t mgr, uint32_t blocks, uint32_t n, uint32_t* made) {
  const uint32_t sp0 = ctx.r1.u32, sp = sp0 - kBootFrame, hdr = sp + kBootHeader, dest_len = sp + kBootDestLen;
  St(base, sp, sp0);  // the back chain, as the game's stwu
  ctx.r1.u64 = sp;
  const uint32_t room = Ld(base, mgr + kBootBufferBytes);
  const bool bounded = room == BlobBytes(n);
  uint32_t total = 0;
  bool ok = true;
  {
    wwe2k14::scene_director::Caller call(ctx, base);
    for (uint32_t k = 0; k < blocks; ++k) {
      call(sub_82CEBA60, {hdr, 16});
      if (call(sub_82901508, {mgr, hdr, 16}) == 0 || Ld(base, hdr) != kZlib) {
        ok = false;
        break;
      }
      St(base, dest_len, 0);
      const uint32_t heap = call(sub_82C2D808, {});
      const uint32_t previous = call(sub_82C2D8C0, {heap});
      call(sub_82C2DE28, {heap});
      const uint32_t packed = Le32(At(base, hdr) + 8), full = Le32(At(base, hdr) + 12);
      St(base, dest_len, full);
      const uint32_t p = call(sub_82C2F718, {packed, 4, 0});
      call(sub_82C2DE28, {previous});
      if (call(sub_82901508, {mgr, p, packed}) == 0) {
        if (p != 0) call(sub_82C2EA58, {p, 0});
        ok = false;
        break;
      }
      if (bounded) St(base, dest_len, std::min(full, room > total ? room - total : 0u));
      call(sub_82C41598, {Ld(base, mgr + kBootBuffer), dest_len, p, packed});  // its result is not read (as the game's)
      const uint32_t got = Ld(base, dest_len);
      St(base, mgr + kBootBuffer, Ld(base, mgr + kBootBuffer) + got);
      total += got;
      if (p != 0) call(sub_82C2EA58, {p, 0});
    }
  }
  ctx.r1.u64 = sp0;
  if (!ok) return false;  // (the game leaves [+104] where the failed block left it)
  St(base, mgr + kBootBuffer, Ld(base, mgr + kBootBuffer) - total);
  *made = total;
  return true;
}

}  // namespace wwe2k14::logo_slots_file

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
