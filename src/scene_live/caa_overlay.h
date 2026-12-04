// S112 CAALOGO (docs\research\s112\CAALOGO.md): the Create-an-Arena editor's logo PLACEMENT overlay, read at the latch. Copyright (c) the wwe2k14-recomp authors. BSD-3-Clause.
// Pure: std + our pure headers only (no game or SDK includes); the unit tools\scene\caa_overlay_unit.cpp runs THIS code.
//
// While the player places a logo on paint categories 4..22, the game does not paint that logo into the part's own texture [C, CAALOGO]:
//   open   sub_822A5D18: sub_822B7C18 encodes the category WITHOUT the selected logo into the stage texture, then sub_822A4B18(mgr, category, 1) writes 1 into word +604 of the category's
//          models; for the stage slots the model is [stage + 6164 + 4 slot] (sub_824E45D0): 85 (category 11), 206 (22), 207-209 (20), 210 (21), 240-247 (16-19)
//   draw   the model draw sub_82C04DF0 takes a part's effect from the second registry (+392, loaded with /CART/CSS = pac\car\car.pac PACH 4 by sub_8336F188) while +604 is set and its selector
//          is 0 (read_rule.h ArrayOf): overlay / caa / logo fragments, which lay the picture at pixel fetch 14 over the diffuse
//   fetch  the encoder [[0x836F2C04] + 52], while its placement picture [enc+52] exists, rasterises the selected logo alone (cleared to 0 first) into one of its two textures [enc + 68 + 4 i] and binds
//          it at fetch 14 (sub_822B79B8); i is the buffer it used, so after its toggle of [enc+80] the bound one is [enc + 68 + 4 (1 - [enc+80])]. The wrapper's texture header is the first non-zero
//          of +80 / +88 / +84 (vtable 0x8206ADB8 slot 2 = sub_82BD4288); the picture is k_8_8_8_8 (memset w x h x 4, sub_82C2F810)
//   close  sub_822A5D70: sub_822B5298 frees the placement pictures, sub_822A4B18(..., 0) clears +604
// This store reads, at the latch of a created arena's stage: the parts whose model has +604 set (the stage slots, the ring's covers / post logos, the desk top), and (while one is) the bound
// fetch-14 picture as BGRA8. The front end (front_end.cpp Record, PartOf) gives a switched stage slot the read rule's +392 arm (read_rule.h ArrayOf) and a switched ring / desk part, which the
// read rule does not take, its BindMaterial caa bind; both bind the picture at slot 14.
// S112 CAALOGO review: only the models the switch writes are asked (sub_822A4B18's map): a created-arena match reads a fixed handful of words, and no other writer's +604 is taken for a placement.
// The picture is read again when the game says it changed: each raster ends with the wrapper's unlock (vtable 0x8206ADB8 slot 15 sub_82BD47F0 -> the flush sub_82CA6BE0 on the header +80), which
// guest_tex_dirty counts per watched header. The toggle alone cannot say it: two encodes between two takes bind the same buffer again with new pixels.
// S112 CAALOGO2 (docs\research\s112\CAALOGO2.md): the switch's ring and desk cases [C asm sub_822A4B18 0x822A4BA0..0x822A4D58, sub_822A4100 0x822A4218..0x822A4274]:
//   categories 4 / 5 / 6 / 7 = the corner cover models G+72 / G+68 / G+36 / G+76, 8 / 9 = the post logo models G+96 / G+100 (G = [0x836F4C74], ring_rows_core.h kTableGlobal); in a created arena those
//   slots hold the pac keys 1072 / 1071 / 1070 / 1073 and 1080 / 1081 (ring_rows_core.h kClassTable, ring_keys.h: the base cover slot G+36 is key 1070). Only these HIGH models are switched.
//   category 13 = the model +48 of every object of the weapon table 0x836F4B40 (12 rows x 6 words) whose id +44 is 7, 107 or 104: the desk TOP ("m2 weapon N", desk_keys.h).
#pragma once
#include <algorithm>
#include <atomic>
#include <cstdint>
#include <cstring>
#include <iterator>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include "car_paint.h"       // carpaint::WordMem, g_phys, kPhysSlice, ReadFn (the paint store's readers)
#include "guest_tex_dirty.h"   // the unlock flush generation of the bound buffer (kOwnerCaa)
#include "guest_texture.h"   // ShapeOfFetch / ReadMip0 (k_8_8_8_8 on request)

namespace rdr_scene::live::caaoverlay {

// Test only (tools\scene\caa_overlay_unit.cpp --plant): 1 switch_ignored (no slot is read as switched: every part draws its plain effect, the old rule); 2 next_buffer (the picture is read from the
// buffer the encoder will write next, not the one it bound); 3 gen_ignored (the picture's key ignores the unlock flush: two encodes between takes keep the old picture); 4 all_slots (every stage slot's
// +604 is read, not only the switch's own slots); 5 ring_ignored (the ring's covers / post logos are never read as switched); 6 desk_ignored (the desk top is never read as switched);
// 7 bind_ignored (S112 CAAFLASH: the picture is read whenever a placement picture exists, before the encoder's first raster bound it: the old rule); 8 skip_noted (a raster call that skipped its
// bind block, so left the buffer word +80 as it was, is noted as a bind).
inline int g_plant = 0;

inline constexpr uint32_t kSlotModels = 6164, kModelSwitch = 604, kSlots = 400;
// The stage slots the placement switch sub_822A4B18 writes +604 on ([C] its jump table 0x822A4B54 with the asm 0x822A4BE4..0x822A4E5C): category 11 slot 85, 16..19 slots 242 / 243, 244 / 245,
// 246 / 247, 240 / 241, 20 slots 207 / 208 / 209, 21 slot 210, 22 slot 206. Its other cases switch ring / prop models (categories 4..9, 13): below.
inline constexpr uint16_t kSwitchSlots[] = {85, 206, 207, 208, 209, 210, 240, 241, 242, 243, 244, 245, 246, 247};
// S112 CAALOGO2: the ring models the switch writes (categories 4..9 in order) and the created ring's pac key each slot holds (the key our ring piece meshes carry as "slot K").
struct RingSwitch { uint32_t offset; uint16_t key; };
inline constexpr uint32_t kRingTable = 0x836F4C74u;   // G (ring_rows_core.h ringrows::kTableGlobal)
inline constexpr RingSwitch kRingSwitch[] = {{72, 1072}, {68, 1071}, {36, 1070}, {76, 1073}, {96, 1080}, {100, 1081}};
// S112 CAALOGO2: category 13's walk (sub_822A4B18 0x822A4BEC..0x822A4D54): the weapon table's objects, the id word, the model word, the desk-top ids.
inline constexpr uint32_t kWeaponTable = 0x836F4B40u, kWeaponWords = 12 * 6, kObjId = 44, kObjModel = 48;
inline constexpr int32_t kDeskTopIds[] = {7, 107, 104};
inline constexpr uint32_t kPaintMgr = 0x836F2C04u, kMgrEncoder = 52;
inline constexpr uint32_t kEncPlacement = 52, kEncBuffers = 68, kEncToggle = 80;
inline constexpr uint32_t kWrapHeader[3] = {80, 88, 84};   // sub_82BD4288: the first non-zero of these
inline constexpr uint32_t kMaxPicture = 2048u * 2048u * 4u;
// S112 CAAFLASH (docs\research\s112\CAAFLASH.md): WHICH picture the game has at fetch 14. Placement open (sub_822B7C18) makes two NEW buffers and writes neither; the close it runs just before
// (sub_822A5D70 -> sub_822B5298) bound the encoder's default +76 (cleared to 0 by its constructor sub_822B5548: nothing to lay), and it stays bound until the first raster sub_822B79B8 binds a
// buffer. The hooks (caa_overlay_hooks.h) note both binds: g_fetch14 = the encoder whose placement buffer is bound, 0 = the default. Reading the buffer before that showed its old memory.
inline std::atomic<uint32_t> g_fetch14{0};
inline void NoteRasterBound(uint32_t enc) { g_fetch14.store(enc, std::memory_order_release); }
inline void NoteDefaultBound(uint32_t) { g_fetch14.store(0u, std::memory_order_release); }
// The raster hook's rule (caa_overlay_hooks.h REX_HOOK_RAW(sub_822B79B8)): the call bound a buffer exactly when its bind block ran, and the block is the only writer of +80 in the call (toggle 0 <-> 1,
// then the bind; a call that skips the block, no argument picture or no record word for the selected logo, leaves +80 and fetch 14 as they were). Threads: every raster that can follow an open runs
// on the game thread (sub_822A3DA0, the edit machine's state 3 while placing); the edit job sub_822A5218 queued with +44 clear reaches the raster only if a placement opens while it runs (CAACRASH's
// race, removed by running the job in the tick: CAARACE).
inline void OnRaster(uint32_t enc, uint32_t toggle_before, uint32_t toggle_after) {
  if (toggle_after != toggle_before || g_plant == 8) NoteRasterBound(enc);
}

inline bool HasValue(const std::vector<uint16_t>& v, int x) {
  if (x < 0 || x > 0xFFFF) return false;
  for (uint16_t s : v)
    if (s == uint16_t(x)) return true;
  return false;
}

struct Snapshot {
  uint32_t stage = 0;
  std::vector<uint16_t> slots;       // ascending: the stage slots whose model word +604 is set
  std::vector<uint16_t> ring_keys;   // ascending: the created ring's pac keys (1070..1073, 1080, 1081) whose model word +604 is set (categories 4..9)
  std::vector<uint16_t> desk_ids;    // ascending: the desk-top weapon ids (7 / 104 / 107) whose model word +604 is set (category 13)
  bool pic = false;              // the encoder's fetch-14 picture was read
  uint32_t width = 0, height = 0;
  std::shared_ptr<const std::vector<uint8_t>> bgra;   // width x height x 4, memory order B, G, R, A
  uint64_t key = 0;              // changes with every new picture (the front end re-uploads on a change)
  bool Flagged(int slot) const { return HasValue(slots, slot); }
  bool RingFlagged(int key) const { return HasValue(ring_keys, key); }
  bool DeskFlagged(int id) const { return HasValue(desk_ids, id); }
  bool Any() const { return !slots.empty() || !ring_keys.empty() || !desk_ids.empty(); }
};

// S112 CAALOGO2: which switched part a mesh is. kStageSlot = a created arena's stage slot mesh (the read rule takes it: its +392 arm); kRing = a created arena's ring piece mesh ("slot K", K its
// pac key); kDesk = a mesh of a desk-top weapon model (`weapon_id` = MainWeaponOfLabel of its model). The read rule takes stage slots 0..398 only, so kRing / kDesk bind through BindMaterial's caa bind.
enum class Part : uint8_t { kNone = 0, kStageSlot, kRing, kDesk };
inline Part PartOf(const Snapshot& s, int arena_id, int slot_no, int weapon_id) {
  const bool created = arena_id >= 200 && arena_id <= 249;
  if (created && slot_no >= 0 && slot_no <= 398 && s.Flagged(slot_no)) return Part::kStageSlot;
  if (created && s.RingFlagged(slot_no)) return Part::kRing;
  if (weapon_id >= 0 && s.DeskFlagged(weapon_id)) return Part::kDesk;
  return Part::kNone;
}

// The weapon id of a MAIN m2 weapon model from its loader label ("m2 weapon N", asset_load.h; a secondary model is "m2 weapon N/E" and is not the object's +48 model): N, else -1.
inline int MainWeaponOfLabel(const std::string& label) {
  static constexpr char kPrefix[] = "m2 weapon ";
  const size_t n = sizeof kPrefix - 1;
  if (label.size() <= n || label.compare(0, n, kPrefix) != 0) return -1;
  int v = 0;
  for (size_t i = n; i < label.size(); ++i) {
    const char c = label[i];
    if (c < '0' || c > '9' || v > 999999) return -1;
    v = v * 10 + (c - '0');
  }
  return v;
}

struct Counters { uint64_t takes = 0, flagged_takes = 0, pictures = 0, picture_fails = 0, unwatched = 0; };   // unwatched: a buffer header the dirty table refused (read again at every take)

class Store {
 public:
  template <class RW, class PH>
  void OnLatch(uint32_t stage, RW&& rw, PH&& phys) {
    if (!stage) return;
    std::lock_guard<std::mutex> lk(mu_);
    ++c_.takes;
    const carpaint::WordMem<std::remove_reference_t<RW>> mem{rw};
    auto s = std::make_shared<Snapshot>();
    s->stage = stage;
    if (g_plant != 1) {
      uint8_t raw[kSlots * 4];
      if (rw(stage + kSlotModels, raw, sizeof raw))
        for (uint32_t k = 0; k < kSlots; ++k) {
          if (g_plant != 4 && std::find(std::begin(kSwitchSlots), std::end(kSwitchSlots), uint16_t(k)) == std::end(kSwitchSlots)) continue;
          const uint32_t model = Be(raw + 4 * k);
          if (!model) continue;
          mem.fail = false;
          const uint32_t sw = mem.u32(model + kModelSwitch);
          if (!mem.fail && sw != 0) s->slots.push_back(uint16_t(k));
        }
    }
    if (g_plant != 5) ReadRing(mem, *s);
    if (g_plant != 6) ReadDesk(rw, mem, *s);
    if (s->Any()) {
      ++c_.flagged_takes;
      ReadPicture(mem, phys, *s);
    } else {
      Forget();   // placement closed (sub_822A5D70 frees the buffers and clears +604 in one step): the next placement starts from a fresh read
    }
    if (!pub_ || pub_->stage != s->stage || pub_->slots != s->slots || pub_->ring_keys != s->ring_keys || pub_->desk_ids != s->desk_ids || pub_->key != s->key || pub_->pic != s->pic) pub_ = std::move(s);
  }
  std::shared_ptr<const Snapshot> Current() const {
    std::lock_guard<std::mutex> lk(mu_);
    return pub_;
  }
  Counters Counts() const {
    std::lock_guard<std::mutex> lk(mu_);
    return c_;
  }
  void Clear() {
    std::lock_guard<std::mutex> lk(mu_);
    pub_.reset();
    Forget();
  }

 private:
  static uint32_t Be(const uint8_t* p) { return uint32_t(p[0]) << 24 | uint32_t(p[1]) << 16 | uint32_t(p[2]) << 8 | p[3]; }
  // S112 CAALOGO2: the six ring models of categories 4..9 (kRingSwitch), each one's +604.
  template <class M>
  static void ReadRing(const M& mem, Snapshot& s) {
    mem.fail = false;
    const uint32_t g = mem.u32(kRingTable);
    if (mem.fail || g < 0x10000u) return;
    for (const RingSwitch& r : kRingSwitch) {
      mem.fail = false;
      const uint32_t model = mem.u32(g + r.offset);
      if (mem.fail || !model) continue;
      const uint32_t sw = mem.u32(model + kModelSwitch);
      if (!mem.fail && sw != 0) s.ring_keys.push_back(r.key);
    }
    std::sort(s.ring_keys.begin(), s.ring_keys.end());
  }
  // S112 CAALOGO2: category 13's walk of the weapon table: an object with a desk-top id, its model +48, that model's +604.
  template <class RW, class M>
  static void ReadDesk(RW& rw, const M& mem, Snapshot& s) {
    uint8_t raw[kWeaponWords * 4];
    if (!rw(kWeaponTable, raw, sizeof raw)) return;
    for (uint32_t i = 0; i < kWeaponWords; ++i) {
      const uint32_t obj = Be(raw + 4 * i);
      if (!obj) continue;
      mem.fail = false;
      const int32_t id = int32_t(mem.u32(obj + kObjId));
      if (mem.fail || std::find(std::begin(kDeskTopIds), std::end(kDeskTopIds), id) == std::end(kDeskTopIds)) continue;
      const uint32_t model = mem.u32(obj + kObjModel);
      if (mem.fail || !model) continue;
      const uint32_t sw = mem.u32(model + kModelSwitch);
      if (!mem.fail && sw != 0 && !HasValue(s.desk_ids, id)) s.desk_ids.push_back(uint16_t(id));
    }
    std::sort(s.desk_ids.begin(), s.desk_ids.end());
  }
  // No placement picture (closed, or no switched part): the kept copy and the buffer watches go, so the next placement's buffers (rebuilt by sub_822B7C18, often at the same addresses) are read fresh.
  void Forget() {
    for (uint32_t& h : watched_)
      if (h) guest_tex_dirty::Unwatch(h, guest_tex_dirty::kOwnerCaa), h = 0;
    last_key_ = 0, last_pic_.reset(), last_w_ = last_h_ = 0;
  }
  // The buffer header's flush generation, watched from its first read (the two buffers alternate: at most two headers). 0 = the table refused it (counted; the caller then reads every take).
  uint32_t GenOf(uint32_t header) {
    if (watched_[0] != header && watched_[1] != header) {
      if (!guest_tex_dirty::Watch(header, guest_tex_dirty::kOwnerCaa)) return ++c_.unwatched, 0u;
      if (watched_[1]) guest_tex_dirty::Unwatch(watched_[1], guest_tex_dirty::kOwnerCaa);
      watched_[1] = watched_[0], watched_[0] = header;
    }
    return guest_tex_dirty::Gen(header);
  }
  template <class M, class PH>
  void ReadPicture(const M& mem, PH&& phys, Snapshot& s) {
    mem.fail = false;
    const uint32_t mgr = mem.u32(kPaintMgr);
    const uint32_t enc = mgr && !mem.fail ? mem.u32(mgr + kMgrEncoder) : 0;
    if (mem.fail || !enc || !mem.u32(enc + kEncPlacement) || mem.fail) return Forget();   // no placement picture: nothing at fetch 14 but the encoder's default
    if (g_plant != 7 && g_fetch14.load(std::memory_order_acquire) != enc) return Forget();   // S112 CAAFLASH: open, not yet rasterised: the game still binds its default (nothing laid)
    const uint32_t toggle = mem.u32(enc + kEncToggle);
    const uint32_t index = g_plant == 2 ? (toggle & 1u) : ((toggle + 1u) & 1u);   // the buffer sub_822B79B8 used before its toggle
    const uint32_t obj = mem.u32(enc + kEncBuffers + 4 * index);
    uint32_t header = 0;
    for (uint32_t off : kWrapHeader)
      if (!header && obj && !mem.fail) header = mem.u32(obj + off);
    if (mem.fail || !header) return;
    uint32_t f[6];
    for (uint32_t i = 0; i < 6; ++i) f[i] = mem.u32(header + particles::kHeaderFetch + 4 * i);
    if (mem.fail) return;
    particles::FetchToGpuForm(f);
    const uint32_t gen = GenOf(header);   // taken BEFORE the read: a flush during it is seen at the next take
    uint64_t key = carpaint::HashWord(carpaint::HashWord(carpaint::HashWord(1469598103934665603ull, uint64_t(obj) << 32 | header), uint64_t(f[1]) << 32 | f[2]), uint64_t(toggle) << 32 | (g_plant == 3 ? 0u : gen));
    if (!gen) key = carpaint::HashWord(key, ++unwatched_reads_);   // not watched: no change signal, so every take reads it
    if (key == last_key_ && last_pic_) {   // the same picture as the last take (no unlock of the bound buffer since): keep it
      s.pic = true, s.width = last_w_, s.height = last_h_, s.bgra = last_pic_, s.key = key;
      return;
    }
    guest_tex::Shape sh;
    std::vector<uint8_t> out;
    const auto sliced = [&](uint32_t a, uint32_t n, uint8_t* d) {
      for (uint32_t off = 0; off < n; off += carpaint::kPhysSlice)
        if (!phys(a + off, std::min(carpaint::kPhysSlice, n - off), d + off)) return false;
      return true;
    };
    if (guest_tex::ShapeOfFetch(f, sh, true) != guest_tex::Why::Ok || sh.game_format != 6 || guest_tex::ReadMip0(sh, sliced, out, kMaxPicture) != guest_tex::Why::Ok) {
      ++c_.picture_fails;
      return;
    }
    ++c_.pictures;
    last_key_ = key, last_w_ = sh.width, last_h_ = sh.height;
    last_pic_ = std::make_shared<const std::vector<uint8_t>>(std::move(out));
    s.pic = true, s.width = last_w_, s.height = last_h_, s.bgra = last_pic_, s.key = key;
  }

  mutable std::mutex mu_;
  std::shared_ptr<const Snapshot> pub_;
  uint64_t last_key_ = 0, unwatched_reads_ = 0;
  std::shared_ptr<const std::vector<uint8_t>> last_pic_;
  uint32_t last_w_ = 0, last_h_ = 0;
  uint32_t watched_[2] = {0, 0};   // the buffer headers watched under kOwnerCaa (newest first)
  Counters c_;
};

inline Store& TheStore() {
  static Store s;
  return s;
}

// The latch's call (stage_fx_contrib.h, a created arena's stage only): the contributor's guest reader, the glue's physical reader (car_paint.h g_phys; none = no picture).
inline void OnLatch(uint32_t stage, carpaint::ReadFn rd) {
  const carpaint::PhysFn ph = carpaint::g_phys.load(std::memory_order_acquire);
  if (!stage || !rd) return;
  TheStore().OnLatch(stage, rd, ph ? ph : &carpaint::NoPhys);
}
// S112 CAALOGO2: the latch read a stage that is NOT a created arena: no placement can be open, so nothing stays switched (the desk top's ids 7 / 104 / 107 are stock arenas' tops too).
inline void Leave() {
  if (TheStore().Current()) TheStore().Clear();
}

}  // namespace rdr_scene::live::caaoverlay
