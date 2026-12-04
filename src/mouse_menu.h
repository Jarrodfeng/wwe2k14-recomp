// wwe2k14 - the mouse in the game's list menus (Session 67; Jarrod: "let's have it so the menu items can be highlighted
// by the mouse"). --wwe2k14_mouse_menus (default on).
//
// The lists of the main-menu system (the main menu, PLAY, CREATIONS, OPTIONS, ...: the SmartMenu, docs\systems\
// menu_ui.md / menus.md) draw through a fixed set of row slots in one panel (S111 MOUSEBOX: panel 1's row widget
// SM+11664, rows of element indices; docs\systems\menu_ui.md section 3b; first found with the label probe, run 042):
//   - The element's world matrix is at +720..+783 (sub_82B42DC0; +704 is a separate 0/1 word set by sub_82B07808: S111
//     MENUFIX13 W7): the translation (the row box's centre, in the game's 1280 x 720
//     screen: the layout root is 1280 x 720) at +768 / +772; the drawn box size at +448 / +452 (295.8 x 24 in the main
//     menu; +416.. is its scale, 1). Checked against a screenshot: every row's centre y within 1 px, the box's left
//     edge 3 px left of the text.
//   - The SmartMenu ([0x8392945C]): the cursor (item index) at +352, the scroll (the item in slot 0) in the live list
//     context's record (src\menu_scroll.h ListScroll: SM + 1388 + 5292 * [SM+268], sub_8283EAD8; S111 MOUSESCROLL: +1388
//     alone is context 0's, wrong whenever context 1 is live) (0 at the top of the main menu, 1 with QUIT
//     TO DESKTOP highlighted; the slots then hold items 1-8).
// So the item under the mouse = the list's item at position scroll + the row whose box holds it (src\menu_scroll.h
// ListItemAt: the list holds only the items it accepts). The mouse moves the game's own cursor there, only
// when it moves onto another item (a still mouse never fights the pad): a jump of more than one row puts the cursor on
// the target's neighbour and one UP / DOWN press lets the game's own move land on the target (its sound, highlight,
// action code and preview); a left click on an item presses A once the cursor is on it; the wheel presses UP / DOWN;
// a right click presses the screen's own back button anywhere outside a match (S111 RCLICKBACK, src\mouse_back.h: the
// legend's B, else its BACK / CANCEL button, else B).
// S111 MOUSEBOX: the list's moves / accept go into the SmartMenu mixin's own press word (src\mouse_press.h), right click
// stays a pad button. Off while the keyboard-as-pad mapping holds the mouse for the right
// stick (mnk_mode + mnk_mouse), while an input script plays (the OS mouse: the script's own mouse verbs pass, S111
// MOUSEVERBS, src\mouse_script_core.h), while a screen (menu id >= 1000) or a message box is over
// the list, and never in a match (Jarrod's standing rule, Session 67). The window's picture is 16:9, centred (letterboxed) unless present_letterbox is off.
#pragma once

#include <rex/cvar.h>
#include <rex/hook.h>
#include <rex/input/input.h>
#include <rex/logging.h>
#include <rex/memory/utils.h>
#include <rex/ppc/context.h>
#include <rex/system/kernel_state.h>
#include <rex/ui/window.h>
#include <rex/ui/window_listener.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

#include "draw_origin.h"  // S101 lane18: NoteText (the set-text registry behind the 2D draws' widget names)
#include "frame_stats.h"   // g_guest_frame (VdSwap count)
#include "guest_read.h"    // GuestWordReadableFast
#include "input_script.h"  // g_mouse_pad_filter
#include "mouse_layout.h"  // S111 MOUSEGRID: the select screen's grid cells and slots from the game's layout
#include "mouse_ask.h"     // S111 MOUSESTATE: the SmartMenu's (target, select) ask as one atomic word
#include "menu_scroll.h"   // S111 MOUSESCROLL: ListScroll (the live context's list scroll)
#include "mouse_hit.h"     // S111 MOUSEBOX: element boxes from the game's world matrix, layout names, item links
#include "mouse_back.h"    // S111 RCLICKBACK: the right click's button = the screen's back, from its button legend
#include "mouse_press.h"   // S111 MOUSEBOX: presses into one input object's own press word
#include "mouse_cas.h"     // S111 MOUSECAS: the Create a Superstar editor's list rows
#include "mouse_creation.h"  // S111 WIRE: the creation suite's families (colour square, CAS tabs, editor pages, arena, story)
#include "mouse_smart_core.h"  // S111 BUDGET: the SmartMenu lists' press step (pure, unit-tested)
#include "mouse_grid_core.h"   // S111 MOUSENATIVE: the grids' press steps (pure, unit-tested)
#include "mouse_slot_graph.h"  // S114 MS_MATCHSETUP: the player slots' moves from the game's seat table (pure, unit-tested)
#include "mouse_ingame.h"  // S111 MOUSEPAUSE / MOUSECONFIRM: the in-match pause menu and its questions (rows, clicks, wheel, back)
#include "mouse_ingame_legend.h"  // S114 TOUCHBACK: the bottom legend's A / B inside a match's menus (their own press word)
#include "music_picker_ui.h"  // lane 292: PickerIsOpen
#include "ui_list_rules.h"   // S111 MOUSEBOX review: a UI list's items the cursor cannot rest on
#include "mouse_script_core.h"  // S111 MOUSEVERBS: the script's mouse verbs (parse, pointer, pixel <-> screen, the event-source gate)
#include "touch_tap.h"          // S114 TOUCHMENU: the touch tap policy (the slots' press; a non-touch press disarms it)
#include "mouse_letter_strip.h"  // S112 LETTERTAP: a click / tap on the select screen's letter strip = the letter jump

REXCVAR_DECLARE(bool, wwe2k14_mouse_menus);
REXCVAR_DECLARE(bool, wwe2k14_mouse_menus_log);
REXCVAR_DECLARE(bool, wwe2k14_mouse_menus_dump);

namespace wwe2k14::mouse_menu {

constexpr uint32_t kSmartMenuPtr = 0x8392945C;
constexpr uint32_t kMessageManagerPtr = 0x839294BC, kMessageStateOffset = 16;
// The sequence manager: [[0x839400F8]+0]+48 = the current sequence id, 9 = in game (docs\systems\menu_ui.md).
constexpr uint32_t kSequenceManagerPtr = 0x839400F8, kSequenceIdOffset = 48, kSequenceInGame = 9;
constexpr uint32_t kCursorOffset = 352, kMenuOffset = 364;  // the scroll: ListScroll below (src\menu_scroll.h)
// S111 MOUSEBOX: the SmartMenu's input mixin (SM+48: its press word is what the list input sub_82842C08 reads), the row
// slide's ramp entries (SM+436: the list input runs only while ramp 0's word +56 is 0, sub_82842C08 +10..+20), and panel
// 1's row widget (SM+11664, sub_8283E388: +0 the rows, 20 bytes of element indices each: select_set / Text_1 / three bar
// pieces; +4 the row count; +64 the bound layout, whose +12 word is the node the indices are into: S111 MAINMENUBOX,
// src\mouse_hit_core.h RowNode / RowTextElement own those offsets).
constexpr uint32_t kSmMixinOffset = 48, kSmRampEntriesOffset = 436, kRampBusyOffset = 56, kSmCurrentRowsOffset = 11664,
                   kRowsCountOffset = 4;
constexpr uint32_t kElemX = 768, kElemY = 772, kElemW = 448, kElemH = 452;
// The panel shows 8 rows: the main menu's 9th item (QUIT TO DESKTOP) sits in a slot below it and the list scrolls
// after the 8th (run 042); CREATIONS shows 8 of its 9 items the same way (Session 27 screenshots).
constexpr int kPanelRows = mouse_smart_core::kPanelRows;  // (8)
constexpr float kUiW = 1280, kUiH = 720;
constexpr uint16_t kPadUp = 0x0001, kPadDown = 0x0002, kPadA = 0x1000, kPadB = 0x2000;
// A press set in frame N is seen from the next frame's input poll (after VdSwap) until release_frame: hold 2 = seen in
// one frame; gap 0 = the next press is set in N + 2, seen in N + 3. One frame pressed, one released took every press
// (run 4350: 6 presses, 6 rows); 2 held + 3 released (the first version) made a fixed pace Jarrod felt as lag.
constexpr int kHoldFrames = 2, kGapFrames = 0;
constexpr int kMaxPresses = mouse_smart_core::kMaxPresses;  // (40)
static_assert(mouse_smart_core::kLapseFrames == mouse_press::kExpireFrames && mouse_smart_core::kPressUp == mouse_press::kUp &&
              mouse_smart_core::kPressDown == mouse_press::kDown && mouse_smart_core::kPressAccept == mouse_press::kAccept);
static_assert(mouse_grid_core::kPressUp == mouse_press::kUp && mouse_grid_core::kPressDown == mouse_press::kDown &&
              mouse_grid_core::kPressLeft == mouse_press::kLeft && mouse_grid_core::kPressRight == mouse_press::kRight &&
              mouse_grid_core::kPressAccept == mouse_press::kAccept);
constexpr int kMaxSlots = 16;

struct Box {
  float x0 = 0, y0 = 0, x1 = 0, y1 = 0;
  bool set = false;
};

struct State {
  // The mouse (UI thread -> the press step on the game thread): the item to move to, a pending click, wheel presses.
  mouse_ask::AskCell ask;           // the item to move to + a pending click on it + who armed it, ONE word (S111 MOUSESTATE / ARMATOMIC)
  mouse_ask::CountCell wheel;       // + = DOWN presses wanted, - = UP, and who armed them (one word, S111 ARMATOMIC)
  std::atomic<uint64_t> back_until{0};  // right click: its button (mouse_back::g_right_click_button) is held until this guest frame (not counting it)
  int hover_item = -1;              // UI thread: the item under the mouse at the last move (-1 = none), in the list
  uint32_t hover_menu = 0;          // the open list then (SmartMenu +364)
  // Game thread (the press step): the target being walked to, the presses spent on it, no press before next_frame; the
  // SmartMenu, its open list and the frame of the last step (the budget lapses when one changes: src\mouse_smart_core.h).
  int active_target = -2, presses = 0;
  uint64_t next_frame = 0;
  uint32_t step_sm = 0, step_list = 0;
  uint64_t step_frame = 0;
  uint32_t logged_menu = 0xFFFFFFFF;  // UI thread: the list logged last
  rex::ui::Window* window = nullptr;
};

inline State& S() {
  static State s;
  return s;
}

// (S111 MOUSEBOX: the rows' boxes are read from the game's row widget, SmartRowAt below; no set-text capture.)

// S111 MOUSEVERBS review / ARMATOMIC: the menus' per-frame steps (game thread) act on what a mouse event armed. Each armed word
// carries the source of the event that armed it (src\mouse_ask.h, written with the value by the listener): while a script runs a
// step drops what the OS mouse armed (a leftover from before the script: a pad route's presses must not fight it), only the word
// it read (mouse_ask::Unheld), and follows what the script's own mouse verbs armed. The OS mouse cannot arm anything while a
// script runs (MouseHeld, at the listener).
inline bool StepHolds(bool armed_by_script) { return mouse_script::StepHolds(g_input_script.Busy(), armed_by_script); }

inline int64_t NowMs() {
  return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch())
      .count();
}

inline uint8_t* Guest(uint32_t a) { return REX_KERNEL_MEMORY()->TranslateVirtual<uint8_t*>(a); }
inline uint32_t Read32(uint32_t a) { return rex::memory::load_and_swap<uint32_t>(Guest(a)); }
inline float ReadF(uint32_t a) {
  const uint32_t w = Read32(a);
  float f;
  std::memcpy(&f, &w, 4);
  return f;
}
inline uint32_t SmartMenu() { return Read32(kSmartMenuPtr); }
// The open list's scroll (the item in the panel's first row) in the live context; false when the context word is not 0 / 1.
inline bool ListScroll(uint32_t sm, int& scroll) {
  return menu_scroll::ListScroll(sm, [](uint32_t a) { return Read32(a); }, scroll);
}
// The open list's item count in the live context (word +20 of its list record, src\menu_scroll.h ListItemCount): the rows
// at positions past it keep the hidden select_set (sub_828407A0 +248). False when the context word is not 0 / 1.
inline bool ListCount(uint32_t sm, int& count) {
  return menu_scroll::ListItemCount(sm, [](uint32_t a) { return Read32(a); }, count);
}
// The item at list position `pos` / the list position of an item (src\menu_scroll.h: the list holds only the accepted
// items, packed; the cursor SM+352 is an item), -1 when none.
inline int ListItemAt(uint32_t sm, int pos) { return menu_scroll::ListItemAt(sm, [](uint32_t a) { return Read32(a); }, pos); }
inline int ListPosOf(uint32_t sm, int item) { return menu_scroll::ListPosOf(sm, [](uint32_t a) { return Read32(a); }, item); }

// UI thread: the open list's row (0 = the panel's first) under the game-screen point, or -1. Row k's Text_1 element of
// panel 1's widget (SM+11664; its index is into the bound layout's +12 node, as the game's row filler reads it:
// src\mouse_hit_core.h RowAt, S111 MAINMENUBOX), shown and holding text, for a position below the list's count; its box
// from its world matrix (mouse_hit.h: the row slide included). Row k shows list position scroll + k (sub_8283EAD8 places
// position - scroll in row k; the item there: ListItemAt). Only the panel's 8 rows (kPanelRows, run 042: the 9th filled
// row sits below the panel for the scroll).
inline int SmartRowAt(uint32_t sm, float ux, float uy) {
  int scroll = 0, items = 0;
  if (!ListScroll(sm, scroll) || !ListCount(sm, items)) return -1;
  const uint32_t widget = mouse_hit::Word(sm + kSmCurrentRowsOffset);
  const int count = std::min(std::min(int(mouse_hit::Word(widget + kRowsCountOffset)), kPanelRows), items - scroll);
  return mouse_hit_core::RowAt(widget, count, ux, uy, mouse_hit::Word, mouse_hit::Float,
                               [](uint32_t e) { return mouse_hit::Shown(e) && mouse_hit::HasText(e); });
}

// In a match (Jarrod, Session 67: "we shouldn't use any mouse controls in matches"). The SmartMenu does not exist
// there anyway (menu_ui.md); this says it outright.
// The current sequence's id (75 = the main menu, 9 = in game, 76 = Create a Superstar, 35 = 30 Years of WrestleMania;
// docs\systems\menu_ui.md), 0 if none.
inline uint32_t SequenceId() {
  const uint32_t mgr = Read32(kSequenceManagerPtr);
  const uint32_t seq = mgr ? Read32(mgr) : 0;
  return seq ? Read32(seq + kSequenceIdOffset) : 0;
}
inline bool InMatch() { return SequenceId() == kSequenceInGame; }

// The list is what the player sees: its menu id is a list (< 1000; 1000 and up are screens such as the match setup or
// GRAPHICS, drawn over the list, whose rows the game keeps setting underneath: run 4343, menu 1300) and no message box
// is busy (the message manager's state +16: 5 idle, 0 none; 1 opening, 2 waiting, 3 answered: docs\systems\menus.md).
inline bool ListActive(uint32_t sm) {
  if (!sm || Read32(sm + kMenuOffset) >= 1000) return false;
  const uint32_t mm = Read32(kMessageManagerPtr);
  const uint32_t st = mm ? Read32(mm + kMessageStateOffset) : 0;
  return st == 0 || st == 5;
}

// S111 MOUSEBOX: the SmartMenu lists' press step (mouse_press.h), on the game thread at the fill of the SmartMenu's mixin
// (SM+48), which runs only while that mixin has the input. The walk is src\mouse_smart_core.h Step (S111 BUDGET): this is its
// gate, its guest and its log line. The game's own move lands on the target (sub_82842C08: the cursor sound, the action code
// +368, the preview, the highlight; Session 67 run 4350); while the row slide runs (ramp 0 of SM+436 busy) the list input
// skips its tick (sub_82842C08 +10..+20), so no press then.
struct SmartEnv {
  uint32_t Rd(uint32_t a) const { return Read32(a); }
  int Cursor(uint32_t sm) const { return int(Read32(sm + kCursorOffset)); }
  void StoreCursor(uint32_t sm, int item) const {
    rex::memory::store_and_swap<uint32_t>(Guest(sm + kCursorOffset), uint32_t(item));
  }
  uint32_t List(uint32_t sm) const { return Read32(sm + kMenuOffset); }
  bool RampBusy(uint32_t sm) const {
    return mouse_hit::Word(mouse_hit::Word(sm + kSmRampEntriesOffset) + kRampBusyOffset) != 0;
  }
};
inline uint32_t SmartStep(uint32_t mixin, bool& done) {
  State& s = S();
  const uint32_t sm = SmartMenu();
  // the gate: a screen / message box over the list, the song picker (lane 292) drop the asks
  const bool open = sm && mixin == sm + kSmMixinOffset && ListActive(sm) && !InMatch() && !music_picker::PickerIsOpen();
  // S111 MOUSEVERBS review: while a script runs, what the OS mouse armed (a leftover from before it) is dropped, the ask with
  // its budget; what the script's own mouse verbs armed walks on (StepHolds). One load gives each word and its source, and the
  // drop takes only the word read: a script's arm written since is kept (S111 ARMATOMIC, mouse_ask::Unheld)
  if (mouse_ask::Unheld(s.ask, StepHolds).dropped) mouse_smart_core::Traits::LapseBudget(s.active_target);
  mouse_ask::Unheld(s.wheel, StepHolds);
  const uint64_t frame = g_guest_frame.load(std::memory_order_relaxed);
  SmartEnv env;
  const uint32_t press = mouse_smart_core::Step(s, env, sm, open, frame, done);
  if (!press) return 0;
  if (REXCVAR_GET(wwe2k14_mouse_menus_log))
    REXLOG_INFO("[wwe2k14][mouse] frame {}: press word {:X} (cursor {}, target {})", frame, press,
                int(Read32(sm + kCursorOffset)), s.ask.Load().target);
  return press;
}

// UI thread: (re)arm the SmartMenu's press step after the mouse asked for something.
inline void ArmSmart() {
  if (const uint32_t sm = SmartMenu()) mouse_press::Arm(sm + kSmMixinOffset, &SmartStep);
}

// Game thread (XamInputGetState, player 1): our press on top of the real pad, only while the list still draws (A
// opens another screen: the press must not stay held into it).
inline void SlotPadFilter(rex::input::X_INPUT_STATE* state, uint64_t frame);
inline void ListPadFilter(rex::input::X_INPUT_STATE* state, uint64_t frame);
inline void ArenaPadFilter(rex::input::X_INPUT_STATE* state, uint64_t frame);
inline void LegendPadFilter(rex::input::X_INPUT_STATE* state, uint64_t frame);
inline void DumpTextElements();
inline void PadFilter(rex::input::X_INPUT_STATE* state) {
  if (music_picker::PickerIsOpen()) return;  // lane 292: the song picker owns the pad (a mouse click is the picker's, not a press for the menu under it)
  State& s = S();
  const uint64_t frame = g_guest_frame.load(std::memory_order_relaxed);
  if (REXCVAR_GET(wwe2k14_mouse_menus_dump)) {
    REXCVAR_SET(wwe2k14_mouse_menus_dump, false);
    DumpTextElements();
  }
  if (frame < s.back_until.load())  // right click: the screen's back (src\mouse_back.h)
    state->gamepad.buttons = uint16_t(state->gamepad.buttons | mouse_back::g_right_click_button.load());
  SlotPadFilter(state, frame);  // the player slots' moves / A (S111 MOUSENATIVE: the superstar grid presses its own mixin, GridStep)
  ListPadFilter(state, frame);  // the UI lists' jump / A
  ArenaPadFilter(state, frame);  // the arena tiles' jump / A
  LegendPadFilter(state, frame);  // the legend's A / B clicked
}

// A keyboard-mode bind on the right mouse button (keybind_* holding "RMB"): then the right click is the player's own.
inline bool RightButtonBound() {
  if (rex::cvar::GetFlagByName("mnk_mode") != "true") return false;
  for (const std::string& name : rex::cvar::ListFlags())
    if (name.rfind("keybind_", 0) == 0 && rex::cvar::GetFlagByName(name).find("RMB") != std::string::npos) return true;
  return false;
}

// The keyboard-as-pad mapping holds the mouse for the right stick: leave the mouse to it. Also while an input script
// plays (harness routes; the live channel's batches): it has the controller, a stray pointer must not move its menus.
// And never in a match.
inline bool MnkHoldsMouse() {
  return rex::cvar::GetFlagByName("mnk_mode") == "true" && rex::cvar::GetFlagByName("mnk_mouse") == "true";
}
inline bool MouseHeld() {
  // S111 MOUSEVERBS: a running script holds back the OS mouse; an event the script delivered itself (mouse_script::Scope) passes.
  return mouse_script::Held(MnkHoldsMouse(), g_input_script.Busy(), mouse_script::Scripted()) ||
         music_picker::PickerIsOpen();  // lane 292: the USER PLAYLIST picker takes the mouse (its own overlay reads it)
}
// S111 FIXSTORY: a match (sequence 9) holds the mouse except while the Create-A-Story editor, which runs in sequence 9, runs
// (src\mouse_story_gate.h: its story program and story object); PauseHasMouse below keeps the plain sequence test.
inline bool MouseTaken() { return MouseHeld() || mouse_story_gate::MatchHoldsMouse(); }
// S111 MOUSEPAUSE / MOUSECONFIRM: in a match the mouse reaches the pause menu and the questions it opens only, while one of
// their list widgets has the input and the pause is up (src\mouse_ingame.h Up); never the gameplay controls.
inline bool PauseHasMouse() { return InMatch() && !MouseHeld() && mouse_ingame::Up(); }

// The picture fills the window (no letterbox, no wide / tall factor): the plain scaling.
inline bool PlainPicture() {
  auto factor = [](const char* n) { return std::strtod(rex::cvar::GetFlagByName(n).c_str(), nullptr); };
  return rex::cvar::GetFlagByName("present_letterbox") == "false" && factor("gpu_wide_factor") <= 1.001 &&
         factor("gpu_tall_factor") <= 1.001;
}

// UI thread: the window pixel (x, y) in the game's 1280 x 720 screen; false outside the picture.
inline bool ToUi(int32_t x, int32_t y, float& ux, float& uy) {
  rex::ui::Window* w = S().window;
  if (!w) return false;
  const float ww = float(w->GetActualPhysicalWidth()), wh = float(w->GetActualPhysicalHeight());
  if (ww <= 0 || wh <= 0) return false;
  // Session 72 part 9: with --wwe2k14_aspect wider / taller than 16:9 (src\ultrawide.h) the presenter stretches the
  // frame, but the menus are squeezed into it first: on screen they are the centred 16:9 again.
  mouse_script::PixelToUi(float(x), float(y), ww, wh, PlainPicture(), ux, uy);
  return ux >= 0 && uy >= 0 && ux < kUiW && uy < kUiH;
}

// UI thread: the list item under the window pixel, or -1 (and the open list's id).
inline int ItemAt(int32_t x, int32_t y, uint32_t& menu) {
  float ux = 0, uy = 0;
  menu = 0;
  if (!ToUi(x, y, ux, uy)) return -1;
  const uint32_t sm = SmartMenu();
  if (!ListActive(sm)) return -1;
  menu = Read32(sm + kMenuOffset);
  const int row = SmartRowAt(sm, ux, uy);
  int scroll = 0;
  if (row < 0 || !ListScroll(sm, scroll)) return -1;
  State& s = S();
  if (menu != s.logged_menu) {
    s.logged_menu = menu;
    REXLOG_INFO("[wwe2k14][mouse] list {}: rows from the game's row widget (SmartMenu+11664), scroll {}", menu, scroll);
  }
  return ListItemAt(sm, scroll + row);  // (the item shown there: the list skips the refused items)
}

// ---- Session 67, part 3: the superstar select grid (setup screen 2000; docs\systems\menus.md "superstar select").
// The portrait grid is a widget of the game's shared grid input (row +20, column +36: the same base as the on-screen
// keyboard). Its per-frame copy sub_82856B40(W) runs while it has the input (W = the grid base; [W+220] = the select
// screen, [W+232] the player choosing); a move goes W's "cursor moved" -> sub_828584F0(W-44) -> sub_8282F550(screen,
// player, &column, &row): the start position comes in through the two pointers, the press's direction walks to the
// next selectable cell (sub_8282C648), the result goes back through them (run 4352, listings). A jump: one press with
// the start set to the target itself (the walk tests its start first, skipping only the cell the cursor is on), so the
// game's own move lands on the target (its preview, frame and sound). Selectable: the cell's character id sub_8293A180(table, column,
// row) is not 512 (empty) and sub_8282C298(model, id) says yes; model = [screen + 56796], table = [[model+16] + 56792].
// S111 MOUSEGRID: where the cells are on screen is the game's own layout (mouse_layout.h SelectCellAt): the cells and the
// tab row are elements of the select screen's YXMLBIN layout, the ones the game puts each player's grid cursor on
// (sub_8282C320; rows 0-3 by sub_82828E40's tables, the tabs by sub_82828D30's ranges), placed by the draw of record 125
// (DrawFacePanel). S67's measured lattice (x 199 + 44.05 (column - 1), y 409 + 50 row) agreed within 1 px and is gone.
constexpr uint32_t kGridScreenOffset = 220, kGridRowOffset = 20, kGridColOffset = 36, kScreenModelOffset = 56796,
                   kModelTableHolderOffset = 16, kTableOffset = 56792, kEmptyCell = 512;
// W's class: the select panel's input mixin (the one vtable whose slot 37 is sub_82856B40, q vtable --of): an armed W whose
// memory now holds another object (the screen closed) is not stepped (GridStep calls guest code on pointers read from W).
constexpr uint32_t kSelectPanelMixinVtable = 0x82038500;
constexpr uint16_t kPadLeft = 0x0004, kPadRight = 0x0008;

struct Grid {
  std::atomic<uint32_t> widget{0};   // W, the grid seen last (game thread)
  std::atomic<int64_t> seen_ms{0};   // when its per-frame copy last ran
  // UI -> game: the cell to jump to (mouse_ask::RowCol, -1 = none) + a pending click on it (A) + who armed it, ONE word (S111
  // ARMATOMIC: the cell, its select and the source change together)
  mouse_ask::AskCell ask;
  int hover_col = -2, hover_row = -2;  // UI thread: the cell under the pointer at the last move
  // Game thread (GridStep, at the grid mixin's fill; S111 MOUSENATIVE: no pad buttons).
  uint64_t next_frame = 0;
  bool jump_pending = false;
  int jump_col = 0, jump_row = 0, active_col = -1, active_row = -1, tries = 0;
  uint32_t jump_screen = 0, jump_side = 0;
};

inline Grid& G() {
  static Grid g;
  return g;
}

inline bool GridUp() { return G().seen_ms.load() && NowMs() - G().seen_ms.load() < 150; }

// The tab row (row 4): the walk snaps columns 0-2 / 3-5 / 17-19 / 20-22 to the tabs at 0 CUSTOM SUPERSTARS, 3
// DOWNLOADED SUPERSTARS, 17 DIVAS (SUPERSTARS while the divas show), 20 MANAGERS and takes those outright (listing
// 0x8282C7EC-0x8282C908). Their boxes are the tab pictures' (S111 MOUSEGRID, mouse_layout.h).
constexpr int kTabRow = 4;

// UI thread: the grid cell (or tab) under the game-screen point, or false (the game's own cell boxes; between two cells'
// pictures, 4 px across and 2 px down, nothing).
inline bool CellAt(float ux, float uy, int& col, int& row) { return mouse_layout::SelectCellAt(ux, uy, col, row); }

// Game thread: a guest call with word arguments (the registers put back after).
inline uint32_t CallGuest(PPCContext& ctx, uint8_t* base, void (*fn)(PPCContext&, uint8_t*), uint32_t a0, uint32_t a1,
                          uint32_t a2 = 0) {
  const PPCContext saved = ctx;
  ctx.r3.u64 = a0, ctx.r4.u64 = a1, ctx.r5.u64 = a2;
  ctx.lr = 0;
  fn(ctx, base);
  const uint32_t r = ctx.r3.u32;
  ctx = saved;
  return r;
}

}  // namespace wwe2k14::mouse_menu

REX_EXTERN(sub_8293A180);  // (table, column, row) -> the cell's character id, 512 = empty
REX_EXTERN(sub_8282C298);  // (model, id) -> 1 if the id can be picked here

namespace wwe2k14::mouse_menu {

inline bool CellSelectable(PPCContext& ctx, uint8_t* base, uint32_t w, int col, int row) {
  if (row == kTabRow) return col == 0 || col == 3 || col == 17 || col == 20;  // the walk takes the tabs outright
  const uint32_t screen = Read32(w + kGridScreenOffset);
  const uint32_t model = screen ? Read32(screen + kScreenModelOffset) : 0;
  const uint32_t holder = model ? Read32(model + kModelTableHolderOffset) : 0;
  const uint32_t table = holder ? Read32(holder + kTableOffset) : 0;
  if (!table) return false;
  const uint32_t id = CallGuest(ctx, base, sub_8293A180, table, uint32_t(col), uint32_t(row));
  return id != kEmptyCell && CallGuest(ctx, base, sub_8282C298, model, id) != 0;
}

// Session 76 (two players, the keyboard as player 2): each side choosing has a grid of its own, [W+232] = the side
// (the participant: run 4815, 2P on the left = 0 and 1P on the right = 1, then swapped; the move sub_8282F550 gets the
// same as r4). The mouse drives the grid the game fills from the mouse's pad (S114 SELECT2 review: mouse_grid_core PadDrives,
// the mixin's pad mask; it replaced the side test, which refused a COM's grid bound to every pad).
constexpr uint32_t kGridSideOffset = 232;

// Game thread, once a frame while the grid has the input (sub_82856B40's hook: slot 37 of the panel mixin's dispatch, after its
// fill): the grid the mouse's pad drives. S111 MOUSENATIVE: the press is GridStep's, at the next fill of that mixin.
inline void OnGridFrame(uint32_t w) {
  Grid& g = G();
  mouse_layout::NoteSelectScreen(Read32(w + kGridScreenOffset));  // S111 MOUSEGRID: [W + 220] = the select screen
  const uint32_t pad_mask = Read32(w + mouse_grid_core::kMixinPadMask);
  if (!mouse_grid_core::PadDrives(pad_mask, g_mouse_user.load(std::memory_order_relaxed))) return;
  if (!GridUp())  // (it had not run for 150 ms: the grid got the input again)
    REXLOG_INFO("[wwe2k14][mouse] superstar grid has the input (widget {:08X}, side {}, column {}, row {}, pad mask {:08X})", w,
                int32_t(Read32(w + kGridSideOffset)), int(Read32(w + kGridColOffset)), int(Read32(w + kGridRowOffset)),
                pad_mask);
  g.widget = w;
  g.seen_ms = NowMs();
}

// S111 MOUSENATIVE: the superstar grid's press step (src\mouse_grid_core.h GridStep; src\mouse_press.h), on the game thread at
// the fill of the grid W = the panel's own input mixin (vtable 0x82038500: slot 8 the fill, slot 37 sub_82856B40), before that
// tick's dispatch: the jump's RIGHT (8, the walk's start = the target, the sub_8282F550 hook) or the pick (16) goes into W + 56
// and the game's own move / accept takes it in that tick. The pad press it replaces (S67) was held two frames, seen a poll later
// by every mixin on the pad, and allowed one press every third frame: the grid hover's lag.
struct GridEnv {
  PPCContext& ctx;
  uint8_t* base;
  bool Current(uint32_t w) const { return w == G().widget.load() && Read32(w) == kSelectPanelMixinVtable; }
  bool Pressed(uint32_t w) const { return Read32(w + mouse_press::kPressWord) != 0; }  // (after the game's fill: the player's)
  int Col(uint32_t w) const { return int(Read32(w + kGridColOffset)); }
  int Row(uint32_t w) const { return int(Read32(w + kGridRowOffset)); }
  bool Selectable(uint32_t w, int col, int row) const { return CellSelectable(ctx, base, w, col, row); }
  bool Open() const { return SmartMenu() && !InMatch(); }
  bool Holds(bool armed_by_script) const { return StepHolds(armed_by_script); }
  void GaveUp(int tc, int tr, int tries, int col, int row) const {
    if (REXCVAR_GET(wwe2k14_mouse_menus_log))
      REXLOG_INFO("[wwe2k14][mouse] grid: column {} row {} not reached (tries {}); cursor at {} / {}", tc, tr, tries, col, row);
  }
};
inline uint32_t GridStep(PPCContext& ctx, uint8_t* base, uint32_t w, bool& done) {
  Grid& g = G();
  const uint64_t frame = g_guest_frame.load(std::memory_order_relaxed);
  GridEnv env{ctx, base};
  const uint32_t press = mouse_grid_core::GridStep(g, env, w, frame, done);
  if (g.jump_pending) g.jump_screen = Read32(w + kGridScreenOffset), g.jump_side = Read32(w + kGridSideOffset);
  if (press && REXCVAR_GET(wwe2k14_mouse_menus_log))
    REXLOG_INFO("[wwe2k14][mouse] grid frame {}: press word {:X} (cursor {} / {}, target {} / {})", frame, press,
                env.Col(w), env.Row(w), g.jump_col, g.jump_row);
  return press;
}

// UI thread: arm the grid's press step on the grid seen last (the mouse's side).
inline void ArmGrid() {
  if (const uint32_t w = G().widget.load()) mouse_press::Arm(w, &GridStep);
}

// UI thread, before a grid hover / wheel arms: a pending click wins while its press step can still spend it; one whose step
// is gone (mouse_press::Live: done, replaced by another action or expired) lapses, the SmartMenu's and the UI lists' rule (S111
// MOUSENATIVE review: else it held every later hover off, and the next arm stepped it, accept included).
inline void LapseClick(mouse_ask::AskCell& ask, uint32_t mixin) {
  if (const mouse_ask::Ask p = ask.Load(); p.select() && !mouse_press::Live(mixin)) ask.ClearIf(p);
}

// ---- Session 67, part 4: the player slots of the select screens (1P / COM; Jarrod's 6-man screen, runs 4356-4360).
// Which slot the player's controller sits in is not a number: each participant's record (sub_82921ED8(manager, index)
// = manager + [manager + 11000] * 1100 + (index + 1) * 156, manager = [0x839294C0]) holds the controller driving it
// at +60 (-1 = COM): the player's slot is the participant whose +60 is 0 (run 4356: L0 -> 0, one DOWN -> 2, RIGHT -> 3).
// Participants are numbered left to right, row by row (Jarrod: "it might be left to right"). The slot choice runs
// sub_82856E58(panel) once per panel a frame (sub_82861D50 +190: r3 = the panel; [panel + 264] = the select screen,
// [screen + 44 + 4 i] its panels, [panel + 276] = the participant; hooked: the screen and the input).
// S111 MOUSEGRID: where each slot is on screen is the game's own number, for every match layout (handicaps, the
// Elimination Chamber, the Royal Rumble too): every frame the panel's draw sub_828620B8 writes the panel's place (its
// dummy element [panel + 296]'s layout position, plus the panel floats when the participant is paired) into the record
// node of its name bar (+80 / +84, sub_823BF9E8) and draws the bar there; the slot's box is that bar's picture pieces
// (mouse_layout.h SlotBox; S67's screenshot layouts and the menu-id families are gone). A hover steps the controller there
// with LEFT / RIGHT (the other column) and UP / DOWN (another row), one press at a time, looking again after each.
constexpr uint32_t kParticipantManagerPtr = 0x839294C0, kParticipantBlockOffset = 11000, kParticipantStride = 156,
                   kParticipantBlockStride = 1100, kParticipantControllerOffset = 60, kPanelParticipantOffset = 276;

struct Slots {
  std::atomic<int64_t> seen_ms{0};  // the slot choice's handler last ran
  uint64_t count_frame = 0;         // game thread: the frame of the handler's last call
  uint32_t building = 0;            // game thread: the participants whose handler ran this frame (bit p)
  std::atomic<uint32_t> live{0};    // the same, of the last whole frame: the slots on screen
  // UI -> game.
  mouse_ask::AskCell ask;  // the slot to step to (-1 = none) + a pending click (A) + who armed it, ONE word (S111 ARMATOMIC)
  int hover = -2;  // UI thread
  // Game thread presses.
  uint64_t next_frame = 0;
  std::atomic<uint64_t> release_frame{0};
  std::atomic<uint16_t> buttons{0};
  int active_target = -1, tries = 0;
};

inline Slots& SL() {
  static Slots s;
  return s;
}

inline bool SlotsUp() { return SL().seen_ms.load() && NowMs() - SL().seen_ms.load() < 150; }

// (S111 MOUSEGRID: the slots' boxes are the game's own, mouse_layout.h SlotBox; no measured layouts to pick.)

// The participant the mouse's controller drives (0; Session 76: the keyboard's, g_mouse_user), or -1.
inline int PlayerSlot(int count) {
  const uint32_t mgr = Read32(kParticipantManagerPtr);
  if (!mgr) return -1;
  const uint32_t first = mgr + Read32(mgr + kParticipantBlockOffset) * kParticipantBlockStride;
  const uint32_t pad = uint32_t(g_mouse_user.load(std::memory_order_relaxed));
  for (int i = 0; i < count; ++i)
    if (Read32(first + uint32_t(i + 1) * kParticipantStride + kParticipantControllerOffset) == pad) return i;
  return -1;
}

// The seat table's guest reads (src\mouse_slot_graph.h Env), page-checked.
struct SlotGraphEnv {
  uint8_t Byte(uint32_t a) const { return mouse_layout::Byte(a); }
  uint32_t Word(uint32_t a) const { return mouse_layout::Word(a); }
};

// Game thread, once a frame while the slot choice has the input: the next press toward the target. S114 MS_MATCHSETUP: the
// direction is the game's own (the per-pad step sub_8282EF50 moves the controller by the seat table, src\mouse_slot_graph.h),
// from where the player is, seated or not (position 6: the controller in the middle, no box): the handicap / Elimination
// Chamber / Rumble layouts, where a box-centre guess left the seat or the player started unseated, walk as the game moves.
inline void OnSlotFrame() {
  namespace sg = mouse_slot_graph;
  Slots& sl = SL();
  const uint64_t frame = g_guest_frame.load(std::memory_order_relaxed);
  if (frame < sl.next_frame) return;
  // S111 ARMATOMIC: one load = the slot, its select and who armed it (held: dropped, only the word read)
  const mouse_ask::Ask ask = mouse_ask::Unheld(sl.ask, StepHolds).value;
  const int target = ask.target;
  if (target < 0) return;
  // Only the slots whose handler ran last frame (the screen builds six panels for every match, sub_82830190: a panel
  // the draw skips keeps a stale or never-written bar record).
  const uint32_t screen = mouse_layout::SelectScreen(), live = sl.live.load();
  int count = 0;
  for (int p = 0; p < mouse_layout::kMaxPanels; ++p) count += mouse_layout::Live(live, p);
  const int seated = PlayerSlot(mouse_layout::kMaxPanels);
  const int cur = seated >= 0 ? seated : sg::kUnseated;
  const bool shown = target < sg::kSeats && mouse_layout::Live(live, target) && mouse_layout::PublishedSlotBox(target).set;
  const uint32_t pad = uint32_t(g_mouse_user.load(std::memory_order_relaxed));
  // The step moves no controller while +48428 is 1, and only pad +48448 while +56864 is 1 / 2 (sub_8282EF50 +64..+110).
  const uint32_t one_pad = screen ? mouse_layout::Word(screen + sg::kScreenOnePad) : 0;
  const bool moves = screen && mouse_layout::Word(screen + sg::kScreenNoMoves) != 1 &&
                     !((one_pad == 1 || one_pad == 2) && mouse_layout::Word(screen + sg::kScreenPad) != pad);
  if (!shown || !SmartMenu() || GridUp() || InMatch() || (cur != target && !moves)) {
    sl.ask.ClearIf(ask);
    return;
  }
  if (target != sl.active_target) sl.active_target = target, sl.tries = 0;
  uint16_t press = 0;
  if (cur == target) {
    if (sl.ask.ClearIf(ask) && ask.select()) press = kPadA;  // spent only if still the ask read: the A goes with it
  } else if (int32_t(mouse_layout::Word(screen + sg::kScreenFocus)) < int32_t(mouse_layout::Word(sg::kFocusGate))) {
    return;  // a box or menu above the screen's focus level: the step reads no direction (sub_8282EF50 +D4..+E0); not a try
  } else if (++sl.tries > 8) {
    sl.ask.ClearIf(ask);
    return;
  } else {
    const uint32_t mgr = mouse_layout::Word(kParticipantManagerPtr);
    const uint32_t block = mgr ? mgr + mouse_layout::Word(mgr + kParticipantBlockOffset) * kParticipantBlockStride : 0;
    const uint32_t layout = block ? mouse_layout::Word(block + sg::kBlockLayout) : 0;
    SlotGraphEnv env;
    const uint32_t entry = layout ? sg::EntryOf(env, mouse_layout::Word(layout + sg::kLayoutKey)) : 0;
    uint32_t taken = 0;  // seats another controller holds, or whose lock word is set (sub_8282ABF0 +F0..+110)
    for (int s = 0; block && s < sg::kSeats; ++s) {
      const uint32_t c = mouse_layout::Word(block + uint32_t(s + 1) * kParticipantStride + kParticipantControllerOffset);
      if ((c != 0xFFFFFFFFu && c != pad) || mouse_layout::Word(screen + sg::kScreenLock + 4 * uint32_t(s))) taken |= 1u << s;
    }
    const int d = sg::FirstDir(env, entry, int(pad), cur, target, taken);
    if (d < 0) {  // no way there now (taken, locked, or no layout for this match): nothing pressed
      if (REXCVAR_GET(wwe2k14_mouse_menus_log))
        REXLOG_INFO("[wwe2k14][mouse] slots: no way from {} to {} (layout entry {:08X}, taken {:02X})", cur, target, entry,
                    taken);
      sl.ask.ClearIf(ask);
      return;
    }
    constexpr uint16_t kDirPad[sg::kDirs] = {kPadUp, kPadDown, kPadLeft, kPadRight};  // sg::Dir order
    press = kDirPad[d];
  }
  // S114 TOUCHMENU: a touch tap's walk drops its A (src\touch_tap.h: select, not enter)
  press = uint16_t(touch_tap::Filter(press, touch_tap::kPadMoveBits, touch_tap::kPadAccept));
  if (!press) return;
  if (REXCVAR_GET(wwe2k14_mouse_menus_log))
    REXLOG_INFO("[wwe2k14][mouse] slots frame {}: press {:04X} (player in slot {}, target {}, {} slots)", frame, press,
                cur, target, count);
  sl.buttons = press;
  sl.release_frame = frame + kHoldFrames;
  sl.next_frame = frame + kHoldFrames + 1;
}

// Game thread, each call of the slot choice's handler (one per panel a frame; r3 = the panel).
inline void OnSlotHandler(uint32_t panel) {
  Slots& sl = SL();
  const bool own = mouse_layout::IsPanel(panel);
  if (own) mouse_layout::NoteSelectScreen(mouse_layout::Word(panel + mouse_layout::kPanelScreen));
  // S114 SLOTRACE: the panel's hide / un-hide pass is done (sub_82861D50 returns right after this handler): its box, for the UI
  if (own) mouse_layout::PublishSlotBox(panel);
  const uint64_t frame = g_guest_frame.load(std::memory_order_relaxed);
  if (frame != sl.count_frame) {  // the first panel of a new frame: the last frame's set is whole
    const bool fresh = !SlotsUp();
    // S114 SEATCLICK: kept across a stall (frames, not wall time: mouse_layout.h NextLive); `fresh` only feeds the log below
    sl.live = mouse_layout::NextLive(frame, sl.count_frame, sl.building);
    sl.building = 0;
    sl.count_frame = frame;
    if (fresh) REXLOG_INFO("[wwe2k14][mouse] player slots have the input");
    sl.seen_ms = NowMs();
    OnSlotFrame();
  }
  if (const int p = own ? int(mouse_layout::Word(panel + mouse_layout::kPanelParticipant)) : -1;
      p >= 0 && p < mouse_layout::kMaxPanels)
    sl.building |= 1u << p;
}

inline void SlotPadFilter(rex::input::X_INPUT_STATE* state, uint64_t frame) {
  Slots& sl = SL();
  if (const uint16_t add = sl.buttons.load(); add && frame < sl.release_frame && NowMs() - sl.seen_ms.load() < 60)
    state->gamepad.buttons = uint16_t(state->gamepad.buttons | add);
}

// UI thread: the slot (its participant) under the game-screen point, or -1: the boxes the game thread published after each
// panel's slot handler (S114 SLOTRACE, mouse_layout.h PublishSlotBox), never the hide flags the game is rewriting.
inline int SlotAt(float ux, float uy) { return mouse_layout::PublishedSlotAt(SL().live.load(), ux, uy); }

// ---- Session 67, part 5: the UI system's list widget (the PLAY / MATCH RULES / SELECT ARENA bar after the superstar
// select, the MATCH RULES rows; release run 4361: memory scan + write watch; coverage run 043: the list probe in
// probes\probes.cpp). A list (vtable 0x820660A8) steps its input in sub_82B49A70(list) while it has the focus: a press
// -> sub_82B49458(list, [list + 88] +- 1), the game's set-selected (stores the item at +88 through its +12 object and at
// +856; skips disabled items). +584 = the layout (0 = vertical, UP / DOWN; 1 = horizontal, LEFT / RIGHT), +612 = the
// item count. A list draws one layout node of its screen's tree: [[[list + 8] + 8] + 704] + [list + 576] * 272 ([list
// + 8] points into the stack: valid only while the step runs). The items' labels are text elements whose parent word
// (+16) is that node, their text first set in item order (bar: PLAY, MATCH RULES, SELECT ARENA; the bar's 11 variants
// with SAVE / CHANGE PARTICIPANTS / SIMULATE are 11 nodes; MATCH RULES: the four rows, then blank description lines),
// and their boxes (world centre +768 / +772, size +448 / +452) are where the items are (run 043: bar 298 / 640 / 982 x
// 598, 320 x 28; rows at y 234 + 24 n, 520 x 24 centred at x 468, the row band to x 1072). The set-text hook files each
// text element under its parent; the step hook takes the node's first `count` non-blank labels (only if they run along
// the list's axis), publishes their boxes, and makes the mouse's jump as for the SmartMenu lists: [list + 88] is put
// next to the target and one press lets the game's own step land there (its sound and highlight).
constexpr uint32_t kListIndexOffset = 88, kListOwnerOffset = 8, kListNodeIdOffset = 576, kListLayoutOffset = 584,
                   kListCountOffset = 612, kOwnerTreeOffset = 8, kTreeNodeCountOffset = 140, kTreeNodesOffset = 704,
                   kNodeStride = 272, kElemParentOffset = 16, kElemStringOffset = 1136;
// S111 MOUSEBOX: the list's input mixin (a 220-byte mixin made by sub_82B48218 +D8..+128; the list step sub_82B49A70 and the
// page input sub_82B4A858 read its press word): the item jump / pick / value arrow press it (mouse_press.h).
constexpr uint32_t kListMixinOffset = 924;
constexpr int kMaxListItems = 24, kMaxUiLists = 4;

// The page header of a list's screen (MATCH RULES: "LB /// RB ENVIRONMENT"; run 4363, the text dump): the LB / RB
// button glyphs are text elements with the text ids 45004 / 45008 in another node of the same tree (MATCH RULES: node
// 3, the rows' pages are nodes 0-2), and each page is its own list whose node id is the page (ENVIRONMENT 0, the next
// two 1 and 2; RB on the last page does nothing). The page marks (three slashes) sit evenly between the two glyphs.
constexpr uint32_t kTextIdLb = 45004, kTextIdRb = 45008;
constexpr uint16_t kPadLb = 0x0100, kPadRb = 0x0200;
// Between two page presses of a page-mark jump: a tab press right after a tab change is dropped (run 4364, the arena:
// page 2 -> page 0 went RB-wise fine but stopped on page 1 going back; the second LB came 3 frames after the first).
// A UI-list screen's page-mark jump stays one LB / RB press per page: LB / RB on a page calls the dispatcher
// sub_82B55A78 with the NEIGHBOURING page's list (coverage run 044, trace: RB on page 1 -> page 2's list, which runs
// that page's enter, sub_82B17320; page 3's is sub_82B16108), and handing it page 3's list instead (run 4365) ran
// page 3's enter while the caller gave page 2's list the input: header RULES over page 2's rows, and leaving gave the
// game's "No win conditions have been set" notice. Not done again without the caller's focus change mapped.
constexpr uint64_t kPageSettleFrames = 12;
// The list's item records (sub_82B45CE8): 80 bytes each from [list + 760], [list + 764] of them; the halfword at +32,
// bit 0 = hidden.
constexpr uint32_t kListRecordsOffset = 760, kListRecordCountOffset = 764, kListRecordStride = 80;

// The match setup bar's button legend (Jarrod: "click these at the bottom"; 4361 capture measured, 1280 x 720): "D-pad
// ENTRANCE: ON" x 348-490 (the D-pad up / down icon: the bar itself only uses LEFT / RIGHT), "LT RT MATCH PACE:
// NORMAL" with LT x 520-531, RT 539-552, the words 559-728, all at y 645-668. OFF is wider than ON: the pace item
// moves right a little (the LT / RT split at 538 holds for most of it). LT / RT are triggers: pressed as the unused
// button bits below, turned into full trigger values by the pad filter.
constexpr uint16_t kPadLtTrigger = 0x0400, kPadRtTrigger = 0x0800;
constexpr float kLegendY0 = 645, kLegendY1 = 668, kLegendEntranceX0 = 348, kLegendEntranceX1 = 495,
                kLegendLtX0 = 512, kLegendSplitX = 538, kLegendPaceX1 = 750;

}  // namespace wwe2k14::mouse_menu
#include "mouse_ui_gauge.h"  // S114 MS_UISLIDER: the options gauges' pure rules (the bar's fraction, the goal word, the seek)
namespace wwe2k14::mouse_menu {
static_assert(mouse_ui_gauge::kActGauge != kPadA && mouse_ui_gauge::kActGauge != kPadLeft &&
              mouse_ui_gauge::kActGauge != kPadRight);

struct UiList {
  uint32_t list = 0, nodes = 0, node = 0;  // node: the list's layout node (its elements: the labels, mouse_hit.h)
  bool legend = false;  // the match setup bar: its legend's ENTRANCE / MATCH PACE take clicks
  int layout = 0, count = 0, page = 0, pages = 0;  // pages > 1: the header below is set
  std::array<Box, kMaxListItems> items{}, values{};  // values: a row's value text (vertical lists): a click on the row selects only
  // S114 ARROWS review: a row's value arrows as the game drew them (mouse_ui_gauge.h kArrowLName / kArrowRName; the cursor row's)
  std::array<Box, kMaxListItems> arrow_l{}, arrow_r{};
  // S114 MS_UISLIDER: a gauge row's track box (option_gauge_1) and its track / fill (option_gauge_beta) elements
  std::array<Box, kMaxListItems> tracks{};
  std::array<uint32_t, kMaxListItems> track_e{}, fill_e{};
  Box lb{}, rb{};
  int64_t seen_ms = 0;
};

// What the pointer is on: an item (`after`: the press once there, A / LEFT / RIGHT; mouse_ui_gauge::kActGauge = the gauge's
// seek, `gauge` its goal fraction), a page mark, or LB / RB.
struct UiHit {
  uint32_t list = 0, nodes = 0;
  int item = -1, page = -1;
  uint16_t after = 0, direct = 0;
  float gauge = -1;  // S114 MS_UISLIDER: a click on a gauge's bar: the fraction along it
};

struct UiLists {
  // Game thread -> UI thread: the lists that stepped lately.
  std::mutex mutex;
  std::array<UiList, kMaxUiLists> lists{};
  std::atomic<int64_t> seen_ms{0};
  // UI -> game.
  // Each ONE word with who armed it (S111 ARMATOMIC, mouse_ask::KeyedCell): the item (key = the list, target = the item, act =
  // the press on reaching it: A / LEFT / RIGHT, 0 = a hover: the list, the item and the press change together); a header or
  // legend button (key = the tree's node array, act = the button); a page mark (key = the node array, target = the page).
  mouse_ask::KeyedCell item, direct, page;
  uint32_t hover_list = 0;  // UI thread
  int hover = -1;
  // Game thread presses.
  uint64_t next_frame = 0, page_timeout = 0;
  std::atomic<uint64_t> release_frame{0};
  std::atomic<uint16_t> buttons{0};
  int active_target = -1, tries = 0, page_from = -1, page_tries = 0;
  uint32_t active_list = 0, logged_list = 0, logged_node = 0, refused_list = 0;
  uint64_t step_next = 0;  // game thread (ListPressStep): no new item press before this frame
  // S114 MS_UISLIDER: a gauge's goal (mouse_ui_gauge::Goal, ONE word: the list, the row, the fraction; 0 = none); the gauge a
  // held click started on (UI thread); the seek toward the goal, its row and learned step (game thread, GaugeStep).
  std::atomic<uint64_t> gauge{0};
  uint32_t drag_list = 0;
  int drag_item = -1;
  mouse_ui_gauge::Seek seek;
};

inline UiLists& UL() {
  static UiLists u;
  return u;
}

inline bool UiListsUp() { return UL().seen_ms.load() && NowMs() - UL().seen_ms.load() < 150; }

// A guest word our code may read (inside a heap, readable page; src/guest_read.h), else 0.
inline uint32_t SafeRead32(uint32_t a) { return a && !(a & 3) && GuestWordReadableFast(a) ? Read32(a) : 0; }

// Debug (wwe2k14_mouse_menus_dump): every element with a box of the UI lists' nodes seen in the last second and of the
// SmartMenu's row holder, with its layout name, kind, text id and box (S111 MOUSEBOX: read from the nodes, mouse_hit.h).
inline void DumpElements(uint32_t holder, const char* what) {
  int n = 0;
  const int32_t count = mouse_hit::ElementCount(holder);
  for (int32_t i = 0; i < count && i < 512; ++i) {
    const uint32_t e = mouse_hit::ElementAt(holder, i);
    const mouse_hit::Rect r = mouse_hit::Box(e);
    if (!r.set) continue;
    REXLOG_INFO("[wwe2k14][mouse] dump {} {:08X}: element {} '{}' kind {} text id {} shown {} box ({:.0f}, {:.0f}) - "
                "({:.0f}, {:.0f})",
                what, holder, i, mouse_hit::Name(e), mouse_hit::Word(e + mouse_hit::kElemKind), mouse_hit::TextId(e),
                mouse_hit::Shown(e) ? 1 : 0, r.x0, r.y0, r.x1, r.y1);
    ++n;
  }
  REXLOG_INFO("[wwe2k14][mouse] dump {} {:08X}: {} of {} elements have a box", what, holder, n, count);
}
inline void DumpTextElements() {
  std::vector<uint32_t> nodes;
  {
    UiLists& u = UL();
    std::lock_guard lock(u.mutex);
    const int64_t now = NowMs();
    for (const UiList& l : u.lists)
      if (l.list && l.node && now - l.seen_ms < 1000) nodes.push_back(l.node);
  }
  for (const uint32_t node : nodes) DumpElements(node, "UI list node");
  if (const uint32_t sm = SmartMenu())
    DumpElements(mouse_hit::RowNode(mouse_hit::Word(sm + kSmCurrentRowsOffset)), "SmartMenu rows");
}

struct TextBox {
  Box box;
  float cx = 0, cy = 0;
};

// A shown text element holding text, with a box: its box, else false.
inline bool LabelBox(uint32_t e, TextBox& t) {
  if (!mouse_hit::Shown(e) || mouse_hit::Word(e + mouse_hit::kElemKind) != mouse_hit::kKindText || !mouse_hit::HasText(e))
    return false;
  const mouse_hit::Rect r = mouse_hit::Box(e);
  if (!r.set || r.x1 - r.x0 >= 1280 || r.y1 - r.y0 >= 200) return false;
  t = {{r.x0, r.y0, r.x1, r.y1, true}, (r.x0 + r.x1) / 2, (r.y0 + r.y1) / 2};
  return true;
}

// S114 MS_UISLIDER: the gauges of a list's node: each shown track option_gauge_1 directly followed by its fill
// option_gauge_beta (the layout's gauge_setNN groups, MnUIHD.pac p6/0), with the track's drawn box.
struct GaugeEl {
  Box box;
  uint32_t track = 0, fill = 0;
};
struct GaugeEls {
  std::array<GaugeEl, kMaxListItems> els{};
  int n = 0;
};
inline GaugeEls FindGauges(uint32_t node) {
  GaugeEls g;
  for (int32_t i = 0, n = mouse_hit::ElementCount(node); i + 1 < n && i < 512 && g.n < kMaxListItems; ++i) {
    const uint32_t e = mouse_hit::ElementAt(node, i);
    if (!mouse_hit::Shown(e) || mouse_hit::Word(e + mouse_hit::kElemKind) == mouse_hit::kKindText) continue;
    if (mouse_hit::Name(e) != mouse_ui_gauge::kTrackName) continue;
    const uint32_t f = mouse_hit::ElementAt(node, i + 1);
    if (mouse_hit::Name(f) != mouse_ui_gauge::kFillName) continue;
    const mouse_hit::Rect r = mouse_hit::Box(e);
    if (r.set) g.els[size_t(g.n++)] = {{r.x0, r.y0, r.x1, r.y1, true}, e, f};
  }
  return g;
}

// S114 ARROWS review: the shown value arrows of a list's node (mouse_ui_gauge.h kArrowLName / kArrowRName, kind 5), drawn boxes.
struct ArrowEl {
  Box box;
  bool right = false;
};
struct ArrowEls {
  std::array<ArrowEl, 2 * kMaxListItems> els{};
  int n = 0;
};
inline ArrowEls FindArrows(uint32_t node) {
  ArrowEls a;
  for (int32_t i = 0, n = mouse_hit::ElementCount(node); i < n && i < 512 && a.n < 2 * kMaxListItems; ++i) {
    const uint32_t e = mouse_hit::ElementAt(node, i);
    if (!mouse_hit::Shown(e) || mouse_hit::Word(e + mouse_hit::kElemKind) != mouse_ui_gauge::kArrowKind) continue;
    const std::string name = mouse_hit::Name(e);
    const bool right = name == mouse_ui_gauge::kArrowRName;
    if (!right && name != mouse_ui_gauge::kArrowLName) continue;
    const mouse_hit::Rect r = mouse_hit::Box(e);
    if (r.set) a.els[size_t(a.n++)] = {{r.x0, r.y0, r.x1, r.y1, true}, right};
  }
  return a;
}

// Game thread, the list's input step (before it runs): publish the items' boxes (and the page header), read from the
// list's layout node (S111 MOUSEBOX: its own text elements, boxes from their world matrix, mouse_hit.h; an item-link table
// in the node record, sub_82B3D100's, names each item's element exactly: the match setup bars of p3/0); then the next
// header / page-mark press. The item jump / pick / value arrow are ListPressStep's (the list's own press word).
inline void OnListStep(uint32_t list) {
  UiLists& u = UL();
  const int layout = int(SafeRead32(list + kListLayoutOffset)), count = int(SafeRead32(list + kListCountOffset));
  if ((layout != 0 && layout != 1) || count <= 0 || count > kMaxListItems) return;
  const uint32_t owner = SafeRead32(list + kListOwnerOffset), tree = SafeRead32(owner + kOwnerTreeOffset);
  const uint32_t nodes = SafeRead32(tree + kTreeNodesOffset), id = SafeRead32(list + kListNodeIdOffset);
  const uint32_t node_count = SafeRead32(tree + kTreeNodeCountOffset);
  if (!nodes || id >= node_count) return;
  const uint32_t node = nodes + id * kNodeStride;
  UiList l;
  l.list = list, l.nodes = nodes, l.node = node, l.layout = layout, l.count = count, l.page = int(id),
  l.seen_ms = NowMs();
  std::vector<TextBox> texts;
  for (int32_t i = 0, n = mouse_hit::ElementCount(node); i < n && i < 512 && texts.size() < 64; ++i)
    if (TextBox t; LabelBox(mouse_hit::ElementAt(node, i), t)) texts.push_back(t);
  // The page header: the LB / RB glyphs (text ids 45004 / 45008) in any node of this tree.
  for (uint32_t j = 0; j < node_count && j < 32; ++j) {
    const uint32_t nd = nodes + j * kNodeStride;
    for (int32_t i = 0, n = mouse_hit::ElementCount(nd); i < n && i < 512; ++i) {
      const uint32_t e = mouse_hit::ElementAt(nd, i);
      const int32_t tid = mouse_hit::TextId(e);
      if (tid != int32_t(kTextIdLb) && tid != int32_t(kTextIdRb)) continue;
      if (TextBox t; LabelBox(e, t)) (tid == int32_t(kTextIdLb) ? l.lb : l.rb) = t.box;
    }
  }
  if (l.lb.set && l.rb.set && l.lb.x1 < l.rb.x0 && std::fabs(l.lb.y0 - l.rb.y0) < 4 && node_count >= 3)
    l.pages = std::min(int(node_count) - 1, 8);  // the pages' nodes, then the header's
  // The items: the labels sharing one column (vertical) or one row (horizontal), the first such group of `count`
  // (the leftmost / topmost: a vertical list's values share a column too), in screen order.
  auto along = [layout](const TextBox& t) { return layout == 1 ? t.cx : t.cy; };
  auto across = [layout](const TextBox& t) { return layout == 1 ? t.cy : t.cx; };
  std::vector<TextBox> items;
  // The node's item-link table, when it has one: item i's element is named by the layout (sub_82B3D100's table).
  bool linked = false;
  if (mouse_hit::LinkCount(node) > 0) {
    items.resize(size_t(count));
    int found = 0;
    for (int i = 0; i < count; ++i)
      if (TextBox t; LabelBox(mouse_hit::LinkedElement(node, i), t)) items[size_t(i)] = t, ++found;
    linked = found == count;
    if (!linked) items.clear();
  }
  // Hidden items (records +32 bit 0; set-selected and the count skip them) keep their labels: MATCH RULES page 3
  // outside Extreme Rules has 6 items but 10 row labels, the four SLOT rows hidden (run 4364). Then a column of one
  // label per record is taken and the hidden records' labels dropped.
  const uint32_t records = SafeRead32(list + kListRecordsOffset);
  const int record_count = int(SafeRead32(list + kListRecordCountOffset));
  for (const int want : {count, record_count}) {
    if (linked) break;
    float best = 1e9f;
    for (const TextBox& key : texts) {
      std::vector<TextBox> group;
      for (const TextBox& t : texts)
        if (std::fabs(across(t) - across(key)) <= 2) group.push_back(t);
      if (int(group.size()) == want && across(key) < best) best = across(key), items = std::move(group);
    }
    if (int(items.size()) != want) continue;
    if (want != count) {  // one label per record: drop the hidden ones
      std::sort(items.begin(), items.end(), [&](const TextBox& a, const TextBox& b) { return along(a) < along(b); });
      std::vector<TextBox> shown;
      for (int r = 0; r < want && records && want <= 64; ++r)
        if (!(SafeRead32(records + uint32_t(r) * kListRecordStride + 32) & 0x00010000u)) shown.push_back(items[r]);
      items = std::move(shown);
    }
    break;
  }
  if (int(items.size()) != count) {
    if (list != u.refused_list) {
      u.refused_list = list;
      REXLOG_INFO("[wwe2k14][mouse] UI list {:08X}: {} items but no column of {} labels in node {:08X} ({} texts): no "
                  "mouse there",
                  list, count, count, node, texts.size());
    }
    return;
  }
  if (!linked)  // (a linked list is already in item order)
    std::sort(items.begin(), items.end(), [&](const TextBox& a, const TextBox& b) { return along(a) < along(b); });
  const GaugeEls gauges = layout == 0 ? FindGauges(node) : GaugeEls{};  // S114 MS_UISLIDER: the options gauges
  const ArrowEls arrows = layout == 0 ? FindArrows(node) : ArrowEls{};  // S114 ARROWS review: the value arrows drawn now
  for (int i = 0; i < count; ++i) {  // each item's box reaches halfway to its neighbours; rows span their centred panel
    const TextBox& t = items[size_t(i)];
    Box b = t.box;
    if (layout == 1) {
      if (i > 0) b.x0 = (items[size_t(i - 1)].cx + t.cx) / 2;
      if (i + 1 < count) b.x1 = (t.cx + items[size_t(i + 1)].cx) / 2;
    } else {
      if (i > 0) b.y0 = (items[size_t(i - 1)].cy + t.cy) / 2;
      if (i + 1 < count) b.y1 = (t.cy + items[size_t(i + 1)].cy) / 2;
      b.x1 = std::max(b.x1, kUiW - b.x0);
      for (const TextBox& v : texts)  // the row's value (right of the label, same height): a click on the row selects only
        if (std::fabs(v.cy - t.cy) < 3 && v.box.x0 >= t.box.x1 - 2) l.values[size_t(i)] = v.box;
      for (int k = 0; k < gauges.n; ++k) {  // S114 MS_UISLIDER: the row's gauge (its track's centre in the row's band)
        const GaugeEl& g = gauges.els[size_t(k)];
        const float gy = (g.box.y0 + g.box.y1) / 2;
        if (gy >= b.y0 && gy < b.y1)
          l.tracks[size_t(i)] = g.box, l.track_e[size_t(i)] = g.track, l.fill_e[size_t(i)] = g.fill;
      }
      for (int k = 0; k < arrows.n; ++k) {  // S114 ARROWS review: the row's drawn arrows (their centre in the row's band)
        const ArrowEl& a = arrows.els[size_t(k)];
        const float ay = (a.box.y0 + a.box.y1) / 2;
        if (ay >= b.y0 && ay < b.y1) (a.right ? l.arrow_r : l.arrow_l)[size_t(i)] = a.box;
      }
    }
    l.items[size_t(i)] = b;
  }
  // The match setup bar (across, 3-5 buttons on the row at y ~598): its legend takes clicks.
  l.legend = layout == 1 && count >= 3 && count <= 5 && std::fabs(items[0].cy - 598) < 10;
  {
    std::lock_guard lock(u.mutex);
    size_t slot = 0;
    for (size_t i = 0; i < u.lists.size(); ++i) {
      if (u.lists[i].list == list) {
        slot = i;
        break;
      }
      if (u.lists[i].seen_ms < u.lists[slot].seen_ms) slot = i;
    }
    u.lists[slot] = l;
  }
  u.seen_ms = l.seen_ms;
  if (list != u.logged_list || node != u.logged_node) {
    u.logged_list = list, u.logged_node = node;
    REXLOG_INFO("[wwe2k14][mouse] UI list {:08X} has the input: {} items {}, node {:08X}, first ({:.0f}, {:.0f}) - "
                "({:.0f}, {:.0f}); page {} of {}",
                list, count, layout ? "across" : "down", node, l.items[0].x0, l.items[0].y0, l.items[0].x1,
                l.items[0].y1, l.page + 1, l.pages);
  }
  // The mouse's next press.
  const uint64_t frame = g_guest_frame.load(std::memory_order_relaxed);
  if (frame < u.next_frame) return;
  auto press = [&](uint16_t b, const char* what) {
    if (REXCVAR_GET(wwe2k14_mouse_menus_log))
      REXLOG_INFO("[wwe2k14][mouse] UI list frame {}: press {:04X} ({}; item {}, page {}, list {:08X})", frame, b, what,
                  Read32(list + kListIndexOffset), id, list);
    u.buttons = b;
    u.release_frame = frame + kHoldFrames;
    u.next_frame = frame + kHoldFrames + 1;
  };
  if (InMatch()) {
    u.item.Clear(), u.direct.Clear(), u.page.Clear();
    return;
  }
  // S111 ARMATOMIC: one load per word = the value and who armed it; a held one (a script runs and the OS mouse armed it) is
  // dropped, and every drop takes only the word read (a script's arm the UI thread wrote since is kept)
  mouse_ask::Unheld(u.item, StepHolds);
  if (const mouse_ask::Keyed d = mouse_ask::Unheld(u.direct, StepHolds).value; d.act && d.key == nodes && u.direct.ClearIf(d))
    return press(d.act, "header / legend button clicked");  // LB / RB clicked
  const mouse_ask::Keyed pk = mouse_ask::Unheld(u.page, StepHolds).value;
  if (const int pt = pk.target; pt >= 0 && pk.key == nodes) {  // a page mark clicked
    if (pt == int(id) || pt >= l.pages) {
      u.page.ClearIf(pk);
    } else if (int(id) != u.page_from || frame >= u.page_timeout) {  // the last press took (or timed out): the next
      if (++u.page_tries > 8) {
        u.page.ClearIf(pk);
      } else {
        u.page_from = int(id);
        u.page_timeout = frame + 60;
        press(pt > int(id) ? kPadRb : kPadLb, "to the page clicked");
        u.next_frame = frame + kHoldFrames + kPageSettleFrames;
      }
    }
    return;
  }
}

// ---- S114 MS_UISLIDER: the OPTIONS gauges (sliders) of a UI list's rows (src\mouse_ui_gauge.h: the rules and the game's
// facts). Game thread: the seek toward the bar's goal at the list's own mixin fill, one LEFT / RIGHT a press, until the game's
// own fill is within half a step of it (nothing is written).
// The fill's fraction of the track now (value 0: the setter hides the fill, sub_82B3BBD0), -1 = not readable.
inline float GaugeFillNow(uint32_t list, int item) {
  uint32_t track = 0, fill = 0;
  {
    UiLists& u = UL();
    std::lock_guard lock(u.mutex);
    for (const UiList& l : u.lists)
      if (l.list == list && item >= 0 && item < kMaxListItems) track = l.track_e[size_t(item)], fill = l.fill_e[size_t(item)];
  }
  const mouse_hit::Rect t = mouse_hit::Box(track);
  if (!t.set || !fill) return -1;
  if (!mouse_hit::Shown(fill)) return 0;
  const mouse_hit::Rect f = mouse_hit::Box(fill);
  return mouse_ui_gauge::FillFraction(t.x1 - t.x0, f.set ? f.x1 - f.x0 : 0);
}
// A live goal belongs to this mixin's list.
inline bool GaugeLive(uint32_t mixin) {
  const mouse_ui_gauge::Goal g = mouse_ui_gauge::Unpack(UL().gauge.load());
  return g.live && SafeRead32(g.list + kListMixinOffset) == mixin;
}
inline uint32_t GaugeStep(uint32_t mixin, bool& done) {
  UiLists& u = UL();
  const uint64_t word = u.gauge.load();
  const mouse_ui_gauge::Goal g = mouse_ui_gauge::Unpack(word);
  // The goal reached or dropped: the arm ends only if the mouse set no newer goal since the load (a drag's is sought next fill).
  auto finish = [&]() -> uint32_t {
    uint64_t seen = word;
    if (u.gauge.compare_exchange_strong(seen, 0)) done = true, mouse_ui_gauge::End(u.seek);
    return 0;
  };
  if (!g.live || SafeRead32(g.list + kListMixinOffset) != mixin || InMatch()) {
    done = true;
    return 0;
  }
  if (int(SafeRead32(g.list + kListIndexOffset)) != g.item) return finish();  // the row lost the cursor (the pad moved it)
  mouse_ui_gauge::Follow(u.seek, g.list, g.item);  // (the same row: its learned step is kept)
  const float now = GaugeFillNow(g.list, g.item);
  if (now < 0) return finish();
  const uint64_t frame = g_guest_frame.load(std::memory_order_relaxed);
  const mouse_ui_gauge::Act a = mouse_ui_gauge::Next(u.seek, g.fraction, now, frame >= u.step_next);
  if (a == mouse_ui_gauge::Act::Done) return finish();
  if (a == mouse_ui_gauge::Act::None) return 0;
  u.step_next = frame + 3;
  const bool left = a == mouse_ui_gauge::Act::Left;
  if (REXCVAR_GET(wwe2k14_mouse_menus_log))
    REXLOG_INFO("[wwe2k14][mouse] UI list frame {}: gauge row {} fill {:.3f}, goal {:.3f}: {} (list {:08X})", frame, g.item, now,
                g.fraction, left ? "LEFT" : "RIGHT", g.list);
  return left ? mouse_press::kLeft : mouse_press::kRight;
}

// S111 MOUSEBOX: the UI list's press step (mouse_press.h), on the game thread at the fill of the list's own mixin
// ([list + 924]): the jump toward the target item (the step adds +-1 to [list + 88], so it starts next to the target and
// one direction lets the game's set-selected land there: its sound and highlight), then the pick (accept) or the value
// arrow (LEFT / RIGHT) asked for. Three frames between presses (the set-selected move can go through the pending move
// +96 / +100). An item the cursor cannot rest on (src\ui_list_rules.h Refused: set-selected walks past it) gets no press
// at all, so the highlight stays where it is; a target not reached in 4 presses (a list we read wrong) is given up.
inline uint32_t ListPressStep(uint32_t mixin, bool& done) {
  UiLists& u = UL();
  const mouse_ask::Keyed ask = u.item.Load();  // S111 ARMATOMIC: the list, the item, the press after and who armed them
  const uint32_t list = ask.key;
  const int target = ask.target;
  if (target < 0 && GaugeLive(mixin)) return GaugeStep(mixin, done);  // S114 MS_UISLIDER: on the row: a gauge's bar
  if (!list || target < 0 || SafeRead32(list + kListMixinOffset) != mixin || StepHolds(ask.scripted()) || InMatch()) {
    done = true;  // (OnListStep drops a held word)
    return 0;
  }
  const int layout = int(SafeRead32(list + kListLayoutOffset)), count = int(SafeRead32(list + kListCountOffset));
  if (target >= count || (layout != 0 && layout != 1) ||
      ui_list_rules::Refused(list, [](uint32_t a) { return SafeRead32(a); }, target)) {
    u.item.ClearIf(ask);
    done = true;
    return 0;
  }
  const uint64_t frame = g_guest_frame.load(std::memory_order_relaxed);
  if (frame < u.step_next) return 0;
  if (target != u.active_target || list != u.active_list) u.active_target = target, u.active_list = list, u.tries = 0;
  const int index = int(Read32(list + kListIndexOffset));
  uint32_t press = 0;
  if (index == target) {
    if (!u.item.ClearIf(ask)) return 0;  // the mouse asked again since the load: the next fill walks that
    const uint16_t a = ask.act;          // the press goes with the ask it was clicked with
    if (a == mouse_ui_gauge::kActGauge) return GaugeStep(mixin, done);  // S114 MS_UISLIDER: reached: the bar's seek starts
    press = a == kPadA ? mouse_press::kAccept : a == kPadLeft ? mouse_press::kLeft : a == kPadRight ? mouse_press::kRight : 0;
    done = true;
  } else if (++u.tries > 4) {  // never got there (a list we read wrong)
    u.item.ClearIf(ask);
    done = true;
    return 0;
  } else {
    const bool forward = target > index;
    if (std::abs(target - index) > 1)  // start the step next to the target
      rex::memory::store_and_swap<uint32_t>(Guest(list + kListIndexOffset), uint32_t(forward ? target - 1 : target + 1));
    press = layout == 1 ? (forward ? mouse_press::kRight : mouse_press::kLeft)
                        : (forward ? mouse_press::kDown : mouse_press::kUp);
  }
  if (!press) return 0;
  u.step_next = frame + 3;
  if (REXCVAR_GET(wwe2k14_mouse_menus_log))
    REXLOG_INFO("[wwe2k14][mouse] UI list frame {}: press word {:X} (item {}, target {}, list {:08X})", frame, press,
                index, target, list);
  return press;
}

// UI thread: arm the press step on the list's own mixin.
inline void ArmList(uint32_t list) {
  if (const uint32_t m = SafeRead32(list + kListMixinOffset)) mouse_press::Arm(m, &ListPressStep);
}

// UI thread (S114 MS_UISLIDER): a click on a gauge's bar sets its goal and starts a drag from it; any other click drops both.
inline void GaugeClick(const UiHit& h) {
  UiLists& u = UL();
  const bool bar = h.after == mouse_ui_gauge::kActGauge && h.gauge >= 0;
  u.drag_list = bar ? h.list : 0, u.drag_item = bar ? h.item : -1;
  u.gauge.store(bar ? mouse_ui_gauge::Pack({h.list, h.item, h.gauge, true}) : 0);
}
inline void GaugeDragEnd() {
  UiLists& u = UL();
  u.drag_list = 0, u.drag_item = -1;
}
// A move with the left button held after a bar click: the goal follows the pointer along the bar (x only; past its ends = its
// ends). False: no such drag.
inline bool GaugeDrag(float ux) {
  UiLists& u = UL();
  if (!u.drag_list || u.drag_item < 0 || u.drag_item >= kMaxListItems) return false;
  Box t{};
  {
    std::lock_guard lock(u.mutex);
    const int64_t now = NowMs();
    for (const UiList& l : u.lists)
      if (l.list == u.drag_list && now - l.seen_ms <= 150) t = l.tracks[size_t(u.drag_item)];
  }
  if (!t.set) return false;
  u.gauge.store(mouse_ui_gauge::Pack({u.drag_list, u.drag_item, mouse_ui_gauge::TrackFraction(t.x0, t.x1, ux), true}));
  if (!mouse_press::Live(SafeRead32(u.drag_list + kListMixinOffset))) ArmList(u.drag_list);
  return true;
}
// A seek runs (its goal live, its step armed, no item ask: the arm is the seek's, not a walk's): a hover does not move the row
// meanwhile. (A goal left live by a walk that never reached its row does not hold the hover of a later walk.)
inline bool GaugeBusy() {
  UiLists& u = UL();
  const mouse_ui_gauge::Goal g = mouse_ui_gauge::Unpack(u.gauge.load());
  return g.live && u.item.Load().target < 0 && mouse_press::Live(SafeRead32(g.list + kListMixinOffset));
}

inline void ListPadFilter(rex::input::X_INPUT_STATE* state, uint64_t frame) {
  UiLists& u = UL();
  if (const uint16_t add = u.buttons.load(); add && frame < u.release_frame && NowMs() - u.seen_ms.load() < 60) {
    if (add & kPadLtTrigger) state->gamepad.left_trigger = 255;
    if (add & kPadRtTrigger) state->gamepad.right_trigger = 255;
    state->gamepad.buttons = uint16_t(state->gamepad.buttons | (add & ~(kPadLtTrigger | kPadRtTrigger)));
  }
}

inline bool Inside(const Box& b, float x, float y, float pad = 0) {
  return b.set && x >= b.x0 - pad && x < b.x1 + pad && y >= b.y0 - pad && y < b.y1 + pad;
}

// UI thread: what of a UI list is under the game-screen point (false: nothing).
inline bool UiListHit(float ux, float uy, UiHit& h) {
  UiLists& u = UL();
  const int64_t now = NowMs();
  std::lock_guard lock(u.mutex);
  for (const UiList& l : u.lists) {
    if (!l.list || now - l.seen_ms > 150) continue;
    h = {};
    h.list = l.list, h.nodes = l.nodes;
    if (l.legend && uy >= kLegendY0 && uy < kLegendY1) {  // the bar's legend: ENTRANCE, MATCH PACE (LT / RT)
      if (ux >= kLegendEntranceX0 && ux < kLegendEntranceX1) return h.direct = kPadDown, true;
      if (ux >= kLegendLtX0 && ux < kLegendSplitX) return h.direct = kPadLtTrigger, true;
      if (ux >= kLegendSplitX && ux < kLegendPaceX1) return h.direct = kPadRtTrigger, true;
    }
    if (l.pages > 1) {  // the header: LB, RB, and the page marks between them
      if (Inside(l.lb, ux, uy, 6)) return h.direct = kPadLb, true;
      if (Inside(l.rb, ux, uy, 6)) return h.direct = kPadRb, true;
      if (ux >= l.lb.x1 && ux < l.rb.x0 && uy >= l.lb.y0 - 4 && uy < l.lb.y1 + 4) {
        h.page = std::clamp(int((ux - l.lb.x1) * float(l.pages) / (l.rb.x0 - l.lb.x1)), 0, l.pages - 1);
        return true;
      }
    }
    // S114 ARROWS review: the value arrows the game drew (the cursor row's: mouse_ui_gauge.h OnArrow), before the rows and the gauge
    // bars: a click on one = the walk to its row, then one LEFT / RIGHT (Jarrod, 2026-12-03). S114 ARROWROW: only on the arrow's own
    // row's band (halfway to the neighbour rows, open past the list's ends): elsewhere the click is the row's below (select only).
    for (int i = 0; i < l.count; ++i) {
      const Box &al = l.arrow_l[size_t(i)], &ar = l.arrow_r[size_t(i)];
      const mouse_ui_gauge::ArrowBandY band =
          mouse_ui_gauge::ArrowBand(i, l.count, l.items[size_t(i)].y0, l.items[size_t(i)].y1);
      if (al.set && mouse_ui_gauge::OnArrow(al.x0, al.y0, al.x1, al.y1, band.y0, band.y1, ux, uy))
        return h.item = i, h.after = kPadLeft, true;
      if (ar.set && mouse_ui_gauge::OnArrow(ar.x0, ar.y0, ar.x1, ar.y1, band.y0, band.y1, ux, uy))
        return h.item = i, h.after = kPadRight, true;
    }
    for (int i = 0; i < l.count; ++i) {
      const Box& b = l.items[size_t(i)];
      if (!(uy >= b.y0 && uy < b.y1)) continue;
      // S114 MS_UISLIDER: a gauge row: its bar sets the value there (the seek), the rest of the row only selects it (A on an
      // options row commits and leaves the page through its ChangeObserver page)
      if (const Box& g = l.tracks[size_t(i)]; g.set) {
        if (mouse_ui_gauge::OnTrack(g.x0, g.y0, g.x1, g.y1, ux, uy))
          return h.item = i, h.after = mouse_ui_gauge::kActGauge, h.gauge = mouse_ui_gauge::TrackFraction(g.x0, g.x1, ux), true;
        if (ux >= b.x0 && ux < b.x1) return h.item = i, h.after = 0, true;
      }
      // A row with a value: a click on the row (its label, its value text) selects it only: never A (A on a MATCH RULES row closes
      // the screen: Jarrod, run 4370) and never a step: only the drawn arrows above change the value (Jarrod, S114 ARROWS, 2026-12-03:
      // "tapping the text ... should simply select it, and tapping the arrows is what changes things"). `after` 0 = the walk only.
      if (ux >= b.x0 && ux < b.x1) return h.item = i, h.after = l.values[size_t(i)].set ? 0 : kPadA, true;
    }
  }
  return false;
}

// ---- Session 67, part 6: the SELECT ARENA tiles (release run 4362: memory scan, write watch in coverage run 043,
// a snapshot of the screen object). The arena screen is one of the shared grid widgets (vtable 0x82039240): the base
// input sub_823BC8C0(W) reads the presses (+56), moves the cursor in sub_823BC968 (row +20, 4 rows at +24; column +36,
// 5 at +40, both wrapping) and calls the widget's vtable +148 every frame, here sub_8286BD68(W) (copies row / column
// to +13540 / +13544; hooked: the arena grid has the input). The column is the tile's place in its row (Royal Rumble
// = row 1, column 2). The tiles are records of 480 bytes from W + 4236, each with a sprite at +184 (vtable
// 0x8206A7B8) whose rectangle is at +408 / +412 (x0, y0) and +424 / +428 (x1, y1) in a 640 x 360 screen (twice that on
// the 1280 x 720 one; ARENAS: 5 / 4 / 4 / 5 tiles, records 0-17, record 18 empty). Rows and columns come from the
// rectangles (rows by height, columns left to right). The jump: the cursor is put next to the target in its row and
// one LEFT / RIGHT press lets the game's own move land there.
constexpr uint32_t kArenaVtable = 0x82039240, kArenaTileBase = 4236, kArenaTileStride = 480, kArenaSpriteOffset = 184,
                   kArenaSpriteVtable = 0x8206A7B8, kArenaRectX0 = 408, kArenaRectY0 = 412, kArenaRectX1 = 424,
                   kArenaRectY1 = 428, kGridWRowOffset = 20, kGridWColOffset = 36;
constexpr int kMaxArenaTiles = 32;
// The grids whose tiles are such sprite records (rect at sprite + 224 / 228 / 240 / 244): the ARENAS tab above, and
// the WRESTLEMANIA ARENAS tab's own grid widget (vtable 0x820394C0, run 4366: memory scan + write watch + snapshot;
// vtable +148 sub_8286D958 copies row / column to +348 / +352, +96 sub_8286F510 scrolls on UP / DOWN past the
// visible rows; 5 columns, 4 visible rows; sprites from +388, the first five records empty: a row kept off screen).
// The custom arenas tab has none on Jarrod's save to look at: no mouse there yet.
// Scrolling (sub_8286F510): DOWN on the last visible row adds 1 to the scroll (+252) up to +256 (the rows in all: 6,
// 28 arenas) - +24 (the rows shown: 4), UP on row 0 takes 1 off down to 0; the wheel scrolls through those presses.
// CUSTOM ARENAS (run 4368, Jarrod's save: 10 rows of EMPTY slots, all navigable): its own grid widget (vtable
// 0x82039390; +148 sub_8286CC68 copies to +1072 / +1076; +96 sub_82870568 scrolls the same way, +256 = 10) without
// sprite records of its own: its tiles are the WRESTLEMANIA layout, measured on screen (first_sprite 0: 5 columns, x
// 164 + 192 col, 184 wide; y 126 + 120 row, 112 tall).
struct SpriteGridClass {
  uint32_t vtable, first_sprite, copy_row, copy_col, scroll;  // first_sprite 0: the measured 5-column layout; scroll 0:
};                                                           // no scrolling
constexpr SpriteGridClass kArenaGrid = {kArenaVtable, kArenaTileBase + kArenaSpriteOffset, 13540, 13544, 0};
constexpr SpriteGridClass kWmArenaGrid = {0x820394C0, 388, 348, 352, 252};
constexpr SpriteGridClass kCustomArenaGrid = {0x82039390, 0, 1072, 1076, 252};
constexpr uint32_t kGridRowsShownOffset = 24, kGridRowsAllOffset = 256;
// The tiles shown (1280 x 720): rows of records above / below the panel (kept for scrolling) are not hovered (run
// 4367: a row sat under the bottom bar at y ~612).
constexpr float kArenaPanelY0 = 110, kArenaPanelY1 = 615;

struct ArenaTile {
  Box box;
  int row = 0, col = 0;
};

struct Arena {
  std::atomic<int64_t> seen_ms{0};
  std::mutex mutex;  // guards tiles / count (game thread -> UI thread)
  std::array<ArenaTile, kMaxArenaTiles> tiles{};
  int count = 0;
  // UI -> game.
  // Each ONE word with who armed it (S111 ARMATOMIC): the tile to jump to (mouse_ask::RowCol, -1 = none) + a pending click on it
  // (A); the wheel's notches (+ = scroll down (rows), - = up).
  mouse_ask::AskCell ask;
  mouse_ask::CountCell wheel;
  int hover_row = -2, hover_col = -2;  // UI thread
  // Game thread presses: the header's on the pad (OnArenaHeader, ArenaPadFilter); the tiles' and the wheel's are ArenaStep's, at
  // the grid's own fill (S111 MOUSENATIVE).
  uint64_t next_frame = 0, step_next = 0;
  std::atomic<uint64_t> release_frame{0};
  std::atomic<uint16_t> buttons{0};
  int tries = 0, active_row = -1, active_col = -1;
  int rows = 0;                                       // the rows of tiles shown (guarded by mutex)
  std::atomic<uint32_t> widget{0};                   // the grid whose tiles were seen last (ArenaStep's mixin)
  std::atomic<const SpriteGridClass*> cls{nullptr};  // its class
  int logged_count = -1;
  // The jump's start next to the target, set inside the game's move (sub_823BC968 hook) right before it runs: set
  // earlier, the screen's per-frame copy drew the highlight there for a frame (Jarrod, run 4363: "the option to the left
  // of the selection hovers" for a split second).
  bool jump_pending = false;
  uint32_t jump_w = 0;
  int jump_row = 0, jump_col = 0, jump_target_row = 0, jump_target_col = 0;
  uint32_t jump_copy_row = 0, jump_copy_col = 0;  // the grid class's copy of the position (its remap / scroll reads it)
  uint64_t jump_until = 0;
  // The header (LB /// RB): seen by the grid's per-frame update even on a tab with nothing to pick; clicks.
  std::atomic<int64_t> header_ms{0};
  mouse_ask::KeyedCell direct;  // LB / RB clicked (act = the button; key unused), with who armed it (S111 ARMATOMIC)
  mouse_ask::KeyedCell page;    // a page mark clicked (target 0-2; key unused), with who armed it
  uint64_t header_frame = 0, page_timeout = 0;
  int page_from = -1, page_tries = 0;
  // (A one-press page jump, starting sub_8286F280's tab step from the slot next to the target, never fired in run
  // 4366: its hook saw no call with the widget. Pages go one LB / RB at a time; Jarrod: a direct jump later, natively.)
};

inline Arena& AR() {
  static Arena a;
  return a;
}

inline bool ArenaUp() { return AR().seen_ms.load() && NowMs() - AR().seen_ms.load() < 150; }

// Game thread, every frame the arena grid has the input (after its copy): the tiles, then the next press.
inline void OnArenaHeader(uint32_t w);
inline void OnArenaFrame(uint32_t w, const SpriteGridClass& c) {
  Arena& a = AR();
  if (c.vtable == kArenaVtable) OnArenaHeader(w);  // (the header also from the update hook, on every tab)
  std::array<ArenaTile, kMaxArenaTiles> tiles{};
  int n = 0;
  if (!c.first_sprite) {  // the measured layout: every slot of the rows shown
    const int rows = std::clamp(int(Read32(w + kGridRowsShownOffset)), 0, 4);
    for (int r = 0; r < rows; ++r)
      for (int col = 0; col < 5; ++col) {
        const float x0 = 164.0f + 192.0f * float(col), y0 = 126.0f + 120.0f * float(r);
        tiles[size_t(n++)].box = {x0, y0, x0 + 184, y0 + 112, true};
      }
  }
  for (int k = 0; c.first_sprite && k < kMaxArenaTiles; ++k) {
    const uint32_t sprite = w + c.first_sprite + uint32_t(k) * kArenaTileStride;
    if (SafeRead32(sprite) != kArenaSpriteVtable) break;
    const float x0 = 2 * ReadF(sprite + kArenaRectX0 - kArenaSpriteOffset),
                y0 = 2 * ReadF(sprite + kArenaRectY0 - kArenaSpriteOffset),
                x1 = 2 * ReadF(sprite + kArenaRectX1 - kArenaSpriteOffset),
                y1 = 2 * ReadF(sprite + kArenaRectY1 - kArenaSpriteOffset);
    if (!(x1 > x0 && y1 > y0 && x1 - x0 < 640 && y1 - y0 < 360)) continue;  // an empty record
    if (y0 < kArenaPanelY0 || y1 > kArenaPanelY1) continue;                   // a row kept off the panel
    tiles[size_t(n++)].box = {x0, y0, x1, y1, true};
  }
  // Rows by height (a new row when the top moves by more than half a tile), columns left to right in each row.
  std::sort(tiles.begin(), tiles.begin() + n, [](const ArenaTile& p, const ArenaTile& q) {
    return std::fabs(p.box.y0 - q.box.y0) > 20 ? p.box.y0 < q.box.y0 : p.box.x0 < q.box.x0;
  });
  int row = 0, col = 0;
  for (int i = 0; i < n; ++i) {
    if (i > 0 && std::fabs(tiles[size_t(i)].box.y0 - tiles[size_t(i - 1)].box.y0) > 20) ++row, col = 0;
    tiles[size_t(i)].row = row, tiles[size_t(i)].col = col++;
  }
  {
    std::lock_guard lock(a.mutex);
    a.tiles = tiles;
    a.count = n;
    a.rows = n ? row + 1 : 0;
  }
  if (!ArenaUp() || n != a.logged_count) {
    a.logged_count = n;
    REXLOG_INFO("[wwe2k14][mouse] arena tiles have the input: {} tiles in {} rows (widget {:08X}, row {}, column {})",
                n, n ? row + 1 : 0, w, Read32(w + kGridWRowOffset), Read32(w + kGridWColOffset));
  }
  a.seen_ms = NowMs();
  // S111 MOUSENATIVE: the tile jump / pick and the wheel are ArenaStep's, at this grid's own fill (the class first: the step
  // reads it once it sees the widget)
  a.cls = &c;
  a.widget = w;
}

// The arena screen's header (run 4363 screenshot, 1280 x 720): LB at x 286-316, RB at 430-460, the three page marks
// (slashes) at 348-395, all around y 96. The tab is W + 4224: 0, 1, 4 for the three tabs (ARENAS, WRESTLEMANIA
// ARENAS, the third; run 4363 snapshot over RB, RB, LB, LB on Jarrod's frozen save: 0 1 4 1 0; other values: no
// page-mark clicks, LB / RB still work).
constexpr Box kArenaLb = {282, 84, 320, 108, true}, kArenaRb = {426, 84, 464, 108, true};
constexpr float kArenaMarksX0 = 345, kArenaMarksX1 = 398, kArenaMarksY0 = 84, kArenaMarksY1 = 108;
constexpr uint32_t kArenaTabOffset = 4224;
constexpr int kArenaTabs[] = {0, 1, 4};

inline bool ArenaHeaderUp() { return AR().header_ms.load() && NowMs() - AR().header_ms.load() < 150; }

inline int ArenaTabIndex(uint32_t w) {
  const int v = int(Read32(w + kArenaTabOffset));
  for (int i = 0; i < 3; ++i)
    if (kArenaTabs[i] == v) return i;
  return -1;
}

// Game thread, once a frame while the arena screen updates (any tab): the header's clicks.
inline void OnArenaHeader(uint32_t w) {
  Arena& a = AR();
  const uint64_t frame = g_guest_frame.load(std::memory_order_relaxed);
  if (frame == a.header_frame) return;
  if (!ArenaHeaderUp()) REXLOG_INFO("[wwe2k14][mouse] arena header is up (widget {:08X}, tab {})", w, ArenaTabIndex(w));
  a.header_frame = frame;
  a.header_ms = NowMs();
  if (frame < a.next_frame) return;
  auto press = [&](uint16_t b, const char* what) {
    if (REXCVAR_GET(wwe2k14_mouse_menus_log))
      REXLOG_INFO("[wwe2k14][mouse] arena frame {}: press {:04X} ({}, tab {})", frame, b, what, ArenaTabIndex(w));
    a.buttons = b;
    a.release_frame = frame + kHoldFrames;
    a.next_frame = frame + kHoldFrames + 1;
  };
  if (InMatch()) {
    a.direct.Clear(), a.page.Clear();
    return;
  }
  // S111 ARMATOMIC: each word with who armed it, one load; held: dropped, only the word read (a script's arm written since stays)
  if (const mouse_ask::Keyed d = mouse_ask::Unheld(a.direct, StepHolds).value; d.act && a.direct.ClearIf(d))
    return press(d.act, "LB / RB clicked");
  const mouse_ask::Keyed pk = mouse_ask::Unheld(a.page, StepHolds).value;
  const int pt = pk.target, cur = ArenaTabIndex(w);
  if (pt < 0) return;
  if (cur < 0 || pt == cur) {
    a.page.ClearIf(pk);
  } else if (cur != a.page_from || frame >= a.page_timeout) {  // the last press took (or timed out): the next
    if (++a.page_tries > 6) {
      a.page.ClearIf(pk);
      return;
    }
    a.page_from = cur;
    a.page_timeout = frame + 60;
    press(pt > cur ? kPadRb : kPadLb, "to the page clicked");
    a.next_frame = frame + kHoldFrames + kPageSettleFrames;
  }
}

// UI thread: a click on the arena header: true if it was one (then handled).
inline bool ArenaHeaderClick(float ux, float uy) {
  Arena& a = AR();
  if (Inside(kArenaLb, ux, uy)) {
    a.direct.Click({0, -1, kPadLb}, mouse_script::ArmedBy());
  } else if (Inside(kArenaRb, ux, uy)) {
    a.direct.Click({0, -1, kPadRb}, mouse_script::ArmedBy());
  } else if (ux >= kArenaMarksX0 && ux < kArenaMarksX1 && uy >= kArenaMarksY0 && uy < kArenaMarksY1) {
    a.page_tries = 0, a.page_from = -1, a.page_timeout = 0;
    const int page = std::clamp(int((ux - kArenaMarksX0) * 3 / (kArenaMarksX1 - kArenaMarksX0)), 0, 2);
    a.page.Click({0, page, 0}, mouse_script::ArmedBy());
  } else {
    return false;
  }
  if (REXCVAR_GET(wwe2k14_mouse_menus_log))
    REXLOG_INFO("[wwe2k14][mouse] arena header click ({:.0f}, {:.0f}): button {:04X}, page {}", ux, uy, a.direct.Load().act,
                a.page.Load().target);
  return true;
}

inline void ArenaPadFilter(rex::input::X_INPUT_STATE* state, uint64_t frame) {
  Arena& a = AR();
  const int64_t seen = std::max(a.seen_ms.load(), a.header_ms.load());
  if (const uint16_t add = a.buttons.load(); add && frame < a.release_frame && NowMs() - seen < 60)
    state->gamepad.buttons = uint16_t(state->gamepad.buttons | add);
}

// UI thread: the tile under the game-screen point (its row and column), or false.
inline bool ArenaTileAt(float ux, float uy, int& row, int& col) {
  Arena& a = AR();
  std::lock_guard lock(a.mutex);
  for (int i = 0; i < a.count; ++i) {
    const ArenaTile& t = a.tiles[size_t(i)];
    if (ux >= t.box.x0 && ux < t.box.x1 && uy >= t.box.y0 && uy < t.box.y1) {
      row = t.row, col = t.col;
      return true;
    }
  }
  return false;
}

// S111 MOUSENATIVE: the SELECT ARENA grids' press step (src\mouse_grid_core.h ArenaStep; src\mouse_press.h), on the game thread
// at the fill of the grid W itself (classes 0x82039240 / 0x820394C0 / 0x82039390: slot 8 the fill, slot 4 the move
// sub_823BC968), before that tick's dispatch: the tile jump's LEFT / RIGHT (the cursor next to the target, set inside the move
// by the sub_823BC968 hook), the wheel's UP / DOWN (the class's scroll, slot 24) and the pick (16) go into W + 56.
struct ArenaEnv {
  const SpriteGridClass& c;
  const std::array<ArenaTile, kMaxArenaTiles>& tiles;
  int n = 0, rows = 0;
  // the tiles' grid is still w and w still holds that class (an armed w whose screen closed holds another object)
  bool Current(uint32_t w) const { return w == AR().widget.load() && Read32(w) == c.vtable; }
  bool Pressed(uint32_t w) const { return Read32(w + mouse_press::kPressWord) != 0; }  // (after the game's fill: the player's)
  int Row(uint32_t w) const { return int(Read32(w + kGridWRowOffset)); }
  int Col(uint32_t w) const { return int(Read32(w + kGridWColOffset)); }
  bool Scrolls() const { return c.scroll != 0; }
  int Scroll(uint32_t w) const { return c.scroll ? int(Read32(w + c.scroll)) : 0; }
  int ScrollMax(uint32_t w) const { return int(Read32(w + kGridRowsAllOffset)) - int(Read32(w + kGridRowsShownOffset)); }
  int Tiles() const { return n; }
  int Rows() const { return rows; }
  int RowLen(int r) const {
    int len = 0;
    for (int i = 0; i < n; ++i) len += tiles[size_t(i)].row == r;
    return len;
  }
  bool Open() const { return !InMatch(); }
  bool Holds(bool armed_by_script) const { return StepHolds(armed_by_script); }
};
inline uint32_t ArenaStep(PPCContext&, uint8_t*, uint32_t w, bool& done) {
  Arena& a = AR();
  const SpriteGridClass* c = a.cls.load();
  if (!c) {  // (no tiles seen yet: nothing was armed through ArmArena)
    done = true;
    return 0;
  }
  std::array<ArenaTile, kMaxArenaTiles> tiles{};
  int n = 0, rows = 0;
  {
    std::lock_guard lock(a.mutex);
    tiles = a.tiles, n = a.count, rows = a.rows;
  }
  const uint64_t frame = g_guest_frame.load(std::memory_order_relaxed);
  ArenaEnv env{*c, tiles, n, rows};
  const uint32_t press = mouse_grid_core::ArenaStep(a, env, w, frame, done);
  if (a.jump_pending) a.jump_w = w, a.jump_copy_row = c->copy_row, a.jump_copy_col = c->copy_col;
  if (press && REXCVAR_GET(wwe2k14_mouse_menus_log))
    REXLOG_INFO("[wwe2k14][mouse] arena frame {}: press word {:X} (at row {} column {}, scroll {})", frame, press,
                env.Row(w), env.Col(w), env.Scroll(w));
  return press;
}

// UI thread: arm the arena step on the grid whose tiles were seen last.
inline void ArmArena() {
  if (const uint32_t w = AR().widget.load()) mouse_press::Arm(w, &ArenaStep);
}

// ---- Session 67, part 7: the button legend's A and B (Jarrod: "the A for Select and the B for back are pressable, just
// like the legend for pace and entrances"). The legend (bottom left, y 645-668) fetches its button icons through the text
// manager from one call site (return address 0x8293CA74; text ids 45000 = A, 45001 = B, 45023 = the D-pad up / down,
// 262 = LT RT; the labels from 0x8293CB0C) each time it is built, in screen order (MATCH RULES: A, B; the setup bar: A,
// B, D-pad, LT RT; run 4361 text probe). A click on its first item presses A only while the last legend built starts
// with A, on its second item B only while that is B (SELECT x 138-230; BACK / CANCEL 250-345; measured, 4361 capture).
constexpr uint32_t kLegendIconCaller = 0x8293CA74, kLegendIconA = 45000, kLegendIconB = 45001;
constexpr float kLegendAX0 = 138, kLegendAX1 = 230, kLegendBX0 = 250, kLegendBX1 = 345;

struct LegendIcons {
  std::mutex mutex;
  std::array<uint32_t, 8> icons{};
  int count = 0;
  uint64_t frame = 0;
  // A click (UI thread -> the pad filter).
  std::atomic<uint16_t> button{0};
  std::atomic<uint64_t> until{0};
};

inline LegendIcons& LG() {
  static LegendIcons l;
  return l;
}

// The GetString hook (any thread): a legend icon; a new frame starts a new legend.
inline void OnTextFetch(uint32_t id, uint32_t lr) {
  if (lr != kLegendIconCaller) return;
  LegendIcons& l = LG();
  const uint64_t frame = g_guest_frame.load(std::memory_order_relaxed);
  std::lock_guard lock(l.mutex);
  if (frame != l.frame) {
    l.count = 0, l.frame = frame;
    if (REXCVAR_GET(wwe2k14_mouse_menus_log))  // which screens build their legend here (sequence: the mode)
      REXLOG_INFO("[wwe2k14][mouse] legend built (frame {}, sequence {}), first icon {}", frame, SequenceId(), id);
  }
  if (l.count < int(l.icons.size())) l.icons[size_t(l.count++)] = id;
}

// UI thread: a click on the legend's A / B item: true if it was one (then pressed).
inline bool LegendClick(float ux, float uy) {
  if (uy < kLegendY0 || uy >= kLegendY1) return false;
  LegendIcons& l = LG();
  uint16_t button = 0;
  {
    std::lock_guard lock(l.mutex);
    if (ux >= kLegendAX0 && ux < kLegendAX1 && l.count >= 1 && l.icons[0] == kLegendIconA) button = kPadA;
    if (ux >= kLegendBX0 && ux < kLegendBX1 && l.count >= 2 && l.icons[1] == kLegendIconB) button = kPadB;
  }
  if (!button) return false;
  l.button = button;
  l.until = g_guest_frame.load(std::memory_order_relaxed) + 2;  // seen by the next frame's input poll
  if (REXCVAR_GET(wwe2k14_mouse_menus_log))
    REXLOG_INFO("[wwe2k14][mouse] legend click ({:.0f}, {:.0f}): {}", ux, uy, button == kPadA ? "A" : "B");
  return true;
}

inline void LegendPadFilter(rex::input::X_INPUT_STATE* state, uint64_t frame) {
  LegendIcons& l = LG();
  if (frame < l.until.load()) state->gamepad.buttons = uint16_t(state->gamepad.buttons | l.button.load());
}

class Listener final : public rex::ui::WindowInputListener {
 public:
  void OnMouseMove(rex::ui::MouseEvent& e) override {
    if (!REXCVAR_GET(wwe2k14_mouse_menus)) return;
    if (PauseHasMouse()) {  // S111 MOUSEPAUSE / MOUSECONFIRM: hover moves the pause menu's (or its question's) cursor
      float ux = -1, uy = -1;
      const bool inside = ToUi(e.x(), e.y(), ux, uy);
      mouse_ingame::Hover(inside, ux, uy);
      return;
    }
    if (MouseTaken()) return;
    {  // S111 WIRE: the creation suite (colour square, editor pages, Create-an-Arena, story, mixin pages); each family is quick when not up
      float ux = 0, uy = 0;
      // S114 MOUSECORE: with the left button held a move is a drag first (a value bar's, a family's); one nobody takes is a move
      if (ToUi(e.x(), e.y(), ux, uy) && ((left_held_ && mouse_creation::OnDrag(ux, uy)) || mouse_creation::OnMove(ux, uy))) return;
    }
    if (mouse_cas::Up()) {  // S111 MOUSECAS: the Create a Superstar editor's list pages: hover moves the game's row cursor
      float ux = 0, uy = 0;  // (a point on no row goes on to the handlers below, as before)
      if (ToUi(e.x(), e.y(), ux, uy) && mouse_cas::OnMove(ux, uy)) return;
    }
    State& s = S();
    // The slot handler keeps running while the portrait grid is open (run 4362: no grid hover after a slot click):
    // the grid goes first.
    if (SlotsUp() && !GridUp() && SmartMenu()) {  // the player slots: a move onto another slot steps there
      float ux = 0, uy = 0;
      const int slot = ToUi(e.x(), e.y(), ux, uy) ? SlotAt(ux, uy) : -1;
      Slots& sl = SL();
      if (slot != sl.hover) {
        // a pending click wins (the word refuses the hover); a refused slot is not remembered, the next move aims it
        if (slot >= 0 && !sl.ask.Aim(slot, mouse_script::ArmedBy())) return;
        sl.hover = slot;
        if (REXCVAR_GET(wwe2k14_mouse_menus_log) && slot >= 0)
          REXLOG_INFO("[wwe2k14][mouse] slots pointer game ({:.0f}, {:.0f}): slot {}", ux, uy, slot);
      }
      return;
    }
    if (GridUp() && SmartMenu()) {  // the superstar grid: a move onto another cell jumps there
      float ux = 0, uy = 0;
      int col = -1, row = -1;
      if (!ToUi(e.x(), e.y(), ux, uy) || !CellAt(ux, uy, col, row)) col = row = -1;
      Grid& g = G();
      if (col != g.hover_col || row != g.hover_row) {
        // a pending click wins (the word refuses the hover); a refused cell is not remembered, the next move aims it
        if (col >= 0) LapseClick(g.ask, g.widget.load());
        if (col >= 0 && !g.ask.Aim(mouse_ask::RowCol(row, col), mouse_script::ArmedBy())) return;
        g.hover_col = col, g.hover_row = row;
        if (col >= 0) ArmGrid();  // S111 MOUSENATIVE: the press is the grid mixin's (GridStep)
        if (REXCVAR_GET(wwe2k14_mouse_menus_log) && col >= 0)
          REXLOG_INFO("[wwe2k14][mouse] grid pointer game ({:.0f}, {:.0f}): column {} row {}", ux, uy, col, row);
      }
      return;
    }
    if (ArenaUp() && SmartMenu()) {  // the SELECT ARENA tiles: a move onto another tile jumps there
      float ux = 0, uy = 0;
      int row = -1, col = -1;
      if (!ToUi(e.x(), e.y(), ux, uy) || !ArenaTileAt(ux, uy, row, col)) row = col = -1;
      Arena& a = AR();
      if (row != a.hover_row || col != a.hover_col) {
        // a pending click wins (the word refuses the hover); a refused tile is not remembered, the next move aims it
        if (row >= 0) LapseClick(a.ask, a.widget.load());
        if (row >= 0 && !a.ask.Aim(mouse_ask::RowCol(row, col), mouse_script::ArmedBy())) return;
        a.hover_row = row, a.hover_col = col;
        if (row >= 0) ArmArena();  // S111 MOUSENATIVE: the press is the arena grid mixin's (ArenaStep)
        if (REXCVAR_GET(wwe2k14_mouse_menus_log) && row >= 0)
          REXLOG_INFO("[wwe2k14][mouse] arena pointer game ({:.0f}, {:.0f}): row {} column {}", ux, uy, row, col);
      }
      return;
    }
    if (UiListsUp() && SmartMenu()) {  // a UI list (match setup bar, MATCH RULES rows): a move onto another item
      float ux = 0, uy = 0;
      UiHit h;
      // S114 MS_UISLIDER: with the left button held after a click on a gauge's bar the value follows the pointer; a button-up
      // move ends that drag; while a bar's seek runs a hover does not move the row
      if (!left_held_) GaugeDragEnd();
      else if (ToUi(e.x(), e.y(), ux, uy) && GaugeDrag(ux)) return;
      if (GaugeBusy()) return;
      if (!ToUi(e.x(), e.y(), ux, uy) || !UiListHit(ux, uy, h)) h = {};
      UiLists& u = UL();
      if (h.item != u.hover || h.list != u.hover_list) {
        if (h.item >= 0) {
          // a pending click wins while its press step can still spend it; one whose step is gone (mouse_press::Live: done,
          // replaced by another action or expired) lapses here (the SmartMenu's rule). A refused item is not remembered.
          if (const mouse_ask::Keyed p = u.item.Load(); p.act && !mouse_press::Live(SafeRead32(p.key + kListMixinOffset)))
            u.item.ClearIf(p);
          if (!u.item.Aim({h.list, h.item, 0}, mouse_script::ArmedBy())) return;
          ArmList(h.list);
        }
        u.hover = h.item, u.hover_list = h.list;
        if (REXCVAR_GET(wwe2k14_mouse_menus_log) && h.item >= 0)
          REXLOG_INFO("[wwe2k14][mouse] UI list pointer game ({:.0f}, {:.0f}): item {} of {:08X}", ux, uy, h.item,
                      h.list);
      }
      return;
    }
    uint32_t menu = 0;
    const int item = ItemAt(e.x(), e.y(), menu);
    if (item == s.hover_item && menu == s.hover_menu) return;  // only a move onto another item moves the cursor
    if (item >= 0) {
      // S111 MOUSESTATE: a pending click wins over the hover (a click commits at click time) while its press step can
      // still spend it; one whose step is gone (mouse_press::Live: done, replaced by another action or expired) lapses
      // here. A refused item is not remembered: the next move aims it once the click is spent.
      if (!mouse_press::Live(SmartMenu() + kSmMixinOffset)) s.ask.Clear();
      // S111 MOUSEVERBS review: the arm's source (StepHolds) goes in the word it writes, and only a hover that writes carries
      // one: a refused one leaves the pending click's own (S111 ARMSRC2 review / ARMATOMIC)
      if (!s.ask.Aim(item, mouse_script::ArmedBy())) return;
    }
    if (REXCVAR_GET(wwe2k14_mouse_menus_log)) {
      float ux = -1, uy = -1;
      ToUi(e.x(), e.y(), ux, uy);
      REXLOG_INFO("[wwe2k14][mouse] pointer ({}, {}) = game ({:.0f}, {:.0f}): item {} of list {}", e.x(), e.y(), ux, uy,
                  item, menu);
    }
    s.hover_item = item, s.hover_menu = menu;
    if (item >= 0) ArmSmart();
  }
  void OnMouseDown(rex::ui::MouseEvent& e) override {
    // S114 MOUSECORE: the OS left button is held from here to its release (OnMouseUp): a move meanwhile is a drag (a script's
    // click has no release, so it holds nothing)
    if (e.button() == rex::ui::MouseEvent::Button::kLeft) left_held_ = !mouse_script::Scripted();
    touch_tap::OnPointerDown();  // S114 TOUCHMENU: a press that is not a touch's tap ends the tap policy (src\touch_tap.h)
    if (!REXCVAR_GET(wwe2k14_mouse_menus)) return;
    if (PauseHasMouse()) {  // S111 MOUSEPAUSE / MOUSECONFIRM: left = the row's accept, right = its back (mouse_ingame::Back)
      if (e.button() == rex::ui::MouseEvent::Button::kRight) {
        if (!RightButtonBound()) mouse_ingame::Back();
      } else if (e.button() == rex::ui::MouseEvent::Button::kLeft) {
        float ux = -1, uy = -1;
        const bool inside = ToUi(e.x(), e.y(), ux, uy);
        // S114 TOUCHBACK: the legend's B = the menu's back, its A = the accept on the cursor's row (a phone has no right button).
        // S114 BACKBAND: each item's x is where the game drew it (mouse_ingame_legend ItemAt); the y band is LegendClick's.
        static_assert(mouse_ingame_legend::kY0 == kLegendY0 && mouse_ingame_legend::kY1 == kLegendY1);
        if (inside && mouse_ingame_legend::Press(ux, uy)) return;
        mouse_ingame::Click(inside, ux, uy);
      }
      return;
    }
    if (MouseTaken()) return;
    // Right click = B (Jarrod: "the right click emulate a b-press so you can go back and forth"): on every screen
    // outside a match (MouseTaken: CineCam's mouse look uses the right button there). Also where the main-menu system
    // is gone (Create a Superstar, 30 Years of WrestleMania; Jarrod: "so you can back out"); since S111 the screen's back.
    if (e.button() == rex::ui::MouseEvent::Button::kRight) {
      if (RightButtonBound()) return;
      if (mouse_creation::OnRightClick()) return;  // S111 WIRE: the colour square's revert comes before the screen's back
      // S111 RCLICKBACK (Jarrod: "not ... explicitly a B press, but more call what B does in the menus, so 'Back'"): the
      // button the screen's button legend names for back (src\mouse_back.h RightClickButton: its B, else its BACK /
      // CANCEL button, else its EXIT-like way out, else B; the open help popup's legend first).
      uint32_t legend = 0;
      bool popup = false;
      const uint16_t button = mouse_back::RightClickButton([](uint32_t a) { return SafeRead32(a); }, &legend, &popup);
      mouse_back::g_right_click_button = button;  // before the hold below: a poll that sees the hold sees this button
      S().back_until = g_guest_frame.load(std::memory_order_relaxed) + 2;  // seen by the next frame's input poll
      if (REXCVAR_GET(wwe2k14_mouse_menus_log))
        REXLOG_INFO("[wwe2k14][mouse] right click: back = pad {:04X} ({} {}, sequence {})", button,
                    popup ? "help popup" : "legend", legend, SequenceId());
      return;
    }
    if (e.button() != rex::ui::MouseEvent::Button::kLeft) return;
    {  // the button legend's A / B (bottom left), on every screen outside a match
      float ux = 0, uy = 0;
      if (ToUi(e.x(), e.y(), ux, uy) && LegendClick(ux, uy)) return;
    }
    {  // S112 LETTERTAP: the SELECT SUPERSTAR letter strip's LT / RT and letters, before every family (only a strip drawn now, of the panel the mouse
       // drives, while that panel has the input: mouse_letter_strip::At)
      float ux = 0, uy = 0;
      if (ToUi(e.x(), e.y(), ux, uy) && mouse_letter_strip::OnClick(ux, uy)) return;
    }
    {  // S111 WIRE: the creation suite (colour square, CAS tabs, editor pages, Create-an-Arena, story, mixin pages)
      float ux = 0, uy = 0;
      if (ToUi(e.x(), e.y(), ux, uy) && mouse_creation::OnClick(ux, uy)) return;
    }
    if (mouse_cas::Up()) {  // S111 MOUSECAS: a click on a list row of the Create a Superstar editor: move there, then A
      float ux = 0, uy = 0;  // (a click on no row goes on to the handlers below, as before)
      if (ToUi(e.x(), e.y(), ux, uy) && mouse_cas::OnClick(ux, uy)) return;
    }
    if (SlotsUp() && !GridUp() && SmartMenu()) {  // the player slots: step there and pick it (A)
      float ux = 0, uy = 0;
      const int at = ToUi(e.x(), e.y(), ux, uy) ? SlotAt(ux, uy) : -1;
      // S114 SELECT2 (Jarrod's grace): a click on no slot is the A of the slot the mouse's controller sits in (when on screen)
      const int slot = mouse_slot_graph::SlotClickTarget(at, PlayerSlot(mouse_layout::kMaxPanels), SL().live.load());
      if (slot < 0) return;
      Slots& sl = SL();
      sl.hover = slot;
      sl.ask.Click(slot, mouse_script::ArmedBy());
      if (REXCVAR_GET(wwe2k14_mouse_menus_log))
        REXLOG_INFO("[wwe2k14][mouse] slots click: slot {}{}", slot, at < 0 ? " (off the slots: the seated slot's A)" : "");
      return;
    }
    if (GridUp() && SmartMenu()) {  // the superstar grid: jump to the cell and pick it (A)
      float ux = 0, uy = 0;
      int col = -1, row = -1;
      if (!ToUi(e.x(), e.y(), ux, uy) || !CellAt(ux, uy, col, row)) return;
      Grid& g = G();
      g.hover_col = col, g.hover_row = row;
      g.ask.Click(mouse_ask::RowCol(row, col), mouse_script::ArmedBy());
      ArmGrid();
      if (REXCVAR_GET(wwe2k14_mouse_menus_log))
        REXLOG_INFO("[wwe2k14][mouse] grid click: column {} row {}", col, row);
      return;
    }
    if (ArenaHeaderUp() && SmartMenu()) {  // the SELECT ARENA header: LB / RB, a page mark
      float ux = 0, uy = 0;
      if (ToUi(e.x(), e.y(), ux, uy) && ArenaHeaderClick(ux, uy)) return;
    }
    if (ArenaUp() && SmartMenu()) {  // the SELECT ARENA tiles: jump to the tile and pick it (A)
      float ux = 0, uy = 0;
      int row = -1, col = -1;
      if (!ToUi(e.x(), e.y(), ux, uy) || !ArenaTileAt(ux, uy, row, col)) return;
      Arena& a = AR();
      a.hover_row = row, a.hover_col = col;
      a.ask.Click(mouse_ask::RowCol(row, col), mouse_script::ArmedBy());
      ArmArena();
      if (REXCVAR_GET(wwe2k14_mouse_menus_log))
        REXLOG_INFO("[wwe2k14][mouse] arena click: row {} column {}", row, col);
      return;
    }
    if (UiListsUp() && SmartMenu()) {  // a UI list: the item (A, or a value arrow), a page mark, LB / RB
      float ux = 0, uy = 0;
      UiHit h;
      if (!ToUi(e.x(), e.y(), ux, uy) || !UiListHit(ux, uy, h)) return GaugeClick(UiHit{});  // (S114 MS_UISLIDER: drops a drag)
      UiLists& u = UL();
      if (h.direct) {
        GaugeClick(h);  // S114 MS_UISLIDER: any click but a gauge bar's drops the bar's goal and drag
        u.direct.Click({h.nodes, -1, h.direct}, mouse_script::ArmedBy());
      } else if (h.page >= 0) {
        GaugeClick(h);
        u.page_tries = 0, u.page_from = -1, u.page_timeout = 0;
        u.page.Click({h.nodes, h.page, 0}, mouse_script::ArmedBy());
      } else {
        u.hover = h.item, u.hover_list = h.list;
        u.item.Click({h.list, h.item, h.after}, mouse_script::ArmedBy());  // the list, the item, the press and its source: one word
        // S114 MS_UISLIDER: a bar click's goal and drag (any other item click drops both), AFTER the item word: a seek still
        // running on another row then steps the new walk, never the new goal against the old row (which would end it)
        GaugeClick(h);
        ArmList(h.list);
      }
      if (REXCVAR_GET(wwe2k14_mouse_menus_log))
        REXLOG_INFO("[wwe2k14][mouse] UI list click: item {} (then {:04X}), page {}, button {:04X} of {:08X}", h.item,
                    h.after, h.page, h.direct, h.list);
      return;
    }
    uint32_t menu = 0;
    const int item = ItemAt(e.x(), e.y(), menu);
    if (REXCVAR_GET(wwe2k14_mouse_menus_log))
      REXLOG_INFO("[wwe2k14][mouse] click at ({}, {}): item {} of list {}", e.x(), e.y(), item, menu);
    if (item < 0) return;
    State& s = S();
    s.hover_item = item, s.hover_menu = menu;
    s.ask.Click(item, mouse_script::ArmedBy());
    ArmSmart();
  }
  void OnMouseWheel(rex::ui::MouseEvent& e) override {
    if (!REXCVAR_GET(wwe2k14_mouse_menus)) return;
    const int detents = -e.scroll_y() / int(rex::ui::MouseEvent::kScrollPerDetent);  // wheel down = DOWN
    if (PauseHasMouse()) {  // S111 MOUSEPAUSE / MOUSECONFIRM: the pause menu's (or its question's) UP / DOWN
      mouse_ingame::Wheel(detents);
      return;
    }
    if (MouseTaken()) return;
    if (mouse_creation::OnWheel(detents)) return;  // S111 WIRE: the Create-an-Arena list: one native UP / DOWN per notch
    if (ArenaUp() && SmartMenu()) {  // a scrolling arena grid (WRESTLEMANIA ARENAS): one row per notch
      if (detents) {
        LapseClick(AR().ask, AR().widget.load());  // (a stale click would be stepped by this arm)
        AR().wheel.Add(detents, mouse_script::ArmedBy(), -4, 4);
        ArmArena();
      }
      return;
    }
    if (!ListActive(SmartMenu())) return;
    if (REXCVAR_GET(wwe2k14_mouse_menus_log)) REXLOG_INFO("[wwe2k14][mouse] wheel {} ({} detents)", e.scroll_y(), detents);
    if (detents) {
      constexpr int kAny = mouse_ask::CountCell::kNoLimit;  // (the SmartMenu's notches add up unbounded, as before)
      S().wheel.Add(std::clamp(detents, -4, 4), mouse_script::ArmedBy(), -kAny, kAny);
      ArmSmart();
    }
  }
  // S114 MOUSECORE: the left button's release ends a drag (a value bar's).
  void OnMouseUp(rex::ui::MouseEvent& e) override {
    if (e.button() != rex::ui::MouseEvent::Button::kLeft) return;
    left_held_ = false;
    mouse_creation::OnRelease();
    GaugeDragEnd();  // S114 MS_UISLIDER: a gauge bar's drag too (else a later held click the UI list never saw re-aims it)
  }

 private:
  bool left_held_ = false;  // UI thread: the OS left button is down (OnMouseDown .. OnMouseUp)
};

inline Listener& L() {
  static Listener l;
  return l;
}

// S111 MOUSEVERBS (game thread: the script's step): the mouse verbs, delivered into the Listener above on the UI thread, where the
// window's real mouse events arrive (the app's poster: CallInUIThreadDeferred). The event is built as the window builds one (a window
// pixel, the wheel in WHEEL_DELTA units) and marked scripted for this one call (mouse_script::Scope), so MouseHeld lets it through
// while a running script still drops the OS mouse. false = `why`: no listener installed, or a click with no position yet.
// (the poster returns false when the UI loop no longer takes functions: CallInUIThreadDeferred at shutdown)
inline std::function<bool(std::function<void()>)>& UiPoster() {
  static std::function<bool(std::function<void()>)> f;
  return f;
}
inline bool Inject(mouse_script::Verb v, mouse_script::Pointer& pointer, std::string& why) {
  if (!S().window || !UiPoster()) {
    why = "the mouse listener is not installed (no window, or no UI-thread poster)";
    return false;
  }
  if (!pointer.Resolve(v, why)) return false;
  const bool posted = UiPoster()([v] {
    rex::ui::Window* w = S().window;
    if (!w) return;
    // A setting that makes the listener drop the event says so (the line has passed: the settings are read per event).
    if (!REXCVAR_GET(wwe2k14_mouse_menus))
      REXLOG_WARN("[wwe2k14][mouse] a script mouse event is dropped: --wwe2k14_mouse_menus is off");
    else if (MnkHoldsMouse())
      REXLOG_WARN("[wwe2k14][mouse] a script mouse event is dropped: the keyboard-as-pad mapping holds the mouse (mnk_mode + mnk_mouse)");
    const float ww = float(w->GetActualPhysicalWidth()), wh = float(w->GetActualPhysicalHeight());
    if (ww <= 0 || wh <= 0) return;
    int32_t x = 0, y = 0;
    mouse_script::UiToPixel(v.ux, v.uy, ww, wh, PlainPicture(), x, y);
    using Button = rex::ui::MouseEvent::Button;
    mouse_script::Scope scripted;
    Listener& l = L();
    if (v.kind == mouse_script::Kind::kWheel) {
      rex::ui::MouseEvent e(w, Button::kNone, x, y, 0, mouse_script::WheelScrollY(v.notches));
      l.OnMouseWheel(e);
      return;
    }
    if (v.has_xy) {  // the move first, as a real pointer arrives at the spot before it clicks
      rex::ui::MouseEvent m(w, Button::kNone, x, y);
      l.OnMouseMove(m);
    }
    if (v.kind == mouse_script::Kind::kClick) {
      rex::ui::MouseEvent e(w, v.right ? Button::kRight : Button::kLeft, x, y);
      l.OnMouseDown(e);
    }
  });
  // The UI loop no longer takes functions (shutdown): the event is dropped; said once, the script's step goes on.
  static std::atomic<bool> said{false};
  if (!posted && !said.exchange(true))
    REXLOG_WARN("[wwe2k14][mouse] a script mouse event is dropped: the UI thread no longer takes functions (shutting down)");
  return true;
}

// From ReXApp::OnCreateDialogs (UI thread).
inline void Install(rex::ui::Window* window, std::function<bool(std::function<void()>)> ui_post = {}) {
  if (!window) return;
  S().window = window;
  UiPoster() = std::move(ui_post);  // S111 MOUSEVERBS: how the script's mouse verbs reach the UI thread
  window->AddInputListener(&L(), 10);  // below the ImGui overlays (64): they take the mouse first when open
  g_mouse_pad_filter = PadFilter;
  mouse_script::g_inject.store(&Inject);  // S111 MOUSEVERBS: last (after the window and the poster: Inject reads both on the game thread)
  g_text_fetch_observer = OnTextFetch;
  REXLOG_INFO("[wwe2k14][mouse] list menus follow the mouse: {}", REXCVAR_GET(wwe2k14_mouse_menus) ? "on" : "off");
}

}  // namespace wwe2k14::mouse_menu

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
REX_EXTERN(__imp__sub_82856B40);
REX_EXTERN(__imp__sub_8282F550);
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
