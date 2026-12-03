// S112 SIGNKEYS (docs\research\s112\SIGNKEYS.md): the GAME side of src\sign_store_core.h. An imported superstar's crowd-sign pictures belong to HIM
// (his key), not to the seat he sits in: a page guest's signs travel with him, and the gap seats no longer overwrite each other's signs.
//
// One hook, on the sign-picture task sub_83413BF8 (the device task of vtable 0x821C2358; every read and write of a picture runs through it: the crowd's
// single read sub_834130C8, the Threads page's four-block read sub_834131F8, the Threads write sub_83413318, Create-a-Superstar's write / copy
// sub_83413430). The game's own code runs unchanged; after one call of it:
//   * a READ whose state left 22 (the device answered: the buffer holds the seat's save block), for a character id whose seat has an occupant of ours (a
//     resident or a guest: seats::OccOf; a stock or CAW id has none and is left alone), gets what sign_store_core.h Decide says: his stored picture, or
//     the block adopted once as his own (the save's history of HIS seat: the side record of src\slot_handover.h names him there), or 2176 zero bytes
//     (the block of a character who never made a picture: never another man's picture);
//   * a WRITE (state 17 -> 18) marks the id's block in written.txt (it is nobody's history any more), and the four-block write is also stored under the
//     occupant's key (<user data root>\superstars\signs\<KEY>.bin, beside the state files).
// The game still writes the block of the id into the save file (the commit of state 24, sub_8290B4F8). For a page seat that is the seat's own block; for a
// gap seat it is the one scratch block src\seat_gaps.h maps every gap seat to (inside the file's 336-block area; a raw gap id would land past it). That
// mapping stays: it keeps the game's write inside the area; every read of an occupant of ours is answered from his key, so the sharing reaches nobody.
// Never writes the player's save: only the task's buffer in guest memory and our own files. Runs on the thread that runs the task list (the task is
// group 3 of the game's task runner; the crowd's consumer sub_825E59F0 runs in group 1 of the same runner, so it sees the buffer after this hook returns).
#pragma once

#include <rex/hook.h>
#include <rex/logging.h>
#include <rex/system/kernel_state.h>

#include <atomic>
#include <cstdint>
#include <cstring>
#include <mutex>
#include <set>
#include <string>

#include "seat_gaps.h"
#include "seat_occ.h"
#include "seats.h"
#include "sign_store_core.h"
#include "slot_handover.h"

REX_EXTERN(__imp__sub_83413BF8);

namespace wwe2k14::sign_store {

inline std::atomic<bool> g_said_lay{false}, g_said_adopt{false}, g_said_blank{false}, g_said_store{false}, g_said_fail{false}, g_said_mark{false};
inline std::mutex g_files_mx;  // our two files (a store file, written.txt): read-modify-write in one piece

// The key of the occupant of seat `id` (a resident or a guest), "" = none of ours (stock / CAW / an empty seat).
inline std::string KeyOf(uint32_t id) {
  const seats::Occupant* o = seats::OccOf(int(int32_t(id)));
  return o ? o->key : std::string();
}

// The loaded save's side record names `key` as the man whose rows the image holds at `seat` (slot_handover BeforeSeating: a found entry, or the one made
// by adopting the image; a seat that changed hands at the load names the man who LEFT, so the arrival is not its owner).
inline bool OwnsSavedBlock(int seat, const std::string& key) {
  std::lock_guard lock(slot_handover::g_mx);
  const slot_handover::Session& s = slot_handover::g_sess;
  if (!s.have || !s.have_entry) return false;
  const std::string* o = slot_handover::OwnerOf(s.entry, seat);
  return o && *o == key;
}

inline bool ReadWords(uint8_t* base, uint32_t task, Words& w) {
  if (!seats::Readable(task, kTaskBytes)) return false;
  w.state = seats::U32(base, task + kOffState), w.write = seats::U32(base, task + kOffWrite), w.copy = seats::U32(base, task + kOffCopy);
  w.four = seats::U32(base, task + kOffFour), w.n = seats::U32(base, task + kOffN), w.id = seats::U32(base, task + kOffId);
  for (uint32_t k = 0; k < kPictures; ++k) w.bufs[k] = seats::U32(base, task + kOffBufs + 4u * k);
  return true;
}

inline void LayRead(uint8_t* base, const Plan& p, const std::filesystem::path& root) {
  const std::string key = KeyOf(p.id);
  if (key.empty() || !seats::Readable(p.buf, uint32_t(kPictureBytes))) return;
  uint8_t* buf = seats::P(base, p.buf);
  const int seat = int(int32_t(p.id));
  std::lock_guard lock(g_files_mx);
  if (Stored(root, key, p.n, buf)) {
    if (!g_said_lay.exchange(true)) REXLOG_INFO("[wwe2k14][signs] seat {}: picture {} laid from {}'s own store (first of the run)", seat, p.n, key);
    return;
  }
  History h;
  h.owner_is_him = OwnsSavedBlock(seat, key);
  h.gap_seat = seat_gaps::CompactOf(p.id) >= 0;
  std::set<int> written;
  h.block_written = !ReadWritten(WrittenPath(root), written) || written.count(seat) != 0;
  std::string why;
  switch (Decide(false, h)) {
    case Source::Adopt:  // the buffer keeps the block: it is his
      if (Adopt(root, key, p.n, buf, why)) {
        if (!g_said_adopt.exchange(true)) REXLOG_INFO("[wwe2k14][signs] seat {}: picture {} of the save adopted into {}'s own store (his seat's history; first of the run)", seat, p.n, key);
      } else if (!g_said_fail.exchange(true)) {
        REXLOG_WARN("[wwe2k14][signs] seat {}: picture {} of {} could not be adopted: {} (shown from the save this time)", seat, p.n, key, why);
      }
      return;
    case Source::Blank:
    case Source::Stored:  // (not reached: stored was answered above)
      std::memset(buf, 0, kPictureBytes);
      if (!g_said_blank.exchange(true))
        REXLOG_INFO("[wwe2k14][signs] seat {}: {} has no picture {} of his own: blank (the seat's block is not his; first of the run)", seat, key, p.n);
      return;
  }
}

inline void AfterWrite(uint8_t* base, const Plan& p, const std::filesystem::path& root) {
  const int seat = int(int32_t(p.id));
  std::lock_guard lock(g_files_mx);
  std::string why;
  if (!MarkWritten(WrittenPath(root), seat, why) && !g_said_mark.exchange(true))
    REXLOG_WARN("[wwe2k14][signs] seat {}: its block was written but could not be marked: {} (no adoption from any seat while it stays so)", seat, why);
  if (p.act != Act::Store) return;
  const std::string key = KeyOf(p.id);
  if (key.empty()) return;
  Wrote wrote{};
  for (uint32_t k = 0; k < kPictures; ++k)
    if (p.bufs[k] && seats::Readable(p.bufs[k], uint32_t(kPictureBytes))) wrote[k] = seats::P(base, p.bufs[k]);
  if (Store(root, key, wrote, why)) {
    if (!g_said_store.exchange(true)) REXLOG_INFO("[wwe2k14][signs] seat {}: the four pictures stored under {} (first of the run)", seat, key);
  } else if (!g_said_fail.exchange(true)) {
    REXLOG_WARN("[wwe2k14][signs] seat {}: the pictures of {} could not be stored: {} (the save's block still has them)", seat, key, why);
  }
}

inline void Apply(uint8_t* base, const Plan& p) {
  const std::filesystem::path& root = slot_handover::g_root;
  if (root.empty()) return;  // no user data folder: nothing can be kept, the game's own behaviour stands
  if (p.act == Act::Lay) LayRead(base, p, root);
  else AfterWrite(base, p, root);
}

}  // namespace wwe2k14::sign_store

// WRAP: the game's task step runs unchanged; before it, its words are read; after it, a finished read of one of our occupants' pictures gets his own
// picture (stored, adopted or blank: sign_store_core.h Decide) and a write marks its block and stores a four-block write under his key.
REX_HOOK_RAW(sub_83413BF8) {
  namespace ss = wwe2k14::sign_store;
  const uint32_t task = ctx.r3.u32;
  ss::Words w;
  ss::Plan plan;
  if (ss::ReadWords(base, task, w)) plan = ss::Before(w);
  __imp__sub_83413BF8(ctx, base);
  if (plan.act == ss::Act::None) return;
  if (ss::Done(plan, wwe2k14::seats::U32(base, task + ss::kOffState))) ss::Apply(base, plan);
}
