// jukebox_play.hooks.cpp: the strong definitions of jukebox_play.h (hooks, mid-asm and JNI functions), moved here by tools\compile\hook_units.py.
// Hooks of jukebox_play.h are written here, not in the header; after the move this file is ordinary source (edit it by hand).
#include "jukebox_play.h"
#include "music_preview.h"  // hook_units: defines wwe2k14::entrance_music::OnPreviewFrame (declared only in entrance_music.h)

//@ hook_units: mark replaces=1 wrap=0 lines=87
// The menu playlist build: while custom tracks are ON, the game builds from our copy of the block (index 150 ON, our name).
REX_HOOK_RAW(sub_82ACD320) {
  using namespace wwe2k14::jukebox_play;
  const uint32_t mgr = ctx.r3.u32, src = ctx.r4.u32;
  size_t n = 0;
  if (src && Serving()) {
    try {
      n = OnTracks().size();
    } catch (...) {
      n = 0;
    }
  }
  uint8_t block[kBlockSize];
  if (n && !g_scratch) g_scratch = REX_KERNEL_MEMORY()->SystemHeapAlloc(uint32_t(kBlockSize));
  if (!n || !g_scratch || !ReadBytes(base, src, block, kBlockSize)) {
    g_build_n = 0;
    return __imp__sub_82ACD320(ctx, base);
  }
  PrepareBlock(block);
  std::memcpy(REX_KERNEL_MEMORY()->TranslateVirtual<uint8_t*>(g_scratch), block, kBlockSize);
  g_build_n = n;
  ctx.r4.u64 = g_scratch;
  __imp__sub_82ACD320(ctx, base);
  static size_t last_n = 0, last_count = size_t(-1);
  const uint32_t count = wwe2k14::jukebox_custom::W(base, mgr + kMgrCount);
  if (n != last_n || count != last_count) {
    last_n = n, last_count = count;
    REXLOG_INFO("[wwe2k14][jukebox] menu playlist: {} stock song(s) and {} custom track(s) on", count ? count - 1 : 0, n);
  }
}

// The menu playlist pick: with 2 or more custom tracks ON, a stock entry is picked as the custom entry with the chance that gives every
// ON track (stock or custom) the same share; the list itself is put back at once.
REX_HOOK_RAW(sub_82ACD5D8) {
  using namespace wwe2k14::jukebox_play;
  using wwe2k14::jukebox_custom::Put;
  using wwe2k14::jukebox_custom::W;
  const uint32_t mgr = ctx.r3.u32;
  uint32_t at = 0, was = 0;
  const size_t n = g_build_n.load();
  if (n >= 2) {
    const uint32_t count = W(base, mgr + kMgrCount), p = W(base, mgr + kMgrNext);
    uint8_t name[kNameSize];
    if (count <= kListRoom && p < count && ReadBytes(base, mgr + kMgrBlock + uint32_t(kNameOffset), name, kNameSize) &&
        ParseMarker(name) == int(kSlotRandom)) {
      size_t stock = 0;
      for (uint32_t i = 0; i < count; ++i) stock += W(base, mgr + kMgrList + 4 * i) < kCustomIndex ? 1 : 0;
      was = W(base, mgr + kMgrList + 4 * p);
      if (was < kCustomIndex && std::uniform_real_distribution<double>(0.0, 1.0)(Rng()) < SubstituteChance(stock, n)) {
        at = mgr + kMgrList + 4 * p;
        Put(base, at, uint32_t(kCustomIndex));
      }
    }
  }
  __imp__sub_82ACD5D8(ctx, base);
  if (at) Put(base, at, was);
}

// The jukebox preview's "can this song be previewed": our tab's armed row is (its track is built as a 9998 one below).
// SKIP-ORIGINAL: the armed CUSTOM MUSIC row answers 1 (the original answers 0 for an index >= 151); every other index runs the original
REX_HOOK_RAW(sub_82936768) {
  using namespace wwe2k14;
  const int k = jukebox_custom::g_preview_row.load();
  if (k >= 0 && ctx.r4.u32 == jukebox_custom::kFirstRowIndex + uint32_t(k) && jukebox_custom::g_page.load() == 1 &&
      jukebox_play::Serving()) {
    jukebox_play::g_preview_go = k;
    ctx.r3.u64 = 1;
    return;
  }
  __imp__sub_82936768(ctx, base);
}

// The preview's track start (the page's state 1 calls it right after the check above): our row's track is music id 9998 with our name.
REX_HOOK_RAW(sub_824F78F8) {
  using namespace wwe2k14::jukebox_play;
  const int k = g_preview_go.exchange(-1);
  if (k >= 0) {
    wwe2k14::jukebox_custom::g_preview_row = -1;
    const uint32_t t = ctx.r4.u32;
    const auto name = MarkerName(uint32_t(k) + 1);
    if (wwe2k14::jukebox_custom::Put(base, t, kMusicId) && wwe2k14::jukebox_custom::Put(base, t + 4, 0) &&
        WriteBytes(base, t + 8, name.data(), name.size())) {
      ctx.r5.u64 = 0;
    }
  }
  __imp__sub_824F78F8(ctx, base);
}
