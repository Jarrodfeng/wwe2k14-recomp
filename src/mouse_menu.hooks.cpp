// mouse_menu.hooks.cpp: the strong definitions of mouse_menu.h (hooks, mid-asm and JNI functions), moved here by tools\compile\hook_units.py.
// Hooks of mouse_menu.h are written here, not in the header; after the move this file is ordinary source (edit it by hand).
#include "mouse_menu.h"
#include "draw_origin.h"  // S101 lane18: NoteText (the set-text registry behind the 2D draws' widget names); S115 S3h: only the hook body names it

//@ hook_units: mark replaces=1 wrap=0 lines=18
REX_EXTERN(__imp__sub_82B53068);
// (S111 MOUSEBOX: the row filler sub_8283B118 is no longer hooked: the rows' boxes come from the row widget's elements and
// the rows that hold items from the list's count, SmartRowAt.)
// A text element's set-text (every text in the game): the set-text registry of the 2D draws' widget names.
REX_HOOK_RAW(sub_82B53068) {
  const uint32_t element = ctx.r3.u32, id = ctx.r4.u32;
  __imp__sub_82B53068(ctx, base);
  wwe2k14::draw_origin::NoteText(base, element, id);  // S101 lane18: the set-text registry (widget names of the 2D draws; no-op unless the reader reads names)
}
REX_EXTERN(__imp__sub_82B49A70);
// A UI list's input step (see "the UI system's list widget"): it runs while the list has the focus.
REX_HOOK_RAW(sub_82B49A70) {
  using namespace wwe2k14::mouse_menu;
  if (REXCVAR_GET(wwe2k14_mouse_menus)) OnListStep(ctx.r3.u32);
  // Session 91: the navigator's focused-widget cursor (src/focus_widget.h): this list's input mixin -> the list
  wwe2k14::focus::NoteList(ctx.r3.u32, wwe2k14::g_guest_frame.load(std::memory_order_relaxed));
  __imp__sub_82B49A70(ctx, base);
}

//@ hook_units: after=d68f714bf70d#1 replaces=0 wrap=0 lines=93
// The superstar grid's per-frame copy (see "the superstar select grid"): it runs while the grid has the input.
REX_HOOK_RAW(sub_82856B40) {
  using namespace wwe2k14::mouse_menu;
  const uint32_t w = ctx.r3.u32;
  __imp__sub_82856B40(ctx, base);
  if (REXCVAR_GET(wwe2k14_mouse_menus) && ctx.r3.u32 == 1 && w) OnGridFrame(w);  // 1 = shown (it copied the cursor)
}
// The select screen's move: our jump sets the walk's start to the target (the walk tests its start first).
REX_HOOK_RAW(sub_8282F550) {
  using namespace wwe2k14::mouse_menu;
  Grid& g = G();
  // Session 76: only the move of the side the jump was armed for (two players: the other side's move is its own).
  if (g.jump_pending && ctx.r3.u32 == g.jump_screen && ctx.r4.u32 == g.jump_side && ctx.r5.u32 && ctx.r6.u32) {
    g.jump_pending = false;
    rex::memory::store_and_swap<uint32_t>(Guest(ctx.r5.u32), uint32_t(g.jump_col));
    rex::memory::store_and_swap<uint32_t>(Guest(ctx.r6.u32), uint32_t(g.jump_row));
  }
  __imp__sub_8282F550(ctx, base);
}
REX_EXTERN(__imp__sub_82856E58);
// The player-slot choice's handler (the 1P / COM controller placement): once per slot a frame while the slots have the
// input.
REX_HOOK_RAW(sub_82856E58) {
  using namespace wwe2k14::mouse_menu;
  const uint32_t panel = ctx.r3.u32;  // sub_82861D50 +190: r3 = the panel
  __imp__sub_82856E58(ctx, base);
  if (REXCVAR_GET(wwe2k14_mouse_menus)) OnSlotHandler(panel);
}
REX_EXTERN(__imp__sub_8286BD68);
// The SELECT ARENA grid's vtable +148 (see "the SELECT ARENA tiles"): every frame while the grid has the input.
REX_HOOK_RAW(sub_8286BD68) {
  using namespace wwe2k14::mouse_menu;
  const uint32_t w = ctx.r3.u32;
  __imp__sub_8286BD68(ctx, base);
  if (REXCVAR_GET(wwe2k14_mouse_menus) && w && Read32(w) == kArenaVtable) OnArenaFrame(w, kArenaGrid);
}
REX_EXTERN(__imp__sub_8286D958);
// The WRESTLEMANIA ARENAS grid's vtable +148 (its per-frame copy): every frame while that grid has the input.
REX_HOOK_RAW(sub_8286D958) {
  using namespace wwe2k14::mouse_menu;
  const uint32_t w = ctx.r3.u32;
  __imp__sub_8286D958(ctx, base);
  if (REXCVAR_GET(wwe2k14_mouse_menus) && w && Read32(w) == kWmArenaGrid.vtable) OnArenaFrame(w, kWmArenaGrid);
}
REX_EXTERN(__imp__sub_8286CC68);
// The CUSTOM ARENAS grid's vtable +148 (its per-frame copy): every frame while that grid has the input.
REX_HOOK_RAW(sub_8286CC68) {
  using namespace wwe2k14::mouse_menu;
  const uint32_t w = ctx.r3.u32;
  __imp__sub_8286CC68(ctx, base);
  if (REXCVAR_GET(wwe2k14_mouse_menus) && w && Read32(w) == kCustomArenaGrid.vtable)
    OnArenaFrame(w, kCustomArenaGrid);
}
REX_EXTERN(__imp__sub_823BD358);
// The shared grid widgets' per-frame update (vtable slot 1, every grid class): the arena screen's header, on any tab.
REX_HOOK_RAW(sub_823BD358) {
  using namespace wwe2k14::mouse_menu;
  const uint32_t w = ctx.r3.u32;
  if (REXCVAR_GET(wwe2k14_mouse_menus) && w && SafeRead32(w) == kArenaVtable) OnArenaHeader(w);
  wwe2k14::mouse_creation::OnTick(w);  // S111 WIRE: the Create-an-Arena screen's tick (outside the arena-grid test)
  __imp__sub_823BD358(ctx, base);
}
REX_EXTERN(__imp__sub_823BC968);
// The shared grid widgets' move (every grid class; vtable +16, called every frame: it looks at the frame's presses,
// +56, itself): the arena jump's start is set here, in the call that carries our press, so no frame draws it (run
// 4364: set in the next call, a frame without the press drew the left neighbour).
// The arena's own column remap after a move (vtable +96, sub_8286BD88: rows of different lengths, LEFT from column 0
// wraps to the row's end, ...) looks up the OLD position in the screen's copy (+13540 / +13544): the copy is set to
// the jump's start as well, and after the move cursor and copy are pinned to the target (run 4365, Jarrod: edge tiles,
// e.g. Over the Limit, flashed the row's last tile).
REX_HOOK_RAW(sub_823BC968) {
  using namespace wwe2k14::mouse_menu;
  Arena& a = AR();
  const uint32_t w = ctx.r3.u32;
  bool jumped = false;
  if (a.jump_pending && w == a.jump_w && Read32(w + 56)) {
    a.jump_pending = false;
    if (wwe2k14::g_guest_frame.load(std::memory_order_relaxed) <= a.jump_until) {
      jumped = true;
      for (const uint32_t off : {kGridWRowOffset, a.jump_copy_row})
        rex::memory::store_and_swap<uint32_t>(Guest(w + off), uint32_t(a.jump_row));
      for (const uint32_t off : {kGridWColOffset, a.jump_copy_col})
        rex::memory::store_and_swap<uint32_t>(Guest(w + off), uint32_t(a.jump_col));
    }
  }
  __imp__sub_823BC968(ctx, base);
  if (jumped) {
    for (const uint32_t off : {kGridWRowOffset, a.jump_copy_row})
      rex::memory::store_and_swap<uint32_t>(Guest(w + off), uint32_t(a.jump_target_row));
    for (const uint32_t off : {kGridWColOffset, a.jump_copy_col})
      rex::memory::store_and_swap<uint32_t>(Guest(w + off), uint32_t(a.jump_target_col));
  }
}
