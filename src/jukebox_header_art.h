// wwe2k14 - S112 JUKEMARKS: the game's own slanted page marks on the MUSIC JUKEBOX header (docs\research\s112\JUKEMARKS.md).
// Jarrod (2026-12-04 21:0x): "The slanted marks don't reflect how the games normal slanted marks look ... could we really not have
// borrowed the slanted marker from another page" -> "do option 1 and then make the page use the real page mark slant".
//
// The mark is MATCH RULES' picture tab_tex01 (MnUIHD.pac /MENU/UI01 = PACH 2: its key 1 / key 2 are that project's picture pack;
// p2/0 node 3 elements 10..12, picture index 12). The jukebox project (/MENU/UI03, PACH 4) loads only its own pack. So, while the
// jukebox project is open, its picture pack gets a second one beside it, loaded the way the game's project reader loads its own
// (CUIToolProjectReader, vtable 0x82065A3C, slot 2 sub_82B4D548 +0x238..+0x2A8):
//   heap = the jukebox reader's heap (reader +48, the heap its own pack went into), made current (sub_82C2DE28);
//   a 1856-byte CMenuSprite from that heap (sub_82C2DCD8 bytes or sub_82C2F5A8 16-byte units, by sub_82C2E1E0), built by
//   sub_823E4F10(sprite, heap, 1, 54) and filled by CMenuSprite::ReadBinary sub_823E5D48(sprite, view, 1, 2) from a PACH view
//   (sub_82C353F0) of /MENU/UI01's bytes; its pictures' key list is sprite +64 (the word the reader keeps at +104).
// The bytes are the player's own MnUIHD.pac, PACH 2 as stored (the game's reader hands ReadBinary the PACH as read; ReadBinary copies
// and decodes each entry it takes and frees the copies: sub_823E5D48 +0x150 / +0x75C), read once per process and kept on the host.
// A mark is then drawn as the game draws tab_tex01: the picture element's own draw (sub_82B4C228 -> sub_82B4B6C8) of a copy of the
// page's own picture element (check_tex_1, the same class 0x820658C8), its draw object (+1136 / +1140) one we build the way the
// element's init does (sub_82B4C0A0 +0x84..+0xE4: the 8-byte key of the list's entry 12 resolved by sub_82294F20, a 496-byte
// object sub_82BC33E0, sub_82BC2090(object, key), object +260 = 1).
//
// Unload: the jukebox reader's destructor (sub_82B4D120, called by its slot 0 when the project slot closes, sub_82B3DDA8) frees the
// jukebox's own pack; our pack and object are freed in the same call, just before it (sprite slot 0 sub_823E4E80, object slot 0
// sub_82BC34A8, both with the free flag), so they live exactly as long as the page's own pictures. One load per jukebox reader;
// a reader that failed is not tried again. MATCH RULES' own project, if it were open, keeps its own pack: ours is a separate one.
//
// Mods off: nothing here runs (the header walk returns before it; the destructor hook only calls the game's when no pack of ours
// belongs to the reader).
#pragma once

#include <rex/hook.h>
#include <rex/logging.h>
#include <rex/ppc/context.h>
#include <rex/system/kernel_state.h>
#include <rex/system/xmemory.h>

#include <algorithm>
#include <atomic>
#include <cstdint>
#include <cstring>
#include <mutex>
#include <span>
#include <string>
#include <vector>

#include "assets/xctd_ranged.h"     // the pac's XCTD blocks, only those the PACH needs decoded
#include "game_files.h"             // the player's MnUIHD.pac through the game's own file system
#include "guest_call.h"             // scene_director::Caller: guest calls with every register saved and restored
#include "jukebox_custom.h"         // W / Put (checked guest words)
#include "jukebox_header_core.h"    // FindPach / PachHasKey, the art's numbers

REX_EXTERN(__imp__sub_82B4D120);  // CUIToolProjectReader's destructor body (its slot 0 sub_82B4D4F0 calls it): frees its layout body and picture pack
REX_EXTERN(sub_82C2D8C0);         // the current thread's heap id
REX_EXTERN(sub_82C2DE28);         // make heap r3 current
REX_EXTERN(sub_82C2E1E0);         // the current heap counts bytes (else 16-byte units)
REX_EXTERN(sub_82C2DCD8);         // bytes allocator (r3 bytes, r4 tag, r5 0)
REX_EXTERN(sub_82C2F5A8);         // units allocator (r3 units, r4 tag, r5 0)
REX_EXTERN(sub_823E4F10);         // CMenuSprite's constructor (this, heap, 1, 54)
REX_EXTERN(sub_82C353F0);         // a PACH view (view, data, size, own = 0)
REX_EXTERN(sub_823E5D48);         // CMenuSprite::ReadBinary (this, view, texture key, sprite key)
REX_EXTERN(sub_82294F20);         // the texture registry lookup (an 8-byte record: +0 key, +4 = the entry, 0 when stale)
REX_EXTERN(sub_82250050);         // allocate r3 bytes in the current heap
REX_EXTERN(sub_82BC33E0);         // the picture draw object's constructor (vtable 0x8206A8F8)
REX_EXTERN(sub_82BC2090);         // the draw object's picture (this, r4 = the 8-byte key)
REX_EXTERN(sub_823E4E80);         // CMenuSprite's slot 0 (destructor; r4 & 1 = free)
REX_EXTERN(sub_82BC34A8);         // the draw object's slot 0 (destructor; r4 & 1 = free)

namespace wwe2k14::jukebox_header_art {

inline constexpr const char* kPacPath = "game:\\pac\\menu\\MnUIHD.pac";  // the one menu UI pac the image names (0x820014A4)
inline constexpr uint32_t kVtReader = 0x82065A3C;  // CUIToolProjectReader (both constructors store it; its destructor too)
inline constexpr uint32_t kReaderHeap = 48;        // the reader's heap (constructors sub_82B4CEF0 / sub_82B4DC70 store r4 there)
inline constexpr uint32_t kElemLayout = 16, kLayoutReader = 20;  // [[element+16]] = the layout (sub_82B41790), [layout+20] = its reader (sub_82B3D6B8)
inline constexpr uint32_t kSpriteBytes = 1856, kSpriteUnits = 116, kSpriteTag = 1;  // sub_82B4D548 +0x250 / +0x25C
inline constexpr uint32_t kSpriteFlag = 1, kSpriteParam = 54;                       // sub_82B4D548 +0x274 (r5, r6)
inline constexpr uint32_t kSpriteDone = 60, kSpritePics = 64;                       // ReadBinary: +60 = 1 at the end, +64 the key list
inline constexpr uint32_t kListArray = 4, kListCount = 8;                           // the key list: +4 the 8-byte entries, +8 their count (sub_82BAA568 +0xBC / +0xC8)
inline constexpr uint32_t kDrawObjBytes = 496, kDrawObjShown = 260;                 // sub_82B4C0A0 +0xAC / +0xDC

struct Art {
  uint32_t owner = 0;        // the jukebox reader our pack belongs to (0 = none)
  uint32_t sprite = 0;       // our CMenuSprite (MATCH RULES' pack)
  uint32_t obj = 0;          // the draw object bound to tab_tex01
  uint32_t arrow = 0;        // the draw object bound to corsor01b, MATCH RULES' value arrow (S112 JUKEARROWS); 0 = the font's < > stand in
  uint32_t failed_owner = 0; // the reader whose load failed (not tried again)
};

inline std::mutex g_mutex;   // the art: the header walk and the reader's destructor (both the game's main thread; the walker can also run on a draw thread)
inline Art g_art;
inline std::atomic<uint32_t> g_owner{0};   // = g_art.owner, read without the lock by the destructor hook
inline std::atomic<uint32_t> g_failed{0};  // = g_art.failed_owner (a new reader at the same address is tried again)
inline bool g_bytes_tried = false;
inline std::vector<uint8_t> g_pach;       // MnUIHD.pac PACH 2, as stored (host copy, read once per process)
inline std::string g_bytes_why;

// The player's MnUIHD.pac PACH kArtPach, as stored in the unpacked pac: ranged reads of the open file (jukebox_header::ReadArtPach
// reads only the blocks the pac's first megabyte needs, not the 12 MB file).
inline bool ReadPachBytes(std::vector<uint8_t>& out, std::string& why) {
  rex::filesystem::Entry* entry = game_files::Resolve(kPacPath);
  rex::filesystem::File* file = nullptr;
  if (!entry || XFAILED(entry->Open(rex::filesystem::FileAccess::kGenericRead, &file)) || !file) return why = "MnUIHD.pac could not be opened", false;
  const xctd_ranged::ReadFn rd = [file](uint64_t off, uint8_t* o, size_t len) {
    size_t got = 0;
    return !XFAILED(file->ReadSync(std::span<uint8_t>(o, len), size_t(off), &got)) && got == len;
  };
  const bool ok = jukebox_header::ReadArtPach(rd, uint64_t(entry->size()), out, why);
  file->Destroy();
  return ok;
}

inline uint32_t AllocRaw(uint32_t bytes) { return REX_KERNEL_MEMORY()->SystemHeapAlloc(bytes + 16); }
inline uint32_t Aligned(uint32_t raw) { return raw ? (raw + 15u) & ~15u : 0; }

// Frees our pack and object (game thread, g_mutex held). The game's own slot-0 calls, free flag set.
inline void FreeLocked(PPCContext& ctx, uint8_t* base) {
  scene_director::Caller call(ctx, base);
  if (g_art.arrow) call(sub_82BC34A8, {g_art.arrow, 1u});
  if (g_art.obj) call(sub_82BC34A8, {g_art.obj, 1u});
  if (g_art.sprite) call(sub_823E4E80, {g_art.sprite, 1u});
  if (g_art.owner) REXLOG_INFO("[wwe2k14][jukebox] header marks: the MATCH RULES picture pack of reader {:08X} freed with it", g_art.owner);
  g_art.owner = g_art.sprite = g_art.obj = g_art.arrow = 0;
  g_owner = 0;
}

// Loads MATCH RULES' pack into the jukebox reader's heap and builds tab_tex01's draw object. g_mutex held. False + why on any miss
// (everything allocated on the way is freed again).
inline bool LoadLocked(PPCContext& ctx, uint8_t* base, uint32_t reader, std::string& why) {
  using jukebox_custom::W;
  if (!g_bytes_tried) {
    g_bytes_tried = true;
    if (!ReadPachBytes(g_pach, g_bytes_why)) g_pach.clear();
  }
  if (g_pach.empty()) return why = g_bytes_why, false;
  const uint32_t heap = W(base, reader + kReaderHeap);
  if (heap >= 64) return why = "the jukebox reader's heap word is " + std::to_string(heap), false;
  const uint32_t n = uint32_t(g_pach.size());
  const uint32_t data_raw = AllocRaw(n), view_raw = AllocRaw(16), key_raw = AllocRaw(8);
  const uint32_t data = Aligned(data_raw), view = Aligned(view_raw), key = Aligned(key_raw);
  if (!data || !view || !key) {
    for (uint32_t r : {data_raw, view_raw, key_raw}) if (r) REX_KERNEL_MEMORY()->SystemHeapFree(r);
    return why = "no guest memory for the pack's bytes", false;
  }
  std::memcpy(rex::memory::GuestPtr(base, data), g_pach.data(), n);
  scene_director::Caller call(ctx, base);
  const uint32_t previous = call(sub_82C2D8C0, {});
  call(sub_82C2DE28, {heap});
  uint32_t sprite = call(sub_82C2E1E0, {}) != 0u ? call(sub_82C2DCD8, {kSpriteBytes, kSpriteTag, 0u}) : call(sub_82C2F5A8, {kSpriteUnits, kSpriteTag, 0u});
  uint32_t obj = 0, arrow = 0;
  if (!sprite) {
    why = "the jukebox heap had no room for the picture pack's object";
  } else {
    call(sub_823E4F10, {sprite, heap, kSpriteFlag, kSpriteParam});
    call(sub_82C353F0, {view, data, n, 0u});
    call(sub_823E5D48, {sprite, view, jukebox_header::kArtKeyTextures, jukebox_header::kArtKeySprites});
    const uint32_t list = W(base, sprite + kSpritePics);
    const uint32_t count = list ? W(base, list + kListCount) : 0, arr = list ? W(base, list + kListArray) : 0;
    if (W(base, sprite + kSpriteDone) != 1 || !arr || count <= jukebox_header::kPicTabTex) {
      why = "the picture pack did not load (" + std::to_string(count) + " pictures)";
    } else {
      // sub_82B4C0A0 +0x84..+0xDC: the entry's 8 bytes, the registry lookup writes word 1, the object takes both words.
      jukebox_custom::Put(base, key, W(base, arr + 8u * jukebox_header::kPicTabTex));
      jukebox_custom::Put(base, key + 4, W(base, arr + 8u * jukebox_header::kPicTabTex + 4));
      call(sub_82294F20, {key});
      const uint32_t k0 = W(base, key), k1 = W(base, key + 4);
      if (!k1) {
        why = "tab_tex01 (picture 12) does not resolve";
      } else if ((obj = call(sub_82250050, {kDrawObjBytes})) == 0) {
        why = "the jukebox heap had no room for the mark's draw object";
      } else {
        call(sub_82BC33E0, {obj});
        call(sub_82BC2090, {obj, uint64_t(k0) << 32 | k1});
        jukebox_custom::Put(base, obj + kDrawObjShown, 1);
        // S112 JUKEARROWS: MATCH RULES' value arrow corsor01b (picture 25 of the same list), bound the same way; a miss keeps the font arrows.
        if (count > jukebox_header::kPicArrow) {
          jukebox_custom::Put(base, key, W(base, arr + 8u * jukebox_header::kPicArrow));
          jukebox_custom::Put(base, key + 4, W(base, arr + 8u * jukebox_header::kPicArrow + 4));
          call(sub_82294F20, {key});
          const uint32_t a0 = W(base, key), a1 = W(base, key + 4);
          if (a1 && (arrow = call(sub_82250050, {kDrawObjBytes})) != 0) {
            call(sub_82BC33E0, {arrow});
            call(sub_82BC2090, {arrow, uint64_t(a0) << 32 | a1});
            jukebox_custom::Put(base, arrow + kDrawObjShown, 1);
          }
        }
      }
    }
  }
  call(sub_82C2DE28, {previous});
  for (uint32_t r : {data_raw, view_raw, key_raw}) REX_KERNEL_MEMORY()->SystemHeapFree(r);
  if (!obj) {
    if (sprite) call(sub_823E4E80, {sprite, 1u});
    return false;
  }
  g_art.owner = reader, g_art.sprite = sprite, g_art.obj = obj, g_art.arrow = arrow;
  g_owner = reader;
  REXLOG_INFO("[wwe2k14][jukebox] header marks: MATCH RULES' picture pack (MnUIHD.pac p2, {} bytes) loaded beside the jukebox's own "
              "(reader {:08X}, heap {}); tab_tex01 = key {:08X}; corsor01b = {}", n, reader, heap, W(base, obj + 416),
              arrow ? "bound" : "missing (the font arrows stand in)");
  return true;
}

// The draw object of the real mark for the jukebox page whose picture element `elem` is drawn (g_mutex held), 0 when it is not
// loaded (the drawn stand-in marks are used then). Loads once per jukebox reader.
inline uint32_t MarkObjectLocked(PPCContext& ctx, uint8_t* base, uint32_t elem) {
  using jukebox_custom::W;
  const uint32_t lay_word = W(base, elem + kElemLayout), layout = lay_word ? W(base, lay_word) : 0;
  const uint32_t reader = layout ? W(base, layout + kLayoutReader) : 0;
  if (!reader || W(base, reader) != kVtReader) return 0;
  if (g_art.owner == reader) return g_art.obj;
  if (g_art.failed_owner == reader) return 0;
  if (g_art.owner) FreeLocked(ctx, base);  // a reader we never saw go (not expected: its destructor frees ours)
  std::string why;
  if (!LoadLocked(ctx, base, reader, why)) {
    g_art.failed_owner = reader;
    g_failed = reader;
    REXLOG_WARN("[wwe2k14][jukebox] header marks: MATCH RULES' picture pack not loaded ({}); the drawn marks stand in", why);
    return 0;
  }
  return g_art.obj;
}

// Before the game destroys a project reader: when it is the one our pack belongs to, ours goes first; a reader whose load failed is
// forgotten (the next one may sit at the same address).
inline void BeforeReaderGone(PPCContext& ctx, uint8_t* base, uint32_t reader) {
  if (!reader || (g_owner.load() != reader && g_failed.load() != reader)) return;
  std::lock_guard lock(g_mutex);
  if (g_art.owner == reader) FreeLocked(ctx, base);
  if (g_art.failed_owner == reader) g_art.failed_owner = 0, g_failed = 0;
}

}  // namespace wwe2k14::jukebox_header_art

// The project reader's destructor: our pack, when it belongs to this reader, is freed first (the page's own pictures go in this call).
REX_HOOK_RAW(sub_82B4D120) {
  wwe2k14::jukebox_header_art::BeforeReaderGone(ctx, base, ctx.r3.u32);
  __imp__sub_82B4D120(ctx, base);
}
