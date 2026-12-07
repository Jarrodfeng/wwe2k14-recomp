// wwe2k14 - controller record / scripted replay, screenshots, and scripted quit (test harness).
//
// Record:  --wwe2k14_input_record=<file>  (Session 30: plus "# frame F state NAME = V" lines when a route state
//           changes, for tools/input_scripts/recording_to_route.py) writes every change of controller 1's state as a playable
//          script (`wait_frames` + `set` lines, frames = guest frames from VdSwap), with a comment for
//          each file the game opens, so sync points can be added by hand afterwards.
// Replay:  --wwe2k14_input_script=<file>  drives controller 1 from a script instead of the real pad.
//          When the script ends, the real pad takes over again. Besides the pad state
//          (XamInputGetState), scripted presses also produce key-down/key-up events for
//          XamInputGetKeystrokeEx, which the game's menus and "Press Start" read.
//
// Script commands (one per line, '#' starts a comment, frames are guest frames, ~60 per second):
//   wait_frames N                 do nothing for N frames
//   wait_file TEXT [TIMEOUT] [optional]
//                                 wait until the game opens a file whose path contains TEXT
//                                 (case-insensitive; counts opens since the last input or the last
//                                 wait_file, so a load triggered by the press before it is seen;
//                                 default timeout 1800). With `optional` (after TIMEOUT; Session 10) a timeout
//                                 is logged as a warning and the script goes on; the sync point stays at the
//                                 last file seen, so the next wait_file also counts files opened meanwhile
//   press TARGETS [HOLD] [GAP]    hold for HOLD frames (6), release for GAP frames (12); TARGETS are
//                                 BUTTONS plus LT, RT (full pull) and L_UP/L_DOWN/L_LEFT/L_RIGHT (left stick)
//   press_until_file TARGETS TEXT [TRIES] [INTERVAL] [HOLD]
//                                 press TARGETS (as `press`, held HOLD frames, default 5), then wait up to INTERVAL
//                                 frames (default 90) for a file containing TEXT to open; if none did, press again,
//                                 up to TRIES presses (default 3); then a script failure. For menu presses the game
//                                 sometimes drops (Session 7b: the arena pick when the random pre-selected arena is
//                                 already the target)
//   press_until_state TARGETS NAME COND [TRIES] [INTERVAL] [HOLD] [unreadable]
//                                 (Session 15 extension, E3) as press_until_file, but done when the named state
//                                 (states.toml or an inline 0x chain, as wait_state) meets COND (=, !=, <, <=, >,
//                                 >= VALUE) after the press is released; with 'unreadable', an unreadable state
//                                 counts as met too. Not met within INTERVAL frames (default 30): press again, up to
//                                 TRIES (default 10); then a script failure. For "the game accepted the press" signals
//                                 that come much sooner than a file open (an entrance skip: the step word resets).
//                                 Session 30: with 'if_needed' (after the numbers, like 'unreadable') nothing is
//                                 pressed when the state already meets COND (e.g. a menu cursor the game remembers)
//   press_until_text TARGETS TRIES INTERVAL HOLD TEXT...
//                                 (Session 77, the tester check's fresh-save boot) as press_until_state, but done when
//                                 a string containing TEXT (any case, may hold spaces; the numbers come first) is on
//                                 screen after the press is released: the next screen's own text as the "press
//                                 accepted" signal, where no state is mapped (the storage notices and save prompts).
//                                 Session 98: `press_until_text T N I H optional TEXT` warns and goes on instead of
//                                 failing when TEXT never shows
//   label NAME / jump_if_preview_not ID NAME  (lane 303) the one branch: jump forward to `label NAME` when the last SetSong id is not ID
//   press_until_preview TARGETS WHAT TRIES INTERVAL HOLD [tab=KEY] [optional] [if_needed]
//                                 (lane 303) navigate the Create-an-Entrance MUSIC list by the editor's SetSong calls (src/music_preview_seen.h):
//                                 press TARGETS until the last SetSong id is WHAT (a music id, `custom` = a new song 6001..6999, 9998 USER
//                                 PLAYLIST, 9999 NONE, `any` = any SetSong). A press that changed the row but not to WHAT is followed by the next at once; no SetSong
//                                 within INTERVAL frames = wait and press again. tab=KEY presses KEY (e.g. RB) when no SetSong has come at all in
//                                 this step (the music pane is not the active one). TRIES up to 400
//                                 step=N: MOVE pressed N times per row (a coarse walk; a clamp at the list's ends or a wrap just lands the next row elsewhere)
//                                 exit=KEY [dwell=N]: X starts a FULL-ENTRANCE preview that covers the menu (Jarrod, run 7211); after every row that is not the
//                                 wanted one, dwell N frames (30), press KEY (START) and wait 75 frames for the menu; the WANTED row's preview is left running
//                                 keys=A,B,C (walk mode): TARGETS is only the MOVE; each row is MOVE, a short settle, then a PREVIEW button press, and the SetSong
//                                 that makes is the position oracle (run 7208: a cursor move alone calls no SetSong). The candidates are tried in turn until one
//                                 produces a SetSong; that one is kept for the rest of the script; tab=KEY is pressed after a full cycle without any answer
//   set BUTTONS LT RT LX LY RX RY set the full pad state until the next set/press (what recordings use);
//                                 settings are changed with `cvar`, not `set`
//   screenshot LABEL              save the current guest output to captures/NNN_LABEL.webp (S111; .png / .bmp with --wwe2k14_screenshot_format). S111 SHOTORDER:
//                                 the step ends its frame: the picture is the guest frame the step ran at (owner mode: the tick the guest posts next), so every line above the shot is in it and every
//                                 line below it is not; the next step runs exactly one frame later and a `wait_frames N` right after it counts from the shot's frame
//   shot SUBJECT N [LABEL]        (S108 SHOT) a screenshot of this frame AND the scene record the host draws for it (the host state a one-frame record lacks goes with it: body scales,
//                                 liquid maps, created-superstar bytes), saved to captures/NNN_pPID/LABEL.rsc for the offline rig (frame_rig --subject SUBJECT:N). SUBJECT =
//                                 face | wrestler | stage | prop, N = slot / stage slot / prop id; LABEL defaults to SUBJECT_N. Stream-free build only (no scene host: the step fails)
//   record LABEL                  (S108 SHOT) the record only, no screenshot. S111 SHOTORDER: the record of the guest frame the step ran at; the step ends its frame, as `screenshot`
//   screenshot_every N LABEL [dup] (Session 10) from now on, a screenshot every N frames in the background while
//                                 the script runs, captures/NNN_LABEL_01.webp, _02, ...; `screenshot_every 0` stops
//                                 it. Runs alongside the other steps (e.g. a long wait_state for a match's end).
//                                 S111 SHOTDIET: a shot whose picture is the same GUEST frame as the last periodic shot is skipped (logged;
//                                 the file numbers then skip: _01, _03), so every file is a distinct guest frame; `dup` writes them all
//   screenshot_on_cut [N] PREFIX  (S111 SHOTDIET) from now on, only around camera cuts: the frame BEFORE each cut, the cut's own frame and the
//                                 frame N distinct frames later (N default 3, 0 = none), as captures/NNN_PREFIX_cutCC_before / _at / _plusN.webp;
//                                 one log line per cut with the guest frame. Needs the scene host (stream-free build; the stream build fails the step). `screenshot_on_cut off` stops
//   clip_start NAME [FPS] [SCALE] / clip_stop [NAME]
//                                 record the guest output (internal resolution) to
//                                 <--wwe2k14_clip_dir>/NNN_clip_NAME.mp4 (NNN = run log number; FPS default 60,
//                                 SCALE 1/0.5/0.333/0.25, checked at load; one clip_start per NAME); ignored
//                                 (logged) while that setting is empty; any script end stops the clip and a quit
//                                 (also on_fail quit) waits for clips to finish (src/clip_capture.h)
//   log TEXT                      write TEXT to the log
//   renderdoc_capture [TEMPLATE]  (Session 76) RenderDoc captures the next frame (run with RenderDoc on the PATH and
//                                 ENABLE_VULKAN_RENDERDOC_CAPTURE=1; captures land in %TEMP%\RenderDoc, or at
//                                 TEMPLATE_frameN.rdc when given: Session 98, one file per capture)
//   mark ID [TEXT]                log a numbered marker (ID decimal) and record timeline event "mark"
//                                 (a = ID, b = guest frame) so analysis tools can cut runs at it
//   cvar NAME VALUE               set a ReXGlue/app setting now (rex::cvar::SetFlagByName), e.g. to toggle a
//                                 change in-run for an A/B. VALUE is the rest of the line ("" = empty string).
//                                 Logged, and on success recorded as timeline event "cvar" (a = FNV-1a 32 of
//                                 NAME, b = VALUE as a number: true/false -> 1/0, decimal or 0x-hex integers,
//                                 anything else 0xFFFFFFFF; c = guest frame). An unknown setting or a rejected
//                                 value is a script failure (on_fail)
//   fail_if_file TEXT             arm a forbidden file: if the game opens a file whose path contains TEXT
//                                 (case-insensitive) while it's armed, the script fails (on_fail). Up to 8
//                                 armed at once; they stay armed until clear_fail_if or the script ends
//   clear_fail_if [TEXT]          disarm that pattern, or all of them
//   repeat N                      run the lines up to the matching end_repeat N times (expanded at load,
//   ...                           each pass logs "repeat i/N"; no nesting). E.g. an in-run A/B:
//   end_repeat                    repeat 20 / cvar X true / wait_frames 120 / cvar X false / wait_frames 120 /
//                                 end_repeat
//   log_text [N]                  Session 30: log the text on screen now (the strings the game fetched through its
//                                 text manager: src/screen_text.h), and with N the N newest distinct strings
//   wait_text TEXT [TIMEOUT] [optional]
//                                 wait (default 1800 frames) until a string containing TEXT (any case) is on screen;
//                                 then as wait_state (failure screenshot text_fail_l<line>, or `optional`). TEXT may
//                                 hold spaces ("ONE ON ONE"); quote it when it ends in a number
//   assert_text TEXT              fail now (screenshot) unless a string containing TEXT is on screen
//   plugin load [PATH] | reload [PATH] | unload
//                                 Session 30 (coverage build only): hot-reload probe plugins (src/probe_plugin.h,
//                                 probes/probe_api.h; default PATH = wwe2k14_probes.dll beside the exe)
//   dump_struct NAME [ADDR]       Session 30: log every field of a known object (tools/input_scripts/structs.toml:
//                                 SmartMenu, MessageManager, SequenceManager, LogoEditor, ...) at its base chain, or
//                                 at ADDR (hex); checked reads (src/structs.h)
//   answer_box ID BUTTON [NOTE]   S111 BOOTPROMPT: a standing answer (src/box_answer_core.h): whenever the game's message box (states msgbox 2 =
//                                 waiting, msgbox_text = its text id) waits with text id ID, press BUTTON (a ParseButtons name) once the pad is idle,
//                                 and log "boot: box ID answered BUTTON (NOTE)"; a box not in the table is logged once and left alone. Takes no
//                                 frame, moves no wait_file / event mark (the answer is not a script press). The table: nav/boot_boxes.txt.
//                                 A YES / NO box (msgbox_kind 2 / 3) is pressed only with A or B alone and only while msgbox_button is on NO;
//                                 a list box (4 / 5) never: refused with one warning (box_answer::RefuseWhy; a YES can delete save data).
//   mouse_move X Y                S111 MOUSEVERBS (src/mouse_script_core.h): the pointer to (X, Y) in the game's 1280 x 720 screen (the space of the
//                                 menus' boxes), delivered as a real mouse move into src/mouse_menu.h's listener on the UI thread
//   mouse_click left|right [X Y]  a click there (with X Y the pointer moves first; without, at the last point: an earlier mouse verb must have one)
//   mouse_wheel N                 N notches, + = DOWN, - = UP (1..50). All three take no frame and set no sync mark: follow with wait_frames /
//                                 wait_state. While a script runs the listener drops the OS mouse (a stray real mouse must not disturb the
//                                 route); only these scripted events pass. A failed delivery (no listener, no position) FAILS the line;
//                                 with --wwe2k14_mouse_menus off or the mnk mouse mapping on the event is dropped with a [mouse] warning.
//   include FILE                  Session 30: the lines of FILE in place (expanded at load). FILE is looked up beside
//                                 this script, then in tools/input_scripts/nav/ and tools/input_scripts/ (walking up
//                                 from the script; ".txt" may be left out), so `include boot_to_menu` takes the
//                                 navigation snippet nav/boot_to_menu.txt. Up to 8 levels deep, no loops; a repeat
//                                 can't start in one file and end in another. Its steps run under the include line's
//                                 number; messages add their own file and line: "line 5 (boot_to_menu.txt)".
//   watch_zero 0xADDRESS          hardware-watch a guest word; log every write that zeroes it
//                                 (src/guest_watch.h; up to 4 words)
//   watch ADDR [LEN] [any|change|VALUE] / unwatch [ADDR]
//                                 hardware-watch guest bytes (LEN 1/2/4/8, default 4): log each write (rate-limited)
//                                 with the guest frame, writing function and call stacks (src/guest_watch.h)
//   snap ADDR:LEN [NAME] / unsnap [NAME]
//                                 record guest bytes at every VdSwap to out/harness/watch/<run>/ (src/guest_watch.h;
//                                 report: tools/watch/snap_report.py)
//   wait_state NAME VALUE [TIMEOUT] [HOLD] [optional]
//                                 wait until guest state NAME compares true with VALUE on HOLD consecutive frames
//                                 (default 2: reads aren't synchronised with the guest), up to TIMEOUT frames
//                                 (default 1800); then a script failure (on_fail) with a screenshot, or with
//                                 `optional` (after TIMEOUT and HOLD; Session 10) a warning, and the script goes on
//                                 captures/NNN_state_fail_l<line>.png. NAME is an entry of states.toml (next to
//                                 the script, else tools/input_scripts/states.toml above it; format:
//                                 src/game_state.h) or an inline chain 0xADDR[>OFF...]. VALUE: N, !=N (or !N),
//                                 >N, <N, >=N, <=N; N decimal (may be negative) or 0x hex. An unreadable state
//                                 (null pointer) never matches. Doesn't move wait_file's sync point. Takes HOLD-1
//                                 frames even when the value is already there (HOLD 1: no frames), so later
//                                 inputs move by that much. Logs the first value, every change in whether it
//                                 matches, and other value changes at most every 30 frames
//   wait_event render WHAT [TIMEOUT] [optional]   (lane 147) wait until the renderer posted WHAT (roster_ready: the wrestler roster is
//                                 built; roster_failed), up to TIMEOUT frames (default 1800), then a script failure (on_fail), or with
//                                 'optional' a warning; roster_ready also fails at once when the roster build failed. src/render_signal.h;
//                                 background_ended (S109 FF): the test background (--wwe2k14_test_background_at, src/android_lifecycle.h) is over and the app is back in front;
//                                 the event bus (when on) also logs it as kind render
//   wait_event KIND [WORD] [KEY=VALUE ...] [TIMEOUT] [until KIND [WORD] [KEY=VALUE ...]] [optional]   (S110 BUSWAIT) wait until the event bus (src/event_bus.h: its kinds and fields
//                                 are the table at its top) emits an event of KIND whose fields all hold: KEY=V, KEY!=V, KEY>=N, <=, >, < (numbers
//                                 compare as numbers; words without case, '_' = a space: finish_name=last_one_left; an absent field never matches).
//                                 A match "what" may be the kind (`wait_event finish` = `wait_event match what=finish`); one bare WORD after match /
//                                 break is what=WORD, after replay state=WORD. Counts the events after the mark: the last input (press / set), the
//                                 last matched wait_event, a live batch's start; so an event that fired between two frames or during a press is
//                                 seen, and none is matched twice (src/event_wait_core.h). TIMEOUT (default 1800) and optional as wait_state
//                                 (failure screenshot event_fail_l<line>). A script with a bus wait turns the bus on for the run: no
//                                 --wwe2k14_events needed. e.g. wait_event finish finish_name=pinfall 20000 / wait_event entrance slot=1 step=5
//                                 S110 SCENESRC: `until KIND ...` ENDS the wait at the first event after the mark that matches it and not the
//                                 wait's own fields (an event matching both is the match): the step FAILS (optional: a warning) with the ending
//                                 event's fields (`ended by match what=finish ...: "finish_name": "submission", ...`); the mark stays where it
//                                 was. e.g. wait_event finish finish_name=pinfall 72000 until finish / wait_event pin 72000 until finish
//   log_event KIND [WORD]         (S110 BUSWAIT) log the newest bus event of KIND, or of KIND's what / state = WORD (`log_event finish`,
//                                 `log_event replay start`), however old. A wait_event whose unread events the record (the newest 512) dropped
//                                 FAILS (optional: a warning): the event may have been among them, so it is never reported as "not seen".
//   bleed SLOT LEVEL              (S105 T1, DEV builds only) the situation director verb: the blood option on, then wrestler SLOT bleeds at LEVEL 1-3 (like passive / momentum / stock, queued and
//                                 retried until the bell and the blood pool exist; src/situation_director.h)
//   assert_state NAME VALUE       check NAME against VALUE now (one read, no frames); a mismatch or an unreadable
//                                 state is a script failure (on_fail) with the same screenshot as wait_state
//   log_state NAME                log NAME's current value (never fails)
//   on_fail quit|continue         what a failure (wait_file / wait_state timeout, forbidden file, cvar error,
//                                 assert_state mismatch, watch/snap refused at run time) does: quit the game (default; after a failure screenshot
//                                 the quit waits until it is written), or end the script and leave the game
//                                 running (--wwe2k14_input_fail_quit=true, set by run_list: a failure always quits, except in a
//                                 --wwe2k14_live session)
//   quit                        close the game like Alt+F4
//   scan_start [1|2|4] / scan_eq V / scan_ne V / scan_gt V / scan_lt V / scan_changed / scan_unchanged /
//   scan_inc [N] / scan_dec [N] / scan_show [N] / scan_end
//                                 (Session 29, src/mem_scan.h) Cheat-Engine-style memory scanner: narrow the writable
//                                 guest memory down to the variable that behaves as expected; runs on this thread
//   check TEXT                    (Session 29, src/check_prompt.h) show TEXT on screen and wait for Jarrod's answer key
//                                 (F1 pass, F2 fail, F5 skip; --wwe2k14_check_timeout_s, default 300 s wall clock);
//                                 logs "[wwe2k14][check] PASS|FAIL|SKIP|TIMEOUT line N ...: TEXT" and goes on
// BUTTONS: names joined with '+' (A+B), or a hex mask, or 'none'. Names: A B X Y START BACK LB RB LS RS
// UP DOWN LEFT RIGHT GUIDE.
//
// Session 29: live batches (src/live_control.h, --wwe2k14_live=NAME): the same commands arrive over a named pipe while
// the game runs; each batch runs as its own little script once no other script runs (StartLive), with on_fail
// continue unless the batch says otherwise. A clip or screenshot_every ends with its batch.

#pragma once

#include "thread_name.h"  // S102 H1
#include "box_answer_core.h"  // S111 BOOTPROMPT: answer_box (the standing answers to the game's message boxes)
#include "mouse_script_core.h"  // S111 MOUSEVERBS: mouse_move / mouse_click / mouse_wheel (parse, pointer, the injector pointer)
#include "shown_frame.h"  // S103 lane SHOT: CaptureShownFrame
#include "shot_order_core.h"  // S111 SHOTORDER
#include "pending_work.h"  // Session 100: the new renderer's named pictures in flight
#include "music_picker_ui.h"  // lane 292: PickerIsOpen (the keystroke gate below), light: no ImGui / SDK types
#include "music_preview_seen.h"  // lane 303: press_until_preview (two atomics, no includes)
#include "ab_flip_anchor.h"  // S102 M7: the frame each route mark fired at (an atomic array, no includes)
#include <rex/cvar.h>
#include <rex/det.h>
#include <rex/hook.h>
#include <rex/input/input.h>
#include <rex/logging.h>
#include <rex/perf/timeline.h>
#include <rex/runtime.h>
#include <rex/system/interfaces/graphics.h>
#include <rex/system/kernel_state.h>
#include <rex/system/xtypes.h>
#include <rex/ui/presenter.h>

#include <algorithm>
#include <atomic>
#include <cctype>
#include <charconv>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <functional>
#include <memory>
#include <mutex>
#include <sstream>
#include <string>
#include <string_view>
#include <thread>
#include <tuple>
#include <vector>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include "platform/compat.h"  // <windows.h> on Windows (Session 63)
#if defined(_WIN32)  // Session 63 (Android port): Windows / x86 only
#include <wincodec.h>
#include <renderdoc/renderdoc_app.h>  // Session 76: renderdoc_capture
#endif
#if defined(_WIN32)  // Session 63 (Android port): Windows libraries
#pragma comment(lib, "windowscodecs.lib")
#pragma comment(lib, "ole32.lib")
#endif
#endif

#include "guest_frame.h"  // S115 GUESTFRAME: the frame clock, the per-frame counters, NoteScene (were frame_stats.h)
#include "run_log.h"      // S115 GUESTFRAME: CurrentLogNumber, RunCaptureDir (likewise)
#include "renderer_adapter/rdr_switches_cvar.h"  // S115 HUBSPLIT: rdr_sw::NoteWriteCvar (a route's cvar step; it came through frame_stats.h before)
#include "guest_watch.h"
#include "game_state.h"
#include "render_signal.h"  // lane 147: wait_event render
#include "event_wait_core.h"  // S110 BUSWAIT: wait_event KIND ... / log_event (the bus's record; src/event_bus.h fills it)
#include "screen_text.h"  // Session 30: log_text / wait_text / assert_text
#include "structs.h"      // Session 30: dump_struct  // Session 8 task 9a: wait_state / assert_state / log_state
#include "coverage.h"  // Session 8 task 6: no-op macros unless built with the coverage preset
#include "flight_recorder.h"  // Session 8 task 11: script steps into the flight recorder (default off)
#include "clip_capture.h"  // Session 8 phase 2 task t1: clip_start / clip_stop (--wwe2k14_clip_dir, default off)
#include "replay.h"  // Session 16 item 1: --wwe2k14_replay_mode / _record / _play (default off)
#include "check_prompt.h"  // Session 29: `check TEXT` (on-screen question, F1 / F2 / F5)
#include "mem_scan.h"      // Session 29: scan_* (live memory scanner)
#include "menu_goto_core.h"  // S110 GOTO: `page N [back]` (the request port; the game side is src/menu_goto.h)
#include "wm30_script_core.h"  // S110 FIRELINE: `wm30_fire ...` / `wm30_step ...` (the ports; the game side is src/wm30_fire.h / src/wm30_step.h)
#include "menu_home.h"       // S110 HOMESTEP: `home` (B to the settled main menu; rules in src/menu_home_core.h)
#include "situation_director_core.h"  // S101 lane 161: passive / momentum / stock / passive_cpu script lines (pure; the game side is src/situation_director.h)
#include "dev_build.h"  // S105 T1 F6: IsDevBuild (bleed is refused at parse time in a player build)
#include "diag.h"          // Session 95: diag_stage / diag_scene / diag_ab / diag_restore (the diagnostic run)
#include "case/case_script_hook.h"  // S101: a route's quit takes the black box (filled by bookmark.h)
#include "renderer/overlay.h"  // S103 GT round 3: rdr::GpuWindowMark (the route windows of the per-role GPU block)
#include "script_fail_policy.h"  // S106 0a
#include "webp_shot.h"           // S111 SHOTDIET: the lossless WebP screenshot writer
#include "cut_shot.h"            // S111 SHOTDIET: screenshot_on_cut (the trigger's state machine + the host's picture sink)

namespace rex::kernel::xam {
// ReXGlue's implementations (exported by rexruntime.dll, not declared in public headers).
uint32_t XamInputGetState_entry(uint32_t user_index, uint32_t flags,
                                ppc_ptr_t<rex::input::X_INPUT_STATE> input_state);
uint32_t XamInputGetCapabilities_entry(uint32_t user_index, uint32_t flags,
                                       ppc_ptr_t<rex::input::X_INPUT_CAPABILITIES> caps);
uint32_t XamInputGetKeystrokeEx_entry(mapped_u32 user_index_ptr, uint32_t flags,
                                      ppc_ptr_t<rex::input::X_INPUT_KEYSTROKE> keystroke);
}  // namespace rex::kernel::xam

REXCVAR_DECLARE(std::string, wwe2k14_screenshot_format);
REXCVAR_DECLARE(bool, wwe2k14_input_record_scripted);
REXCVAR_DECLARE(std::string, wwe2k14_input_record);
REXCVAR_DECLARE(std::string, wwe2k14_input_result);
REXCVAR_DECLARE(std::string, wwe2k14_input_script);
REXCVAR_DECLARE(bool, wwe2k14_input_fail_quit);
REXCVAR_DECLARE(std::string, wwe2k14_live);  // S106 0aF: live_control.h; a live session ignores the force switch above

namespace wwe2k14 {

// XAM result codes (Win32 error values): success and ERROR_DEVICE_NOT_CONNECTED.
constexpr uint32_t kXamSuccess = 0;
constexpr uint32_t kXamDeviceNotConnected = 0x48F;
constexpr uint32_t kXamEmpty = 0x10D2;  // ERROR_EMPTY: no keystroke pending

// Set by the app: closes the window the same way as Alt+F4.
inline std::function<void()> g_request_quit;

struct PadState {
  uint16_t buttons = 0;
  uint8_t lt = 0, rt = 0;
  int16_t lx = 0, ly = 0, rx = 0, ry = 0;
  bool operator==(const PadState&) const = default;
};

// Screenshots whose worker thread hasn't finished yet (a failure that quits waits for them: the close path
// hard-exits the process, which would cut a BMP write short).
inline std::atomic<int> g_screenshots_in_flight{0};

// Saves the guest output as a PNG (or a 24-bit BMP) on a worker thread (the capture waits on its own GPU copy).
// Session 16 (src/matte.h): called on the game thread at every screenshot before the capture starts (null = nothing).
inline void (*g_screenshot_hook)(const std::string& label) = nullptr;

// Session 82 (P2): a replay's same-frame shot came out in a few fixed versions (runs 016-027 of sdk_0bb3da55f: every
// hashed guest region equal). The cause: this file's worker thread took the presenter's LATEST guest output when it got
// to run, and the guest (fast-forwarded, det_frames) goes on at once: swap N's image replaced swap N-1's within
// microseconds to milliseconds of the thread starting (the thread-start delay depends on the load = the versions). In
// replay mode the capture is now made right here on the guest thread, where det_frames has settled the command
// processor (the last swap, N-1, is complete and swap N is not issued yet), so the shot is always the output of the
// previous guest frame; the worker thread only encodes and writes. The same switch makes a replay wait for pipelines
// (async_shader_compilation off: replay.h) so a frame is not held back - and its predecessor shown - while a pipeline
// is made. Default off; replay mode turns it on (each only if left at default); the setting is in replay.h.

// PNG through Windows Imaging Component (part of Windows: no extra library). RawImage is R8 G8 B8 X8 -> 24-bit BGR;
// with `alpha` (Session 18: title reveal thumbnails) R8 G8 B8 A8 -> 32-bit BGRA. Session 58: `container` =
// GUID_ContainerFormatJpeg for the scene snapshots (src/session_log.h).
#if !defined(_WIN32)
// Session 63 (Android port): no WIC; screenshots there come from `adb shell screencap` until phase 6 writes PNGs.
inline bool SavePngWic(const std::filesystem::path& path, const rex::ui::RawImage& image, bool = false,
                       const GUID& container = GUID_ContainerFormatPng) {
  // Session 95: through the vendored stb_image_write (src/diag_jpeg.h); before, no picture file was ever written here.
  // Only for the diagnostic run (review F12): normal phone play would JPEG-encode 60 snapshots a run into a folder nobody reads.
  if (!diag::On()) return false;
  return diag::WritePicture(path, image.data.data(), image.width, image.height, image.stride,
                            !(container == GUID_ContainerFormatJpeg), 85);
}
#else
inline bool SavePngWic(const std::filesystem::path& path, const rex::ui::RawImage& image, bool alpha = false,
                       const GUID& container = GUID_ContainerFormatPng) {
  const HRESULT co = CoInitializeEx(nullptr, COINIT_MULTITHREADED);  // this worker thread
  bool ok = false;
  IWICImagingFactory* factory = nullptr;
  IWICStream* stream = nullptr;
  IWICBitmapEncoder* encoder = nullptr;
  IWICBitmapFrameEncode* frame = nullptr;
  IPropertyBag2* props = nullptr;
  do {
    if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&factory))))
      break;
    if (FAILED(factory->CreateStream(&stream)) ||
        FAILED(stream->InitializeFromFilename(path.wstring().c_str(), GENERIC_WRITE)))
      break;
    if (FAILED(factory->CreateEncoder(container, nullptr, &encoder)) ||
        FAILED(encoder->Initialize(stream, WICBitmapEncoderNoCache)))
      break;
    if (FAILED(encoder->CreateNewFrame(&frame, &props)) || FAILED(frame->Initialize(props))) break;
    if (FAILED(frame->SetSize(image.width, image.height))) break;
    const WICPixelFormatGUID want = alpha ? GUID_WICPixelFormat32bppBGRA : GUID_WICPixelFormat24bppBGR;
    WICPixelFormatGUID fmt = want;
    if (FAILED(frame->SetPixelFormat(&fmt)) || fmt != want) break;
    const uint32_t bpp = alpha ? 4 : 3, row = image.width * bpp;
    std::vector<uint8_t> buf(size_t(row) * image.height);
    for (uint32_t y = 0; y < image.height; ++y) {
      const uint8_t* src = image.data.data() + size_t(y) * image.stride;
      uint8_t* dst = buf.data() + size_t(y) * row;
      for (uint32_t x = 0; x < image.width; ++x) {
        dst[x * bpp + 0] = src[x * 4 + 2], dst[x * bpp + 1] = src[x * 4 + 1], dst[x * bpp + 2] = src[x * 4 + 0];
        if (alpha) dst[x * 4 + 3] = src[x * 4 + 3];
      }
    }
    if (FAILED(frame->WritePixels(image.height, row, UINT(buf.size()), buf.data()))) break;
    ok = SUCCEEDED(frame->Commit()) && SUCCEEDED(encoder->Commit());
  } while (false);
  if (props) props->Release();
  if (frame) frame->Release();
  if (encoder) encoder->Release();
  if (stream) stream->Release();
  if (factory) factory->Release();
  if (SUCCEEDED(co)) CoUninitialize();
  return ok;
}
#endif  // _WIN32

// S111 SHOTDIET: the file write of one picture, shared by `screenshot` / `screenshot_every` (SaveScreenshot) and `screenshot_on_cut` (cut_shot.h's driver); runs on a worker thread. The format is
// --wwe2k14_screenshot_format: webp (default: LOSSLESS, src/webp_shot.h, the same pixels as the PNG at about half the size), png (lossless, WIC / stb) or bmp. Each is written to NAME.ext.part and renamed
// when complete, so a file with its final name is always whole. An unknown value is webp. A WebP write that fails falls back to PNG (logged), so a shot is never lost to the encoder.
inline void WriteScreenshotFile(const std::string& label, const rex::ui::RawImage& image, const std::string& shown_note) {
#if defined(_WIN32)
  constexpr bool kPhone = false;
#else
  constexpr bool kPhone = true;
#endif
  if (!shot_policy::MayWrite(kPhone, diag::On())) {   // S111 SHOTDIET review N1 (src/shot_policy.h): the phone writes screenshots only with diagnostics on, as before S111
    REXLOG_INFO("[wwe2k14][input] screenshot '{}' not written: the phone writes screenshots only with diagnostics on (--wwe2k14_diag)", label);
    return;
  }
  const auto dir = std::filesystem::current_path() / "captures";
  std::error_code ec;
  std::filesystem::create_directories(dir, ec);
  char prefix[16];
  std::snprintf(prefix, sizeof(prefix), "%03d_", std::max(CurrentLogNumber(), 0));
  const std::string format = REXCVAR_GET(wwe2k14_screenshot_format);
  if (format != "bmp") {
    if (format != "png") {
      const auto path = dir / (prefix + label + ".webp");
      auto part = path;
      part += ".part";
      if (webp_shot::SaveLosslessRgbx(part.string(), image.data.data(), image.width, image.height, image.stride) && (std::filesystem::rename(part, path, ec), !ec)) {
        REXLOG_INFO("[wwe2k14][input] screenshot saved: {} ({}x{}){}", path.string(), image.width, image.height, shown_note);
        return;
      }
      REXLOG_WARN("[wwe2k14][input] screenshot '{}': WebP write failed ({}); writing a PNG instead", label, ec ? ec.message() : "libwebp");
      std::filesystem::remove(part, ec);
    }
    const auto path = dir / (prefix + label + ".png");
    auto part = path;
    part += ".part";
    if (SavePngWic(part, image) && (std::filesystem::rename(part, path, ec), !ec)) {
      REXLOG_INFO("[wwe2k14][input] screenshot saved: {} ({}x{}){}", path.string(), image.width, image.height, shown_note);
    } else {
      REXLOG_WARN("[wwe2k14][input] screenshot '{}': PNG write failed ({})", label, ec ? ec.message() : "WIC");
    }
    return;
  }
  const auto path = dir / (prefix + label + ".bmp");
  std::ofstream out(path, std::ios::binary);
  const uint32_t row = (image.width * 3 + 3) & ~3u, size = 54 + row * image.height;
  auto put32 = [&](uint32_t v) { out.write(reinterpret_cast<const char*>(&v), 4); };
  auto put16 = [&](uint16_t v) { out.write(reinterpret_cast<const char*>(&v), 2); };
  out.write("BM", 2);
  put32(size), put32(0), put32(54), put32(40), put32(image.width), put32(image.height);
  put16(1), put16(24), put32(0), put32(row * image.height), put32(2835), put32(2835), put32(0), put32(0);
  std::vector<char> line(row, 0);
  for (uint32_t y = image.height; y-- > 0;) {  // BMP rows go bottom-up; RawImage is R8 G8 B8 X8
    const uint8_t* src = image.data.data() + size_t(y) * image.stride;
    for (uint32_t x = 0; x < image.width; ++x) {
      line[x * 3 + 0] = char(src[x * 4 + 2]);
      line[x * 3 + 1] = char(src[x * 4 + 1]);
      line[x * 3 + 2] = char(src[x * 4 + 0]);
    }
    out.write(line.data(), row);
  }
  REXLOG_INFO("[wwe2k14][input] screenshot saved: {} ({}x{}){}", path.string(), image.width, image.height, shown_note);
}

// S111 SHOTDIET: the guest frame of the last picture a REPEAT-SKIPPING shot (screenshot_every without `dup`) wrote; a shot whose picture is that same guest frame is not written (the host presents a guest frame
// more than once when it runs ahead of the display; today's 1,019 shots held 252 distinct ones). Unknown frames (not owner mode) are never skipped. Reset by `screenshot_every` (each run starts clean).
inline std::atomic<uint64_t> g_last_written_guest_frame{~0ull};

// S111 SHOTDIET review N2 (src/shot_policy.h): a PERIODIC shot or a cut picture asked while kMaxWrites writes are in flight is dropped. The first drop is said at once; the run's total when the script
// ends (InputScript, script end). A NAMED shot never drops: SaveScreenshot holds its caller (the script step) until a slot frees.
inline void NoteShotDropped(const std::string& label) {
  if (shot_policy::g_write_gate.dropped.load(std::memory_order_relaxed) == 1)
    REXLOG_WARN("[shot] 1 screenshot(s) dropped: {} writes in flight (the first: '{}'; the total is said when the script ends)", shot_policy::kMaxWrites, label);
}

// `periodic` = a `screenshot_every` shot (may drop at the write cap); every other caller is a NAMED shot (`screenshot`, `shot`, retry / fail pictures, bookmarks): it holds, never drops.
// S111 SHOTORDER (src/shot_order_core.h): the request is armed HERE, on the calling thread, naming its tick (shot_order::WantNow: a script step's own guest frame, any other caller the last tick posted); the worker takes it.
inline void SaveScreenshot(const std::string& label, bool skip_repeat = false, bool periodic = false) {
  // S111 SHOTDIET review N2 (src/shot_policy.h): at most 2 writes in flight (the slot is left by the worker's InFlight)
  if (periodic) {
    if (!shot_policy::g_write_gate.TryEnter()) return NoteShotDropped(label);
  } else if (!shot_policy::g_write_gate.TakeSlot()) {
    REXLOG_INFO("[wwe2k14][input] screenshot '{}' waits for a write slot ({} writes in flight; a named shot is never dropped)", label, shot_policy::kMaxWrites);
    g_frame_time_ignore_next.store(true, std::memory_order_relaxed);   // the hold is not a hitch (bookmark.h)
    const shot_policy::WriteGate::Entered e = shot_policy::g_write_gate.EnterWait(std::chrono::milliseconds(shot_policy::kNamedWaitMs));
    if (e == shot_policy::WriteGate::Entered::Dropped) return NoteShotDropped(label);   // (plant 3 only)
    if (e == shot_policy::WriteGate::Entered::Forced && shot_policy::g_write_gate.forced.load(std::memory_order_relaxed) == 1)
      REXLOG_WARN("[shot] screenshot '{}' written past the cap: no write slot freed in {} s (said once per run)", label, shot_policy::kNamedWaitMs / 1000);
  }
  if (g_screenshot_hook) g_screenshot_hook(label);
  g_screenshots_in_flight.fetch_add(1);
  // Session 82: the capture on this (guest) thread in replay mode, see wwe2k14_replay_exact_shots.
  auto early = std::make_shared<rex::ui::RawImage>();
  bool early_ok = false, early_taken = false;
  // S103 SHOT (review F2): the exact capture on the guest thread is the SDK presenter's guest frame, so this early path is for non-owner runs only. In owner mode the
  // shot is already the step's own guest frame (S111 SHOTORDER: shot_order::WantNow, the host serves that tick), so owner mode needs no warning here.
  if (REXCVAR_GET(wwe2k14_replay_exact_shots) && rex::det::Enabled() && !REXCVAR_GET(wwe2k14_rdr_owner)) {
    early_taken = true;
    early_ok = wwe2k14::CaptureShownFrame(*early);   // lane SHOT: owner mode takes our renderer's last presented picture
  }
  // S111 SHOTORDER: owner mode: the request is registered now, for the picture of this step's tick (the lines above the shot are in it; the step after it runs in the next guest frame and is not).
  // Ticket 0 (not owner mode, a stream build): the worker asks as before.
  const uint64_t want = early_taken ? 0 : shot_order::WantNow();
  const uint64_t ticket = early_taken ? 0 : wwe2k14::ArmShownFrame(want);
  std::thread([label, early, early_ok, early_taken, skip_repeat, ticket, want] { wwe2k14::NameThread(L"input_shot");
    struct InFlight {
      ~InFlight() { g_screenshots_in_flight.fetch_sub(1), shot_policy::g_write_gate.Leave(); }
    } in_flight;
    rex::ui::RawImage image;
    uint64_t shown_frame = wwe2k14::kShownFrameUnknown;   // S103 FLAT: the guest frame of the picture the owner answered (owner mode), for the log line
    if (early_taken) {
      if (early_ok) image = std::move(*early);
    } else {
      wwe2k14::CaptureShownFrameArmed(image, ticket);
      shown_frame = wwe2k14::t_shown_guest_frame;
      // S111 SHOTORDER review: a keyed request the host could not serve from its own tick is said, never saved silently as if it were (later: a copy in flight kept the host from reading that tick,
      // so steps after the shot may show; earlier: that tick never presented: dropped by the mailbox, not drawn, or a frame with no picture)
      if (const char* off = ticket && image.width ? shot_order::Mismatch(want, shown_frame) : nullptr)
        REXLOG_WARN("[wwe2k14][input] screenshot '{}': the picture is guest frame {}, the step asked for guest frame {} ({})", label, (unsigned long long)shown_frame, (unsigned long long)want, off);
    }
    const std::string shown_note = shown_frame == wwe2k14::kShownFrameUnknown ? std::string() : " guest frame " + std::to_string((unsigned long long)shown_frame);
    if (!image.width || !image.height) {
      REXLOG_WARN("[wwe2k14][input] screenshot '{}': no guest output to capture", label);
      return;
    }
    if (skip_repeat && shown_frame != wwe2k14::kShownFrameUnknown && g_last_written_guest_frame.exchange(shown_frame) == shown_frame) {
      REXLOG_INFO("[wwe2k14][input] screenshot '{}' skipped: the same guest frame {} as the last periodic shot (screenshot_every ... dup writes it anyway)", label, (unsigned long long)shown_frame);
      return;
    }
    WriteScreenshotFile(label, image, shown_note);
  }).detach();
}

// S111 SHOTDIET: `screenshot_on_cut` (src/cut_shot.h). The scene host reads back each drawn tick's picture while cut_shot::g_watch is on and calls this sink on the HOST thread with (guest frame, cut flag,
// pixels); the machine picks the frames, the pictures are written on worker threads (the same writer as `screenshot`). One driver at a time; the host never blocks on a write.
struct CutShotDriver {
  std::mutex mu;
  cut_shot::Machine machine;
  std::string prefix;
  cut_shot::Picture prev;   // the last distinct picture, kept for the "frame before" (one frame; the shared pixels are released as the next one replaces it)
  CutShotDriver(uint32_t after, std::string p) : machine(after), prefix(std::move(p)) {}
};

inline void WriteCutPicture(const std::string& label, const cut_shot::Picture& pic) {
  if (!pic.rgba || !pic.w || !pic.h || pic.rgba->size() < size_t(pic.w) * pic.h * 4) return;
  if (!shot_policy::g_write_gate.TryEnter()) return NoteShotDropped(label);   // S111 SHOTDIET review N2: at most 2 writes in flight
  g_screenshots_in_flight.fetch_add(1);
  std::thread([label, pic] { wwe2k14::NameThread(L"input_shot3");
    struct InFlight {
      ~InFlight() { g_screenshots_in_flight.fetch_sub(1), shot_policy::g_write_gate.Leave(); }
    } in_flight;
    rex::ui::RawImage image;
    wwe2k14::FillRawImage(image, pic.rgba->data(), pic.w, pic.h);
    if (pic.curve_set) {   // the display curve, as SceneHost::CaptureShown applies it for `screenshot`
      for (size_t i = 0; i + 3 < image.data.size(); i += 4)
        for (uint32_t ch = 0; ch < 3; ++ch) image.data[i + ch] = pic.curve[4 * image.data[i + ch] + ch];
    }
    WriteScreenshotFile(label, image, " guest frame " + std::to_string((unsigned long long)pic.frame));
  }).detach();
}

inline std::shared_ptr<CutShotDriver> g_cut_driver;   // the script thread's handle (the sink holds its own)

inline void StopCutShots() {
  cut_shot::g_watch.store(false);
  cut_shot::SetSink(nullptr);
  g_cut_driver.reset();
}

inline void StartCutShots(uint32_t after, const std::string& prefix) {
  StopCutShots();
  auto d = std::make_shared<CutShotDriver>(after, prefix);
  g_cut_driver = d;
  cut_shot::SetSink(std::make_shared<cut_shot::Sink>([d](const cut_shot::Picture& p) {
    std::lock_guard<std::mutex> lock(d->mu);
    std::vector<cut_shot::Out> outs;
    const cut_shot::Fed f = d->machine.Feed(p.frame, p.cut, outs);
    if (f.repeat) return;   // the same guest frame again: not a new picture
    if (f.cut) REXLOG_INFO("[wwe2k14][input] screenshot_on_cut {}: cut {} at guest frame {} (the frame before: {})", d->prefix, (unsigned long long)f.cut_no, (unsigned long long)p.frame, (unsigned long long)f.prev_frame);
    for (const cut_shot::Out& o : outs) {
      const char* kind = o.kind == cut_shot::Out::kBefore ? "before" : o.kind == cut_shot::Out::kAt ? "at" : "plus";
      std::string label = fmt::format("{}_cut{:02d}_{}", d->prefix, (unsigned long long)o.cut_no, kind);
      if (o.kind == cut_shot::Out::kAfter) label += std::to_string(o.offset);
      WriteCutPicture(label, o.kind == cut_shot::Out::kBefore ? d->prev : p);
    }
    d->prev = p;
  }));
  cut_shot::g_watch.store(true);
}

// Session 58: a small JPEG of the guest output (box-filtered down to at most `max_width` pixels wide) as
// captures/NNN_LABEL.jpg, on a worker thread: the scene snapshots that go into Report a problem (src/session_log.h).
inline void SaveSnapshot(const std::string& label, uint32_t max_width) {
  g_screenshots_in_flight.fetch_add(1);
  std::thread([label, max_width] { wwe2k14::NameThread(L"input_shot2");
    struct InFlight {
      ~InFlight() { g_screenshots_in_flight.fetch_sub(1); }
    } in_flight;
    rex::ui::RawImage image;
    if (!wwe2k14::CaptureShownFrame(image) || !image.width || !image.height) return;
    const uint32_t f = (image.width + max_width - 1) / max_width;  // whole-number box size
    rex::ui::RawImage thumb;
    thumb.width = image.width / f, thumb.height = image.height / f, thumb.stride = thumb.width * 4;
    thumb.data.resize(size_t(thumb.stride) * thumb.height);
    for (uint32_t y = 0; y < thumb.height; ++y) {
      for (uint32_t x = 0; x < thumb.width; ++x) {
        uint32_t sum[3] = {0, 0, 0};
        for (uint32_t j = 0; j < f; ++j) {
          const uint8_t* p = image.data.data() + size_t(y * f + j) * image.stride + size_t(x) * f * 4;
          for (uint32_t i = 0; i < f; ++i, p += 4) sum[0] += p[0], sum[1] += p[1], sum[2] += p[2];
        }
        uint8_t* d = thumb.data.data() + size_t(y) * thumb.stride + size_t(x) * 4;
        for (int c = 0; c < 3; ++c) d[c] = uint8_t(sum[c] / (f * f));
        d[3] = 255;
      }
    }
    const auto dir = std::filesystem::current_path() / "captures";
    std::error_code ec;
    std::filesystem::create_directories(dir, ec);
    char prefix[16];
    std::snprintf(prefix, sizeof(prefix), "%03d_", std::max(CurrentLogNumber(), 0));
    const auto path = dir / (prefix + label + ".jpg");
    auto part = path;
    part += ".part";
    if (SavePngWic(part, thumb, false, GUID_ContainerFormatJpeg) && (std::filesystem::rename(part, path, ec), !ec)) {
      REXLOG_INFO("[wwe2k14][session] snapshot {} ({}x{})", path.filename().string(), thumb.width, thumb.height);
    }
  }).detach();
}

class InputScript {
 public:
  // Called once at startup (after settings are final).
  void Init() {
    const std::string record = REXCVAR_GET(wwe2k14_input_record);
    const std::string script = REXCVAR_GET(wwe2k14_input_script);
    WWE2K14_COVERAGE_INIT(script);
    std::lock_guard<std::mutex> lock(mutex_);
    if (!script.empty()) {
      if (!Load(script)) {
        // Session 27 (review): a program waiting on --wwe2k14_input_result must not wait on a running game.
        if (!REXCVAR_GET(wwe2k14_input_result).empty()) {
          last_log_ = "script load";
          failed_ = true;
          WriteResult();
          if (quit_on_fail_ && g_request_quit) g_request_quit();
        } else if (QuitOnScriptFail(ScriptFailState{false, REXCVAR_GET(wwe2k14_input_fail_quit), false, diag::On() && diag::Hold(), !REXCVAR_GET(wwe2k14_live).empty()})) {  // S106 0a / 0aF: the one policy
          REXLOG_ERROR("[wwe2k14][input] script FAILED: could not load {} (--wwe2k14_input_fail_quit)", script);
          last_log_ = "script load";
          failed_ = true;
          fail_quit_pending_ = true;
          fail_quit_frame_ = frame_;
          fail_quit_max_ = kFailQuitMaxFrames;
        }
        return;
      }
      active_ = true;
      REXLOG_INFO("[wwe2k14][input] replaying script {} ({} steps); the real controller is ignored until it ends",
                  script, steps_.size());
    }
    if (!record.empty()) {
      record_file_ = _fsopen(record.c_str(), "w", _SH_DENYNO);  // shared: readable while recording
      REXLOG_INFO("[wwe2k14][input] {} controller 1 to {}", record_file_ ? "recording" : "FAILED to open",
                  record);
      if (record_file_) std::fputs("# recorded by wwe2k14 (frames = guest frames)\n", record_file_);
    }
  }

  // Once per guest frame (VdSwap).
  void OnFrame(uint64_t frame) {
    const shot_order::StepFrameScope step_frame(frame);   // S111 SHOTORDER: a screenshot / record asked by a step (or screenshot_every) below names this frame's tick, the one the guest posts next
    GuestWatchOnFrame(frame);  // watch hits / snap ranges (no-op unless a script armed one)
    if (diag::On()) diag::OnFrame(frame);  // Session 95: the diagnostic run (the frame ring, scenes, the watchdog's beat)
    screen_text::OnFrame(frame);  // Session 30 (no-op outside harness runs)
    std::unique_lock<std::mutex> lock(mutex_);
    frame_ = frame;
    if (active_) BoxWatch();  // S111 BOOTPROMPT: the standing answers (no-op until an `answer_box` line ran)
    while (active_) {
      Advance();
      if (!cvar_pending_) break;
      // Advance stopped at a `cvar` step. Apply it without holding mutex_ (a setting's change callbacks can take
      // a while, and the game's input calls shouldn't wait on them), then go on with the next step this frame.
      const Step step = steps_[index_];
      lock.unlock();
      const bool applied = ApplyCvar(step, frame);
      lock.lock();
      cvar_pending_ = false;
      if (!applied) {
        REXLOG_ERROR("[wwe2k14][input] script FAILED at line {}: cvar {} was not set", L(step), step.text);
        FailAndFinish();
        break;
      }
      ++index_;
      step_started_ = false;
    }
    // Session 10: screenshot_every (periodic_every_ is 0 unless a script turned it on; Finish turns it off).
    if (active_ && periodic_every_ && frame_ >= periodic_next_) {
      ++periodic_count_;
      const std::string label = fmt::format("{}_{:02d}", periodic_label_, periodic_count_);
      REXLOG_INFO("[wwe2k14][input] periodic screenshot '{}' (frame {})", label, frame_);
      SaveScreenshot(label, !periodic_dup_, true);   // S111 SHOTDIET: a repeated guest frame is skipped unless the line said `dup`; a periodic shot may drop at the write cap (review N2)
      periodic_next_ = frame_ + periodic_every_;
    }
    ClipOnFrame(frame);  // in-game clip trigger (one atomic load unless a clip_start is running)
    // A failure that saved a screenshot quits once the screenshot is written (at least kFailQuitMinFrames later),
    // or after kFailQuitMaxFrames if the capture never finishes.
    // A quit waiting for in-game clips (Finish) uses the same path; g_clips_in_flight is always 0 with clips off.
    if (fail_quit_pending_) {
      const uint64_t waited = frame_ - fail_quit_frame_;
      if ((waited >= kFailQuitMinFrames && g_screenshots_in_flight.load() == 0 && g_clips_in_flight.load() == 0 &&
           g_live_pictures_in_flight.load() == 0) ||
          waited >= fail_quit_max_) {
        fail_quit_pending_ = false;
        REXLOG_INFO("[wwe2k14][input] quitting after the failure or quit ({} frames later; screenshots in flight: "
                    "{}, clips in flight: {})",
                    waited, g_screenshots_in_flight.load(), g_clips_in_flight.load());
        case_script::TakeAndWait(failed_, failed_ ? "route failed" : "route quit");  // S101: the black box (ring on only)
        if (g_request_quit) g_request_quit();
      }
    }
    if (record_file_) RecordStates();
    if (record_file_ && !(frame % 300)) std::fflush(record_file_);
  }

  // Session 30 (#1): while recording, a "# frame F state NAME = V" line whenever one of the route states changes, so
  // tools/input_scripts/recording_to_route.py can turn each press into a press_until_state on what it changed.
  // Only readable values are written (a state outside its own screen may read unrelated memory: the converter only
  // looks at changes just after a press). Under mutex_ (OnFrame).
  void RecordStates() {
    if (!record_states_loaded_) {
      record_states_loaded_ = true;
      const std::string file = FindStatesFile((std::filesystem::current_path() / "record").string());
      std::vector<GuestState> all;
      std::string error;
      if (!file.empty() && LoadGuestStates(file, all, error)) {
        static constexpr const char* kNames[] = {"boot_step", "seq", "menu", "cursor", "target", "logo_screen",
                                                 "logo_phase", "logo_grid_cursor", "logo_size_cursor",
                                                 "logo_tool_cursor", "logo_category_cursor"};
        for (GuestState& g : all) {
          if (std::find_if(std::begin(kNames), std::end(kNames), [&](const char* n) { return g.name == n; }) !=
              std::end(kNames)) {
            record_states_.push_back(std::move(g));
          }
        }
      }
      record_values_.assign(record_states_.size(), UINT64_MAX);
      std::fprintf(record_file_, "# states recorded on change: %zu from %s\n", record_states_.size(),
                   file.empty() ? "(no states.toml)" : file.c_str());
    }
    for (size_t i = 0; i < record_states_.size(); ++i) {
      uint32_t raw = 0;
      if (!ReadGuestState(record_states_[i], &raw)) continue;
      if (record_values_[i] == raw) continue;
      record_values_[i] = raw;
      std::fprintf(record_file_, "# frame %llu state %s = %u\n", static_cast<unsigned long long>(frame_),
                   record_states_[i].name.c_str(), raw);
    }
  }

  void OnFileOpened(const std::string& path) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (active_) {
      std::string lower = path;
      std::transform(lower.begin(), lower.end(), lower.begin(), [](unsigned char c) { return std::tolower(c); });
      if (!forbidden_hit_) {
        auto it = std::find_if(forbidden_.begin(), forbidden_.end(),
                               [&](const std::string& pattern) { return lower.find(pattern) != std::string::npos; });
        if (it != forbidden_.end()) {
          REXLOG_ERROR("[wwe2k14][input] script FAILED: forbidden file {} (pattern {}) at frame {}", path, *it,
                       frame_);
          forbidden_hit_ = true;  // on_fail is applied on the script's own thread at the next frame (Advance)
        }
      }
      opens_.emplace_back(frame_, std::move(lower));
      if (opens_.size() > 512) opens_.erase(opens_.begin(), opens_.begin() + 256);
    }
    if (record_file_) {
      FlushRecordWait();
      std::fprintf(record_file_, "# frame %llu: opened %s\n", static_cast<unsigned long long>(frame_),
                   path.c_str());
      std::fflush(record_file_);  // recordings often end in a crash
    }
  }

  // First call per (function, user index, flags), with our answer: shows how the game polls input.
  void TraceCall(const char* function, uint32_t user, uint32_t flags, bool null_ptr, bool scripted, uint32_t result) {
    const std::string key = fmt::format("{}/{:X}/{:X}/{}", function, user, flags, null_ptr);
    std::lock_guard<std::mutex> lock(trace_mutex_);
    if (std::find(traced_.begin(), traced_.end(), key) != traced_.end() || traced_.size() > 64) return;
    traced_.push_back(key);
    REXLOG_INFO("[wwe2k14][input] first {}(user=0x{:X}, flags=0x{:X}{}) -> 0x{:X}{}", function, user, flags,
                null_ptr ? ", null ptr" : "", result, scripted ? " (scripted)" : " (real)");
  }

  uint32_t GetState(uint32_t user_index, uint32_t flags, ppc_ptr_t<rex::input::X_INPUT_STATE> state) {
    const bool gamepad_query = !(flags & 0xFF) || (flags & 0x01);
    const bool user1 = (user_index & 0xFF) == 0 || (user_index & 0xFF) == 0xFF || (flags & (1u << 30));
    bool scripted = false;
    {
      std::lock_guard<std::mutex> lock(mutex_);
      if (active_ && user1 && gamepad_query) {
        if (state) {
          state->packet_number = packet_;
          state->gamepad.buttons = pad_.buttons;
          state->gamepad.left_trigger = pad_.lt;
          state->gamepad.right_trigger = pad_.rt;
          state->gamepad.thumb_lx = pad_.lx;
          state->gamepad.thumb_ly = pad_.ly;
          state->gamepad.thumb_rx = pad_.rx;
          state->gamepad.thumb_ry = pad_.ry;
        }
        scripted = true;
      }
    }
    if (scripted) {
      TraceCall("XamInputGetState", user_index, flags, !state, true, kXamSuccess);
      NoteButtonsRead(state ? uint32_t(uint16_t(state->gamepad.buttons)) : 0, user1 && gamepad_query && state, true);
      if (state && user1 && gamepad_query && REXCVAR_GET(wwe2k14_input_record_scripted)) {  // Session 30 (tests)
        std::lock_guard<std::mutex> lock(mutex_);
        if (record_file_) {
          const auto& g = state->gamepad;
          Record({uint16_t(g.buttons), g.left_trigger, g.right_trigger, int16_t(g.thumb_lx), int16_t(g.thumb_ly),
                  int16_t(g.thumb_rx), int16_t(g.thumb_ry)});
        }
      }
      return kXamSuccess;
    }
    const uint32_t result = rex::kernel::xam::XamInputGetState_entry(user_index, flags, state);
    TraceCall("XamInputGetState", user_index, flags, !state, false, result);
    NoteButtonsRead(state ? uint32_t(uint16_t(state->gamepad.buttons)) : 0,
                    result == kXamSuccess && user1 && gamepad_query && state, false);
    if (result == kXamSuccess && state && user1 && gamepad_query) {
      std::lock_guard<std::mutex> lock(mutex_);
      if (record_file_) {
        const auto& g = state->gamepad;
        Record({uint16_t(g.buttons), g.left_trigger, g.right_trigger, int16_t(g.thumb_lx), int16_t(g.thumb_ly),
                int16_t(g.thumb_rx), int16_t(g.thumb_ry)});
      }
    }
    return result;
  }

  // Session 19 item 9 (latency): timeline event "inread" (a = buttons, b = guest frame, c = 1 scripted / 0 real)
  // the first time a controller read of user 1 returns different buttons than the previous read: the moment the
  // game sees a press. Only with --wwe2k14_timeline (Record is a no-op otherwise).
  void NoteButtonsRead(uint32_t buttons, bool valid, bool scripted) {
    if (!valid) return;
    if (last_read_buttons_.exchange(buttons, std::memory_order_relaxed) != buttons) {
      rex::perf::timeline::Record("inread", buttons, uint32_t(g_guest_frame.load(std::memory_order_relaxed)),
                                  scripted ? 1u : 0u);
    }
  }
  std::atomic<uint32_t> last_read_buttons_{0};

  // While a script runs, report a standard pad on user 1 even if no real controller is connected.
  uint32_t GetCapabilities(uint32_t user_index, uint32_t flags, ppc_ptr_t<rex::input::X_INPUT_CAPABILITIES> caps) {
    const uint32_t result = rex::kernel::xam::XamInputGetCapabilities_entry(user_index, flags, caps);
    TraceCall("XamInputGetCapabilities", user_index, flags, !caps, false, result);
    const bool user1 = (user_index & 0xFF) == 0 || (user_index & 0xFF) == 0xFF || (flags & (1u << 30));
    std::lock_guard<std::mutex> lock(mutex_);
    if (active_ && user1 && caps && result == kXamDeviceNotConnected) {
      caps->type = 1;      // XINPUT_DEVTYPE_GAMEPAD
      caps->sub_type = 1;  // XINPUT_DEVSUBTYPE_GAMEPAD
      caps->flags = 0;
      caps->gamepad.buttons = 0xF7FF;
      caps->gamepad.left_trigger = 0xFF;
      caps->gamepad.right_trigger = 0xFF;
      caps->gamepad.thumb_lx = int16_t(0xFFC0);
      caps->gamepad.thumb_ly = int16_t(0xFFC0);
      caps->gamepad.thumb_rx = int16_t(0xFFC0);
      caps->gamepad.thumb_ry = int16_t(0xFFC0);
      caps->vibration.left_motor_speed = 0xFFFF;
      caps->vibration.right_motor_speed = 0xFFFF;
      return kXamSuccess;
    }
    return result;
  }

  uint32_t GetKeystroke(mapped_u32 user_index_ptr, uint32_t flags, ppc_ptr_t<rex::input::X_INPUT_KEYSTROKE> keystroke) {
    const bool gamepad_query = !(flags & 0xFF) || (flags & 0x01);
    const uint32_t user = user_index_ptr ? uint32_t(*user_index_ptr) : 0;
    const bool user1 = (user & 0xFF) == 0 || (user & 0xFF) == 0xFF || (flags & (1u << 30));
    {
      std::lock_guard<std::mutex> lock(mutex_);
      if (active_ && user1 && gamepad_query) {
        TraceCall("XamInputGetKeystrokeEx", user, flags, !keystroke, true, 0);
        if (!keystroke) return kXamEmpty;
        uint16_t virtual_key = 0, key_flags = 0;
        if (!NextKeystroke(virtual_key, key_flags)) return kXamEmpty;
        keystroke->virtual_key = virtual_key;
        keystroke->unicode = uint16_t(0);
        keystroke->flags = key_flags;
        keystroke->user_index = 0;
        keystroke->hid_code = 0;
        if (user_index_ptr) *user_index_ptr = 0u;
        return kXamSuccess;
      }
    }
    const uint32_t result = rex::kernel::xam::XamInputGetKeystrokeEx_entry(user_index_ptr, flags, keystroke);
    TraceCall("XamInputGetKeystrokeEx", user, flags, !keystroke, false, result);
    return result;
  }

  // ---- Session 29: live batches (src/live_control.h) ----
  struct LiveResult {
    bool running = false, failed = false;
    uint64_t start_frame = 0, end_frame = 0, frame = 0;
    int line = 0;  // script line of the current step while running
  };

  // Parses `text` (input-script lines) and runs it as the current script. Only when no script runs; returns the batch
  // number (> 0), or 0 with `error` set (busy, or the parse error).
  uint64_t StartLive(const std::string& text, std::string& error) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (active_) {
      error = fmt::format("busy: a script is running (line {})", index_ < steps_.size() ? steps_[index_].line : 0);
      return 0;
    }
    std::vector<Step> previous;
    previous.swap(steps_);
    std::istringstream in(text);
    if (!Parse(in, "live_batch")) {
      error = "parse error: " + (parse_error_.empty() ? std::string("see the log") : parse_error_);
      steps_.swap(previous);
      return 0;
    }
    index_ = 0;
    step_started_ = false;
    quit_on_fail_ = false;  // a failed wait ends the batch, not the game (a batch can still say `on_fail quit`)
    batch_failed_ = false;
    sync_mark_ = frame_;
    event_mark_ = event_wait::Global().Newest();  // S110 BUSWAIT: a batch's bus waits count events from its start
    opens_.clear();
    pad_ = {};
    ++packet_;
    ++live_batch_;
    live_running_ = true;
    live_start_frame_ = frame_;
    live_end_frame_ = 0;
    live_failed_ = false;
    active_ = true;
    REXLOG_INFO("[wwe2k14][live] batch {}: {} steps from frame {}", live_batch_, steps_.size(), frame_);
    return live_batch_;
  }

  // State of live batch `batch` (false: not the latest batch).
  bool LiveStatus(uint64_t batch, LiveResult& out) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (batch != live_batch_) return false;
    out.running = live_running_;
    out.failed = live_failed_;
    out.start_frame = live_start_frame_;
    out.end_frame = live_end_frame_;
    out.frame = frame_;
    out.line = index_ < steps_.size() ? steps_[index_].line : 0;
    return true;
  }

  // Ends whatever script runs now (a live `!stop`); the batch counts as failed. False when none runs.
  bool StopLive() {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!active_) return false;
    REXLOG_WARN("[wwe2k14][live] stop: script ended at line {} (frame {})",
                index_ < steps_.size() ? steps_[index_].line : 0, frame_);
    batch_failed_ = true;
    Finish(false);
    return true;
  }

  bool Busy() {
    std::lock_guard<std::mutex> lock(mutex_);
    return active_;
  }

  uint64_t Frame() {
    std::lock_guard<std::mutex> lock(mutex_);
    return frame_;
  }

 private:
  enum class Op {
    kWaitFrames, kWaitFile, kSet, kScreenshot, kLog, kOnFail, kQuit, kWatchZero,
    kCvar, kMark, kFailIfFile, kClearFailIf, kPressUntilFile, kPressUntilState,
    kWaitState, kAssertState, kLogState,
    kWaitRender,            // lane 147: wait_event render WHAT [TIMEOUT] [optional] (text = WHAT, frames = timeout, src/render_signal.h)
    kWaitEvent, kLogEvent,  // S110 BUSWAIT: wait_event KIND ... (filter, frames = timeout, text = the filter as logged) / log_event (text = the Last key)
    kWatchCmd,  // watch / unwatch / snap / unsnap (text = command, value = its arguments; src/guest_watch.h)
    kClipStart, kClipStop,  // src/clip_capture.h (text = NAME; value = "FPS SCALE")
    kScreenshotEvery,       // Session 10: frames = interval (0 = stop), text = label
    kShot, kRecord,         // S108 SHOT: text = label, value = "SUBJECT N" (kShot: the subject shot + the record; kRecord: the record only)
    kCheck,                 // Session 29: text = the question (src/check_prompt.h)
    kScan,                  // Session 29: text = scan command, value = its arguments (src/mem_scan.h)
    kLogText, kWaitText, kAssertText,  // Session 30: screen text (src/screen_text.h); text = TEXT, frames = N / timeout
    kDumpStruct,                       // Session 30: text = struct name (structs.toml), frames = address (0 = its base)
    kPlugin,                           // Session 30: text = load / reload / unload, value = PATH (src/probe_plugin.h)
    kDumpMem,                          // Session 69: frames = physical address, hold = length, text = output file
    kRenderDoc,                        // Session 76: RenderDoc captures the next frame
    kPressUntilText,                   // Session 77: text = TEXT (src/screen_text.h)
    kLabel, kJumpPreview,              // lane 303: `label NAME` (no-op) and `jump_if_preview_not ID NAME` (text = NAME, want = ID)
    kPressUntilPreview,                // lane 303: value = WHAT (id or "custom"), pad = TARGETS, pad2 = tab key (src/music_preview_seen.h)
    kDiagStage, kDiagScene, kDiagAb, kDiagRestore, kDiagCapture,  // Session 95: the diagnostic run (src/diag.h)
    kDirector,                         // S101 lane 161: passive / momentum / stock / passive_cpu (text = the verb's full text; src/situation_director_core.h)
    kPage,                             // S110 GOTO: `page N [back]` (frames = record id, hold = back; src/menu_goto_core.h)
    kHome,                             // S110 HOMESTEP: `home` (B one page at a time to the settled main menu; src/menu_home.h)
    kWm30Fire, kWm30Step,              // S110 FIRELINE: text = the verb's arguments (value = "fire" / "step"; src/wm30_script_core.h)
    kScreenshotOnCut,                  // S111 SHOTDIET: frames = N after the cut, text = PREFIX, value = "off" to stop
    kMouse,                            // S111 MOUSEVERBS: text = the verb (mouse_move / mouse_click / mouse_wheel), value = its arguments (src/mouse_script_core.h)
    kAnswerBox                         // S111 BOOTPROMPT: frames = the box's text id, pad.buttons = the button, text = its name, value = the note
  };
  struct Step {
    Op op;
    int line = 0;
    // wait_frames length / wait_file timeout / watch_zero address / mark ID / cvar value as a timeline number /
    // press_until_file interval
    uint64_t frames = 0;
    PadState pad;
    std::string text;   // file pattern (lowercase) / label / log or mark text / on_fail policy / cvar name
    std::string value;  // cvar value
    uint32_t tries = 0;  // press_until_file
    uint32_t hold = 0;   // press_until_file / wait_state frames to hold
    size_t state = 0;        // wait_state / assert_state / log_state: index into states_
    StateCompare compare;    // wait_state / assert_state
    bool optional = false;   // Session 10: wait_file / wait_state ... optional (a timeout warns and goes on)
    bool unreadable_ok = false;  // press_until_state ... unreadable
    bool if_needed = false;      // Session 30: press_until_state ... if_needed (no press when already met)
    int sub_line = 0;        // Session 30: a step from an `include`d file: its line there (`line` = the include line)
    std::string origin;      // ... and "file.txt:N" (nested: "a.txt:3 > b.txt:7"); empty for the script's own lines
    PadState pad2;       // lane 303: press_until_preview ... tab=KEY
    bool has_tab = false;
    PadState pad_exit;           // lane 303: press_until_preview ... exit=KEY (leaves the full-entrance preview X starts: START)
    bool has_exit = false;
    uint32_t moves = 1;          // ... step=N: MOVE pressed N times per row (a coarse walk)
    uint32_t dwell = 30;         // ... dwell=N frames in the preview before exit
    std::vector<PadState> keys;  // lane 303: press_until_preview ... keys=A,B,C: candidate PREVIEW buttons (walk mode)
    int64_t want = 0;    // lane 303: press_until_preview: the music id wanted, or -1 = any new song slot (6001..6999)
    event_wait::Filter filter;  // S110 BUSWAIT: wait_event KIND ... (src/event_wait_core.h)
    event_wait::Filter until;   // S110 SCENESRC: wait_event ... until KIND ... (kind "" = none)
  };

  // Session 30: a step's line for messages ("5", or "5 (boot_to_menu.txt)" for an included step) and for file
  // labels ("5", or "5_12").
  static std::string L(const Step& s) {
    return s.origin.empty() ? std::to_string(s.line) : fmt::format("{} ({})", s.line, s.origin);
  }
  static std::string Tag(const Step& s) {
    return s.sub_line ? fmt::format("{}_{}", s.line, s.sub_line) : std::to_string(s.line);
  }

  static constexpr size_t kMaxFailIfFile = 8;      // fail_if_file patterns armed at once
  static constexpr uint64_t kFailQuitMinFrames = 2;    // a failure screenshot: earliest quit (frames after the fail)
  static constexpr uint64_t kFailQuitMaxFrames = 600;  // ... latest, even if the capture thread hasn't finished
  static constexpr uint64_t kClipQuitMaxFrames = 1800;  // `quit`: most frames it waits for clips to finish
  static constexpr uint64_t kStateLogInterval = 30;    // wait_state: value changes logged at most this often
  static constexpr int64_t kMaxRepeat = 100000;    // repeat count
  static constexpr size_t kMaxSteps = 1000000;     // steps after repeat expansion

  static void ToLower(std::string& text) {
    std::transform(text.begin(), text.end(), text.begin(), [](unsigned char c) { return std::tolower(c); });
  }

  // S110 BUSWAIT: the next word of the line without taking it ("" at the end).
  static std::string PeekWord(std::stringstream& words) {
    const auto at = words.tellg();
    std::string w;
    words >> w;
    words.clear();
    words.seekg(at);
    return w;
  }

  // The rest of the line, without surrounding whitespace.
  static std::string RestOfLine(std::stringstream& words) {
    std::string rest;
    std::getline(words >> std::ws, rest);
    while (!rest.empty() && std::isspace(static_cast<unsigned char>(rest.back()))) rest.pop_back();
    return rest;
  }

  // FNV-1a (32-bit) of a setting name: the "cvar" timeline event's first value. Same in Python:
  //   h = 0x811C9DC5; for b in name.encode(): h = ((h ^ b) * 0x01000193) & 0xFFFFFFFF
  static constexpr uint32_t Fnv1a32(std::string_view text) {
    uint32_t hash = 0x811C9DC5u;
    for (char c : text) hash = (hash ^ static_cast<unsigned char>(c)) * 0x01000193u;
    return hash;
  }

  // A setting value as a timeline number: true/false -> 1/0, decimal (negative ones wrap) or 0x-hex integers
  // that fit in 32 bits, anything else 0xFFFFFFFF.
  static uint32_t TimelineValue(std::string value) {
    constexpr uint32_t kNotANumber = 0xFFFFFFFFu;
    ToLower(value);
    if (value == "true") return 1;
    if (value == "false") return 0;
    const bool hex = value.rfind("0x", 0) == 0;
    const char* begin = value.data() + (hex ? 2 : 0);
    const char* end = value.data() + value.size();
    if (begin == end) return kNotANumber;
    if (hex) {
      uint64_t number = 0;
      auto [ptr, ec] = std::from_chars(begin, end, number, 16);
      return ec == std::errc() && ptr == end && number <= 0xFFFFFFFFull ? uint32_t(number) : kNotANumber;
    }
    int64_t number = 0;
    auto [ptr, ec] = std::from_chars(begin, end, number, 10);
    const bool fits = number >= INT32_MIN && number <= int64_t{0xFFFFFFFF};
    return ec == std::errc() && ptr == end && fits ? uint32_t(number) : kNotANumber;
  }

  // Applies a `cvar` step (called without mutex_). False, after logging why, if there's no such setting or it
  // rejected the value.
  static bool ApplyCvar(const Step& step, uint64_t frame) {
    const std::string shown = step.value.empty() ? "\"\"" : step.value;
    const rex::cvar::FlagEntry* info = rex::cvar::GetFlagInfo(step.text);
    if (!info) {
      REXLOG_WARN("[wwe2k14][input] cvar {} = {} (frame {}) -> FAILED: no such setting", step.text, shown, frame);
      return false;
    }
    // Read now: the pointer is only valid until the next registry call.
    const bool needs_restart = info->lifecycle == rex::cvar::Lifecycle::kRequiresRestart;
    if (!rex::cvar::SetFlagByName(step.text, step.value)) {
      REXLOG_WARN("[wwe2k14][input] cvar {} = {} (frame {}) -> FAILED: value rejected (wrong type, out of range, "
                  "or a setting that can't change after startup)", step.text, shown, frame);
      return false;
    }
    rex::perf::timeline::Record("cvar", Fnv1a32(step.text), uint32_t(step.frames), uint32_t(frame));
    rdr_sw::NoteWriteCvar(step.text, step.value, frame);  // S102 S0-4: a setting outside the switch table gets its "[switch] frame N" line here; the table's own are logged by the next frame's refresh
    // S101 lane 111 (L-3): a cvar step (live batches too) is a recorded `E F cvar NAME VALUE`: the director's replay handler re-applies it.
    if (!replay::verbs::Playing()) replay::verbs::QueueCvar(step.text, step.value);  // host-only / runin_now skipped, queued only while recording
    if (needs_restart) {
      REXLOG_WARN("[wwe2k14][input] cvar {} = {} (frame {}) -> ok, but this setting only takes effect after a "
                  "restart", step.text, shown, frame);
    } else {
      REXLOG_INFO("[wwe2k14][input] cvar {} = {} (frame {}) -> ok", step.text, shown, frame);
    }
    return true;
  }

  static bool ParseButtons(std::string token, uint16_t& out) {
    static const std::pair<const char*, uint16_t> kNames[] = {
        {"UP", 0x0001},    {"DOWN", 0x0002}, {"LEFT", 0x0004}, {"RIGHT", 0x0008}, {"START", 0x0010},
        {"BACK", 0x0020},  {"LS", 0x0040},   {"RS", 0x0080},   {"LB", 0x0100},    {"RB", 0x0200},
        {"GUIDE", 0x0400}, {"A", 0x1000},    {"B", 0x2000},    {"X", 0x4000},     {"Y", 0x8000}};
    std::transform(token.begin(), token.end(), token.begin(), [](unsigned char c) { return std::toupper(c); });
    out = 0;
    if (token == "NONE") return true;
    if (token.rfind("0X", 0) == 0) {
      out = uint16_t(std::stoul(token, nullptr, 16));
      return true;
    }
    std::stringstream parts(token);
    for (std::string name; std::getline(parts, name, '+');) {
      auto it = std::find_if(std::begin(kNames), std::end(kNames), [&](auto& n) { return name == n.first; });
      if (it == std::end(kNames)) return false;
      out |= it->second;
    }
    return true;
  }

  // `press` targets: buttons as above, plus LT / RT (full pull) and L_UP / L_DOWN / L_LEFT / L_RIGHT
  // (left stick fully pushed), joined with '+'.
  static bool ParsePress(std::string token, PadState& pad) {
    std::transform(token.begin(), token.end(), token.begin(), [](unsigned char c) { return std::toupper(c); });
    pad = {};
    std::stringstream parts(token);
    for (std::string name; std::getline(parts, name, '+');) {
      if (name == "LT") pad.lt = 255;
      else if (name == "RT") pad.rt = 255;
      else if (name == "L_UP") pad.ly = 32767;
      else if (name == "L_DOWN") pad.ly = -32768;
      else if (name == "L_LEFT") pad.lx = -32768;
      else if (name == "L_RIGHT") pad.lx = 32767;
      else {
        uint16_t buttons = 0;
        if (!ParseButtons(name, buttons)) return false;
        pad.buttons |= buttons;
      }
    }
    return true;
  }

  // Next word as a number, or `fallback` if the line has no more words. False if the word isn't a number.
  static bool OptionalNumber(std::stringstream& words, int64_t& value, int64_t fallback) {
    std::string word;
    if (!(words >> word)) {
      value = fallback;
      return true;
    }
    char* end = nullptr;
    value = std::strtoll(word.c_str(), &end, 10);
    return end == word.c_str() + word.size();  // the whole word was a number
  }

  static std::string DescribeState(const GuestState& state, bool readable, uint32_t raw) {
    if (!readable) return "unreadable";
    return fmt::format("0x{:0{}X} ({}){}", raw, state.size * 2, StateNumber(state, raw),
                       state.host_field ? " [focus]" : "");  // Session 108: a built-in menu_* state, not a chain
  }

  // wait_state / assert_state / log_state NAME: an inline chain (0x...), or an entry of states.toml in the script's
  // folder (loaded once, the first time a script line names a state). Called while loading the script.
  bool ResolveState(const std::string& script_path, const std::string& name, size_t& index, std::string& why) {
    for (size_t i = 0; i < states_.size(); ++i) {
      if (states_[i].name == name) {
        index = i;
        return true;
      }
    }
    if (GuestState builtin; MakeHostState(name, builtin)) {  // Session 108: menu_ready, menu_row ... need no states.toml
      states_.push_back(std::move(builtin));
      index = states_.size() - 1;
      return true;
    }
    if (name.rfind("0x", 0) == 0 || name.rfind("0X", 0) == 0) {
      GuestState inline_state;
      inline_state.name = name;
      if (!ParseStateChain(name, inline_state)) {
        why = "bad inline chain";
        return false;
      }
      states_.push_back(std::move(inline_state));
      index = states_.size() - 1;
      return true;
    }
    if (!states_loaded_) {
      states_loaded_ = true;
      const std::string file = FindStatesFile(script_path);
      if (file.empty()) {
        why = "no states.toml next to the script or in a tools/input_scripts folder above it";
        return false;
      }
      std::string error;
      std::vector<GuestState> loaded;
      if (!LoadGuestStates(file, loaded, error)) {
        why = "states file: " + error;
        return false;
      }
      REXLOG_INFO("[wwe2k14][input] loaded {} named states from {}", loaded.size(), file);
      for (GuestState& s : loaded) {
        REXLOG_INFO("[wwe2k14][input]   state {} = {} (size {}{}){}{}", s.name, s.chain, s.size,
                    s.is_signed ? ", signed" : "", s.meaning.empty() ? "" : ": ", s.meaning);
        states_.push_back(std::move(s));
      }
      return ResolveState(script_path, name, index, why);
    }
    why = "no state named '" + name + "' in states.toml (or use an inline 0xADDR[>OFF...] chain)";
    return false;
  }

  bool Load(const std::string& path) {
    std::ifstream in(path);
    if (!in) {
      REXLOG_ERROR("[wwe2k14][input] can't open script {}", path);
      return false;
    }
    return Parse(in, path);
  }

  // Parses a script into steps_ (cleared on an error; parse_error_ says why). `path` names it in messages and finds
  // states.toml (a live batch passes a name in the exe folder: tools/input_scripts/states.toml above it is found).
  bool Parse(std::istream& in, const std::string& path) {
    parse_error_.clear();
    answers_.Reset();  // S111 BOOTPROMPT: a new script has its own table
    mouse_ptr_ = {};   // S111 MOUSEVERBS review: ... and its own pointer (a live batch's position-less click never uses an earlier batch's point)
    std::vector<std::string> include_stack{NormalIncludePath(path)};
    if (!ParseLines(in, path, 0, 0, {}, include_stack)) return false;
    return CheckParsedSteps(path);
  }

  // Session 30: where `include NAME` finds its file (see the header): beside the including script, then
  // tools/input_scripts/nav/ and tools/input_scripts/ walking up from it (12 levels); NAME or NAME.txt. Empty = none.
  static std::string FindIncludeFile(const std::string& from, const std::string& name) {
    namespace fs = std::filesystem;
    std::error_code ec;
    const fs::path want(name);
    std::vector<fs::path> names{want};
    if (!want.has_extension()) names.push_back(fs::path(name + ".txt"));
    for (const fs::path& n : names) {
      if (n.is_absolute() && fs::is_regular_file(n, ec)) return n.lexically_normal().string();
    }
    fs::path dir = fs::absolute(fs::path(from), ec).parent_path();
    if (ec) dir = fs::path(from).parent_path();
    for (const fs::path& n : names) {
      if (fs::is_regular_file(dir / n, ec)) return (dir / n).lexically_normal().string();
    }
    for (int level = 0; level < 12 && !dir.empty(); ++level) {
      for (const char* sub : {"nav", ""}) {
        const fs::path base = dir / "tools" / "input_scripts" / sub;
        for (const fs::path& n : names) {
          if (fs::is_regular_file(base / n, ec)) return (base / n).lexically_normal().string();
        }
      }
      const fs::path parent = dir.parent_path();
      if (parent == dir) break;
      dir = parent;
    }
    return {};
  }

  static std::string NormalIncludePath(const std::string& path) {
    std::error_code ec;
    std::string p = std::filesystem::weakly_canonical(std::filesystem::path(path), ec).string();
    if (ec || p.empty()) p = path;
    std::transform(p.begin(), p.end(), p.begin(), [](unsigned char c) { return char(std::tolower(c)); });
    return p;
  }

  // The lines of one file into steps_. depth 0 = the script itself; an included file's steps get line = top_line (the
  // include line in the script) and origin = `origin` + "file:N".
  bool ParseLines(std::istream& in, const std::string& path, int depth, int top_line, const std::string& origin,
                  std::vector<std::string>& include_stack) {
    static constexpr int kMaxIncludeDepth = 8;
    const std::string file_name = std::filesystem::path(path).filename().string();
    int line_number = 0;
    int repeat_line = 0;  // line of the open `repeat` (0 = none)
    int64_t repeat_count = 0;
    size_t repeat_start = 0;  // first step of the open repeat's body
    for (std::string line; std::getline(in, line);) {
      ++line_number;
      if (auto hash = line.find('#'); hash != std::string::npos) line.resize(hash);
      std::stringstream words(line);
      std::string cmd;
      if (!(words >> cmd)) continue;
      std::transform(cmd.begin(), cmd.end(), cmd.begin(), [](unsigned char c) { return std::tolower(c); });
      Step step{Op::kWaitFrames, depth ? top_line : line_number};
      if (depth) {
        step.sub_line = line_number;
        step.origin = (origin.empty() ? "" : origin + " > ") + fmt::format("{}:{}", file_name, line_number);
      }
      bool ok = true;
      bool emit = true;  // false: the command added its steps itself (or none)
      std::string why;   // detail for the parse error
      int64_t n = 0;
      if (cmd == "wait_frames") {
        ok = OptionalNumber(words, n, -1) && n >= 0;
        step.frames = uint64_t(n);
      } else if ((cmd == "wait_event" && PeekWord(words) != "render") || cmd == "log_event") {   // S110 BUSWAIT: the bus (src/event_wait_core.h)
        std::vector<std::string> args;
        for (std::string w; words >> w;) args.push_back(w);
        event_wait::Spec spec;
        ok = event_wait::ParseSpec(args, spec, why);
        if (ok && cmd == "log_event") {
          step.op = Op::kLogEvent;
          step.text = event_wait::LastKey(spec.filter);
          ok = spec.timeout < 0 && !spec.optional && spec.until.kind.empty() && spec.filter.conds.size() <= 1 &&
               (spec.filter.conds.empty() || spec.filter.conds[0].key == "what" || spec.filter.conds[0].key == "state");
          if (!ok) why = "log_event takes KIND [WORD] only (it logs the newest event of that kind)";
        } else if (ok) {
          step.op = Op::kWaitEvent;
          step.frames = uint64_t(spec.timeout > 0 ? spec.timeout : 1800);
          step.optional = spec.optional;
          step.filter = spec.filter;
          step.until = spec.until;
          step.text = spec.filter.text + (spec.until.kind.empty() ? std::string() : " until " + spec.until.text);
        }
        if (ok) event_wait::g_wanted.store(true);  // this run needs the bus: src/event_bus.h On() is true from now on
      } else if (cmd == "wait_event") {   // lane 147: wait_event render WHAT [TIMEOUT] [optional]
        step.op = Op::kWaitRender;
        std::string kind;
        ok = bool(words >> kind) && bool(words >> step.text) && OptionalNumber(words, n, 1800) && n > 0;
        step.frames = uint64_t(n);
        if (ok && kind != "render") {
          ok = false;
          why = "wait_event only knows the kind 'render' (render_signal.h), got '" + kind + "'";
        } else if (ok && !wwe2k14::render_signal::Known(step.text)) {
          ok = false;
          why = "unknown render event '" + step.text + "' (roster_ready, roster_failed, background_ended)";
        }
        if (std::string extra; ok && (words >> extra)) {
          ok = extra == "optional";
          step.optional = ok;
          if (!ok) why = "expected 'optional' after the timeout, got '" + extra + "'";
        }
      } else if (cmd == "wait_file") {
        step.op = Op::kWaitFile;
        ok = bool(words >> step.text) && OptionalNumber(words, n, 1800) && n > 0;
        step.frames = uint64_t(n);
        std::transform(step.text.begin(), step.text.end(), step.text.begin(),
                       [](unsigned char c) { return std::tolower(c); });
        if (std::string extra; ok && (words >> extra)) {  // Session 10: wait_file TEXT TIMEOUT optional
          ok = extra == "optional";
          step.optional = ok;
          if (!ok) why = "expected 'optional' after the timeout, got '" + extra + "'";
        }
      } else if (cmd == "press") {
        std::string buttons;
        int64_t hold = 0, gap = 0;
        ok = bool(words >> buttons) && ParsePress(buttons, step.pad) &&
             OptionalNumber(words, hold, 6) && OptionalNumber(words, gap, 12) && hold > 0 && gap >= 0;
        step.op = Op::kSet;
        steps_.push_back(step);
        steps_.push_back({Op::kWaitFrames, line_number, uint64_t(hold)});
        steps_.push_back({Op::kSet, line_number});
        step = {Op::kWaitFrames, line_number, uint64_t(gap)};
      } else if (cmd == "press_until_file") {
        std::string buttons;
        int64_t tries = 0, interval = 0, hold = 0;
        ok = bool(words >> buttons) && ParsePress(buttons, step.pad) && bool(words >> step.text) &&
             OptionalNumber(words, tries, 3) && OptionalNumber(words, interval, 90) &&
             OptionalNumber(words, hold, 5) && tries > 0 && tries <= 100 && hold > 0 && interval > hold;
        step.op = Op::kPressUntilFile;
        step.frames = uint64_t(interval);
        step.tries = uint32_t(tries);
        step.hold = uint32_t(hold);
        ToLower(step.text);
      } else if (cmd == "press_until_text") {  // Session 77 (P7): press TARGETS until TEXT is on screen
        std::string buttons;
        int64_t tries = 0, interval = 0, hold = 0;
        ok = bool(words >> buttons) && ParsePress(buttons, step.pad) && bool(words >> tries) &&
             bool(words >> interval) && bool(words >> hold) && tries > 0 && tries <= 100 && hold > 0 &&
             interval > hold;
        std::getline(words >> std::ws, step.text);
        while (!step.text.empty() && std::isspace((unsigned char)step.text.back())) step.text.pop_back();
        // Session 98: `optional` before TEXT = after the last press without the text, warn and go on.
        if (step.text.rfind("optional ", 0) == 0) {
          step.optional = true;
          step.text.erase(0, 9);
          while (!step.text.empty() && std::isspace((unsigned char)step.text.front())) step.text.erase(0, 1);
        }
        ok = ok && !step.text.empty();
        step.op = Op::kPressUntilText;
        step.frames = uint64_t(interval);
        step.tries = uint32_t(tries);
        step.hold = uint32_t(hold);
      } else if (cmd == "press_until_preview") {
        // lane 303: press_until_preview TARGETS WHAT TRIES INTERVAL HOLD [tab=KEY] [optional] [if_needed]
        // Navigates the Create-an-Entrance music list by what the editor asks its preview object for (SetSong, src/music_preview_seen.h):
        // presses TARGETS until the last SetSong id is WHAT (a music id, or `custom` = a new song slot 6001..6999; 9998 USER PLAYLIST,
        // 9999 NONE). After a press whose SetSong came but did not match, the next press follows at once; with no SetSong within INTERVAL
        // frames it waits and presses again (a script failure after TRIES presses, or a warning with `optional`). tab=KEY (e.g. RB): when NO
        // SetSong has been seen in this step at all (the music pane is not the active one), KEY is pressed before the next TARGETS press.
        // if_needed: no press when the last SetSong id already is WHAT. The editor's list cursor is not the SmartMenu `cursor` state (run 7207).
        std::string buttons, what;
        int64_t tries = 0, interval = 0, hold = 0;
        ok = bool(words >> buttons) && ParsePress(buttons, step.pad) && bool(words >> what) && bool(words >> tries) &&
             bool(words >> interval) && bool(words >> hold) && tries > 0 && tries <= 400 && hold > 0 && interval > hold;
        if (ok) {
          if (what == "custom") step.want = -1;
          else if (what == "any") step.want = -2;
          else {
            char* end = nullptr;
            step.want = std::strtoll(what.c_str(), &end, 10);
            ok = end && *end == 0 && step.want >= 0;
          }
        }
        for (std::string extra; ok && (words >> extra);) {
          if (extra == "optional") step.optional = true;
          else if (extra == "if_needed") step.if_needed = true;
          else if (extra.rfind("tab=", 0) == 0) step.has_tab = ParsePress(extra.substr(4), step.pad2);
          else if (extra.rfind("exit=", 0) == 0) step.has_exit = ParsePress(extra.substr(5), step.pad_exit);
          else if (extra.rfind("step=", 0) == 0) step.moves = std::max<uint32_t>(1, uint32_t(std::strtoul(extra.c_str() + 5, nullptr, 10)));
          else if (extra.rfind("dwell=", 0) == 0) step.dwell = uint32_t(std::strtoul(extra.c_str() + 6, nullptr, 10));
          else if (extra.rfind("keys=", 0) == 0) {
            std::stringstream ks(extra.substr(5));
            for (std::string k; ok && std::getline(ks, k, ',');) {
              PadState kp;
              ok = ParsePress(k, kp);
              if (ok) step.keys.push_back(kp);
            }
          }
          else ok = false;
        }
        step.op = Op::kPressUntilPreview;
        step.frames = uint64_t(interval);
        step.tries = uint32_t(tries);
        step.hold = uint32_t(hold);
      } else if (cmd == "press_until_state") {
        std::string buttons, name, value;
        int64_t tries = 0, interval = 0, hold = 0;
        ok = bool(words >> buttons) && ParsePress(buttons, step.pad) && bool(words >> name) &&
             bool(words >> value) && ParseStateCompare(value, step.compare);
        if (ok) {
          std::vector<std::string> rest;
          for (std::string word; words >> word;) rest.push_back(word);
          // Session 30: the keywords `unreadable` and `if_needed` may follow the numbers, in either order.
          while (!rest.empty() && (rest.back() == "unreadable" || rest.back() == "if_needed")) {
            (rest.back() == "unreadable" ? step.unreadable_ok : step.if_needed) = true;
            rest.pop_back();
          }
          std::stringstream numbers;
          for (const std::string& word : rest) numbers << word << ' ';
          ok = OptionalNumber(numbers, tries, 10) && OptionalNumber(numbers, interval, 30) &&
               OptionalNumber(numbers, hold, 5) && tries > 0 && tries <= 100 && hold > 0 && interval > hold;
          if (std::string extra; ok && (numbers >> extra)) {
            ok = false;
            why = "unexpected '" + extra + "' at the end";
          }
        }
        step.op = Op::kPressUntilState;
        step.frames = uint64_t(interval);
        step.tries = uint32_t(tries);
        step.hold = uint32_t(hold);
        if (ok) ok = ResolveState(path, name, step.state, why);
      } else if (cmd == "set") {
        std::string buttons;
        int64_t lt = 0, rt = 0, lx = 0, ly = 0, rx = 0, ry = 0;
        ok = bool(words >> buttons) && ParseButtons(buttons, step.pad.buttons) && OptionalNumber(words, lt, 0) &&
             OptionalNumber(words, rt, 0) && OptionalNumber(words, lx, 0) && OptionalNumber(words, ly, 0) &&
             OptionalNumber(words, rx, 0) && OptionalNumber(words, ry, 0);
        step.op = Op::kSet;
        step.pad.lt = uint8_t(lt), step.pad.rt = uint8_t(rt);
        step.pad.lx = int16_t(lx), step.pad.ly = int16_t(ly), step.pad.rx = int16_t(rx), step.pad.ry = int16_t(ry);
      } else if (cmd == "screenshot") {
        step.op = Op::kScreenshot;
        ok = bool(words >> step.text);
      } else if (cmd == "shot" || cmd == "record") {  // S108 SHOT: shot SUBJECT N [LABEL] / record LABEL (the label names a file: letters, digits, _ - . only)
        std::string subject;
        int64_t sn = 0;
        std::string label;
        if (cmd == "shot") {
          step.op = Op::kShot;
          ok = bool(words >> subject) && (subject == "face" || subject == "wrestler" || subject == "stage" || subject == "prop") && OptionalNumber(words, sn, -1) && sn >= 0;
          if (!ok) why = "shot SUBJECT N [LABEL] (SUBJECT = face | wrestler | stage | prop)";
          if (ok && !(words >> label)) label = subject + "_" + std::to_string(sn);
          step.value = subject + " " + std::to_string(sn);
        } else {
          step.op = Op::kRecord;
          ok = bool(words >> label);
          if (!ok) why = "record LABEL";
        }
        if (ok && (label.empty() || label.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-.") != std::string::npos || label.find("..") != std::string::npos)) {
          ok = false;
          why = "the label names a file: letters, digits, _ - . only";
        }
        step.text = label;
      } else if (cmd == "screenshot_every") {  // Session 10: screenshot_every N [LABEL] (N = 0 stops)
        step.op = Op::kScreenshotEvery;
        ok = OptionalNumber(words, n, -1) && n >= 0;
        step.frames = uint64_t(n);
        if (ok && n > 0) {
          ok = bool(words >> step.text);
          if (!ok) why = "screenshot_every N LABEL [dup]";
          std::string dup;
          if (ok && (words >> dup)) {   // S111 SHOTDIET: `dup` = write repeated guest frames too (hold = 1)
            ok = dup == "dup";
            step.hold = ok ? 1 : 0;
            if (!ok) why = "screenshot_every N LABEL [dup]";
          }
        }
      } else if (cmd == "answer_box") {  // S111 BOOTPROMPT: answer_box ID BUTTON [NOTE...]
        step.op = Op::kAnswerBox;
        int64_t box_id = 0;
        ok = bool(words >> box_id >> step.text) && box_id > 0 && box_id < 0x7FFFFFFF && ParseButtons(step.text, step.pad.buttons) && step.pad.buttons != 0;
        if (ok) {
          step.frames = uint64_t(box_id);
          std::getline(words, step.value);
          const size_t b = step.value.find_first_not_of(" \t");
          step.value = b == std::string::npos ? std::string() : step.value.substr(b);
          ok = ResolveState(path, "msgbox", box_state_idx_, why) && ResolveState(path, "msgbox_text", box_text_idx_, why) &&
               ResolveState(path, "msgbox_kind", box_kind_idx_, why) && ResolveState(path, "msgbox_button", box_cursor_idx_, why);
        } else {
          why = "answer_box ID BUTTON [NOTE]";
        }
      } else if (cmd == "mouse_move" || cmd == "mouse_click" || cmd == "mouse_wheel") {  // S111 MOUSEVERBS: checked here, run as the listener's own events (src/mouse_menu.h Inject)
        step.op = Op::kMouse;
        step.text = cmd;
        step.value = RestOfLine(words);
        mouse_script::Verb checked;
        ok = mouse_script::Parse(cmd, step.value, checked, why);
      } else if (cmd == "screenshot_on_cut") {  // S111 SHOTDIET: screenshot_on_cut [N] PREFIX | off
        step.op = Op::kScreenshotOnCut;
        std::string first;
        ok = bool(words >> first);
        if (ok && first == "off") {
          step.value = "off";
        } else if (ok) {
          char* end = nullptr;
          const long v = std::strtol(first.c_str(), &end, 10);
          if (end && *end == 0) {
            step.frames = uint64_t(v);
            ok = v >= 0 && v <= 60 && bool(words >> step.text);
          } else {
            step.frames = 3, step.text = first;
          }
          if (ok && (step.text.empty() || step.text.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-") != std::string::npos)) {
            ok = false;
            why = "the prefix names files: letters, digits, _ - only";
          }
        }
        if (!ok && why.empty()) why = "screenshot_on_cut [N] PREFIX | screenshot_on_cut off";
      } else if (cmd == "clip_start" || cmd == "clip_stop") {
        step.op = cmd == "clip_start" ? Op::kClipStart : Op::kClipStop;
        words >> step.text;  // clip_stop: optional
        double fps = 60, scale = 1;
        std::string extra;
        if (step.op == Op::kClipStart) {
          ok = !step.text.empty();
          if (ok && (words >> extra)) ok = std::sscanf(extra.c_str(), "%lf", &fps) == 1;
          if (ok && (words >> extra)) ok = std::sscanf(extra.c_str(), "%lf", &scale) == 1;
          // Same checks as the run-time ones (clip::ParseClipArgs), here so a bad route fails at load whatever
          // --wwe2k14_clip_dir is (not after a long boot, and only with clips on).
          if (ok && !clip::ParseClipArgs(step.text, fps, scale, nullptr, &why)) ok = false;
          if (!ok && why.empty()) why = "clip_start NAME [FPS] [SCALE]";
          step.value = fmt::format("{} {}", fps, scale);
        }
      } else if (cmd == "log") {
        step.op = Op::kLog;
        std::getline(words >> std::ws, step.text);
      } else if (scan::IsScanCommand(cmd)) {  // Session 29: scan_* (src/mem_scan.h)
        step.op = Op::kScan;
        step.text = cmd;
        step.value = RestOfLine(words);
        ok = scan::Check(cmd, step.value, why);
      } else if (cmd == "check") {  // Session 29: check TEXT (src/check_prompt.h)
        step.op = Op::kCheck;
        step.text = RestOfLine(words);
        ok = !step.text.empty();
        if (!ok) why = "check TEXT";
      } else if (cmd == "on_fail") {
        step.op = Op::kOnFail;
        ok = bool(words >> step.text) && (step.text == "quit" || step.text == "continue");
      } else if (cmd == "quit") {
        step.op = Op::kQuit;
      } else if (cmd == "home") {  // S110 HOMESTEP: no arguments (docs/research/s110/HOME.md)
        step.op = Op::kHome;
        ok = RestOfLine(words).empty();
        if (!ok) why = "home takes no arguments";
      } else if (cmd == "wm30_fire" || cmd == "wm30_step") {  // S110 FIRELINE: the live `!wm30 fire` / `!wm30 step` through the same owner-tick code
        const wm30_script::Verb verb = cmd == "wm30_fire" ? wm30_script::Verb::kFire : wm30_script::Verb::kStep;
        step.op = verb == wm30_script::Verb::kFire ? Op::kWm30Fire : Op::kWm30Step;
        step.text = RestOfLine(words);
        why = wm30_script::CheckLine(verb, step.text);
        ok = why.empty();
      } else if (cmd == "page") {  // S110 GOTO: page N [back] (a flow record opened through the game's own goto; src/menu_goto.h)
        step.op = Op::kPage;
        uint32_t id = 0;
        bool back = false;
        why = menu_goto::ParseScriptLine(RestOfLine(words), id, back);
        ok = why.empty();
        step.frames = id, step.hold = back ? 1u : 0u;
      } else if (situation::IsVerb(cmd)) {  // S101 lane 161: `passive 1 on`, `passive all off`, `momentum 2 100`, `stock 0 3`, `passive_cpu on`, `bleed 0 3` (dev builds; the text is checked here, served by the owner tick)
        step.op = Op::kDirector;
        step.text = cmd + " " + RestOfLine(words);
        situation::Cmd checked;
        std::string error = situation::Parse(step.text, checked);
        if (error.empty() && checked.verb == situation::Verb::Bleed && !wwe2k14::IsDevBuild()) error = "refused: bleed is a dev-build verb";  // S105 T1 F6: same message as the run-time refusal
        if (error.empty() && checked.verb == situation::Verb::LightsOut && !wwe2k14::IsDevBuild()) error = "refused: lightsout is a dev-build verb";  // S105 SLO3
          if (error.empty() && checked.verb == situation::Verb::State && !wwe2k14::IsDevBuild()) error = "refused: state is a dev-build verb";  // S110 OMGROUTE
          if (error.empty() && checked.verb == situation::Verb::Place && !wwe2k14::IsDevBuild()) error = "refused: place is a dev-build verb";  // S110 PLACE
        ok = error.empty();
        if (!ok) why = error;
      } else if (cmd == "watch_zero") {
        step.op = Op::kWatchZero;
        std::string address;
        ok = bool(words >> address);
        if (ok) {
          char* end = nullptr;
          step.frames = std::strtoull(address.c_str(), &end, 16);
          ok = end == address.c_str() + address.size() && step.frames && step.frames <= 0xFFFFFFFFull;
        }
      } else if (IsGuestWatchCommand(cmd)) {
        step.op = Op::kWatchCmd;
        step.text = cmd;
        step.value = RestOfLine(words);
        GuestWatchArgs parsed;
        ok = ParseGuestWatchCommand(cmd, step.value, parsed, why);
      } else if (cmd == "diag_stage") {  // Session 95 (src/diag.h)
        step.op = Op::kDiagStage;
        step.text = RestOfLine(words);
        ok = !step.text.empty();
      } else if (cmd == "diag_scene") {
        step.op = Op::kDiagScene;
        ok = bool(words >> step.text);
      } else if (cmd == "diag_truth" || cmd == "diag_vertex") {  // one observed frame of the scene (src/diag.h)
        step.op = Op::kDiagCapture;
        step.frames = cmd == "diag_truth" ? diag::kModeTruth : (diag::kModeNumbers | diag::kModeSolo);
        ok = bool(words >> step.text);
      } else if (cmd == "diag_ab") {  // diag_ab NAME VALUE: a setting changed for one in-run A/B (a missing one is skipped)
        step.op = Op::kDiagAb;
        ok = bool(words >> step.text);
        step.value = RestOfLine(words);
        if (step.value == "\"\"") step.value.clear();
      } else if (cmd == "diag_restore") {
        step.op = Op::kDiagRestore;
      } else if (cmd == "label") {
        step.op = Op::kLabel;
        step.text = RestOfLine(words);
        ok = !step.text.empty();
      } else if (cmd == "jump_if_preview_not") {
        // lane 303: jump_if_preview_not ID LABEL: when the last SetSong id (src/music_preview_seen.h) is not ID (or none was seen), continue at the next
        // `label LABEL` further down. The only branch the script language has: forward only, no loops.
        step.op = Op::kJumpPreview;
        ok = bool(words >> step.want) && bool(words >> step.text) && step.want >= 0;
      } else if (cmd == "mark") {
        step.op = Op::kMark;
        ok = OptionalNumber(words, n, -1) && n >= 0 && n <= int64_t{0xFFFFFFFF};
        step.frames = uint64_t(n);
        step.text = RestOfLine(words);
      } else if (cmd == "cvar") {
        step.op = Op::kCvar;
        ok = bool(words >> step.text);
        step.value = RestOfLine(words);
        ok = ok && !step.value.empty();
        if (step.value == "\"\"") step.value.clear();
        step.frames = TimelineValue(step.value);
        // Settings are registered at startup (the GPU plugin's in OnPreSetup), so this is normally final. The step
        // checks again when it runs.
        if (ok && !rex::cvar::GetFlagInfo(step.text)) {
          REXLOG_WARN("[wwe2k14][input] script {} line {}: no setting named '{}' (yet); that step will fail if it "
                      "still doesn't exist when it runs", path, line_number, step.text);
        }
      } else if (cmd == "fail_if_file") {
        step.op = Op::kFailIfFile;
        ok = bool(words >> step.text);
        ToLower(step.text);
      } else if (cmd == "clear_fail_if") {
        step.op = Op::kClearFailIf;
        words >> step.text;  // optional: none = all
        ToLower(step.text);
      } else if (cmd == "wait_state" || cmd == "assert_state" || cmd == "log_state") {
        step.op = cmd == "wait_state" ? Op::kWaitState : cmd == "assert_state" ? Op::kAssertState : Op::kLogState;
        std::string name, value;
        int64_t timeout = 0, hold = 0;
        ok = bool(words >> name);
        if (ok && step.op != Op::kLogState) ok = bool(words >> value) && ParseStateCompare(value, step.compare);
        if (ok && step.op == Op::kWaitState) {
          // Session 10: a trailing 'optional' (after TIMEOUT / HOLD, which keep their defaults when left out): a
          // timeout warns and the script goes on. Taken off first so it is never read as a number.
          std::stringstream numbers;
          {
            std::vector<std::string> rest;
            for (std::string word; words >> word;) rest.push_back(word);
            if (!rest.empty() && rest.back() == "optional") {
              step.optional = true;
              rest.pop_back();
            }
            for (const std::string& word : rest) numbers << word << ' ';
          }
          ok = OptionalNumber(numbers, timeout, 1800) && OptionalNumber(numbers, hold, 2) && timeout > 0 &&
               hold > 0 && hold <= timeout;
          if (std::string extra; ok && (numbers >> extra)) {
            ok = false;
            why = "unexpected '" + extra + "' at the end";
          }
        }
        step.frames = uint64_t(timeout);
        step.hold = uint32_t(hold);
        if (std::string extra; ok && (words >> extra)) {  // e.g. 'assert_state menu 1 600' (assert doesn't wait)
          ok = false;
          why = "unexpected '" + extra + "' at the end";
        }
        if (ok) ok = ResolveState(path, name, step.state, why);
      } else if (cmd == "log_text" || cmd == "wait_text" || cmd == "assert_text") {  // Session 30 (src/screen_text.h)
        step.op = cmd == "log_text" ? Op::kLogText : cmd == "wait_text" ? Op::kWaitText : Op::kAssertText;
        std::string rest;
        std::getline(words >> std::ws, rest);
        while (!rest.empty() && std::isspace((unsigned char)rest.back())) rest.pop_back();
        if (step.op == Op::kLogText) {
          std::stringstream numbers(rest);
          ok = OptionalNumber(numbers, n, 0) && n >= 0 && n <= 200;
          step.frames = uint64_t(n);
        } else {
          // TEXT may hold spaces; wait_text takes [TIMEOUT] [optional] after it. Quotes keep a trailing number in TEXT.
          std::vector<std::string> toks;
          std::stringstream ts(rest);
          for (std::string t; ts >> t;) toks.push_back(t);
          int64_t timeout = 1800;
          if (step.op == Op::kWaitText) {
            if (!toks.empty() && toks.back() == "optional") {
              step.optional = true;
              toks.pop_back();
            }
            if (toks.size() > 1 && !toks.back().empty() &&
                std::all_of(toks.back().begin(), toks.back().end(), [](unsigned char c) { return std::isdigit(c); })) {
              timeout = std::stoll(toks.back());
              toks.pop_back();
            }
          }
          std::string text;
          for (const std::string& t : toks) text += (text.empty() ? "" : " ") + t;
          if (text.size() >= 2 && text.front() == '"' && text.back() == '"') text = text.substr(1, text.size() - 2);
          step.text = text;
          step.frames = uint64_t(timeout);
          ok = !text.empty() && timeout > 0;
          if (text.empty()) why = "needs a TEXT";
        }
      } else if (cmd == "plugin") {  // Session 30 (#4): probe plugins, coverage build (src/probe_plugin.h)
        step.op = Op::kPlugin;
        ok = bool(words >> step.text) && (step.text == "load" || step.text == "reload" || step.text == "unload");
        std::getline(words >> std::ws, step.value);
        while (!step.value.empty() && std::isspace((unsigned char)step.value.back())) step.value.pop_back();
        if (!ok) why = "plugin load [PATH] | reload [PATH] | unload";
      } else if (cmd == "dump_struct") {  // Session 30 (src/structs.h, tools/input_scripts/structs.toml)
        step.op = Op::kDumpStruct;
        std::string name, addr;
        ok = bool(words >> name);
        if (ok && (words >> addr)) {
          uint32_t a = 0;
          ok = game_state_detail::ParseUnsigned(addr.rfind("0x", 0) == 0 || addr.rfind("0X", 0) == 0 ? addr : "0x" + addr, &a) && a;
          step.frames = a;
          if (!ok) why = "ADDR must be a guest address (hex)";
        }
        if (ok && !structs_loaded_) {
          structs_loaded_ = true;
          const std::string file = structs::FindStructsFile(path);
          std::string error;
          if (file.empty() || !structs::Load(file, structs_, error)) {
            REXLOG_WARN("[wwe2k14][input] structs.toml: {}", file.empty() ? "not found" : error);
          }
        }
        if (ok && std::none_of(structs_.begin(), structs_.end(), [&](const structs::Def& d) { return d.name == name; })) {
          ok = false;
          why = "no struct named '" + name + "' in tools/input_scripts/structs.toml";
        }
        step.text = name;
      } else if (cmd == "renderdoc_capture") {  // Session 76; Session 98: optional PATH_TEMPLATE (own file per capture)
        step.op = Op::kRenderDoc;
        std::string rest;
        std::getline(words, rest);
        while (!rest.empty() && (rest.front() == ' ' || rest.front() == '\t')) rest.erase(rest.begin());
        while (!rest.empty() && (rest.back() == ' ' || rest.back() == '\r')) rest.pop_back();
        step.text = rest;
      } else if (cmd == "dump_mem") {  // Session 69: dump_mem PHYS_ADDR LENGTH FILE (guest physical memory to a file)
        step.op = Op::kDumpMem;
        std::string addr, len;
        uint32_t a = 0, n = 0;
        ok = bool(words >> addr >> len) &&
             game_state_detail::ParseUnsigned(addr.rfind("0x", 0) == 0 ? addr : "0x" + addr, &a) &&
             game_state_detail::ParseUnsigned(len, &n) && n > 0 && n <= (64u << 20);
        std::getline(words >> std::ws, step.text);
        while (!step.text.empty() && std::isspace((unsigned char)step.text.back())) step.text.pop_back();
        ok = ok && !step.text.empty();
        step.frames = a;
        step.hold = n;
        if (!ok) why = "dump_mem PHYS_ADDR LENGTH FILE (length up to 64 MB)";
      } else if (cmd == "include") {  // Session 30
        emit = false;
        std::string name;
        std::getline(words >> std::ws, name);
        while (!name.empty() && std::isspace((unsigned char)name.back())) name.pop_back();
        if (name.size() >= 2 && name.front() == '"' && name.back() == '"') name = name.substr(1, name.size() - 2);
        const std::string file = name.empty() ? std::string() : FindIncludeFile(path, name);
        if (name.empty()) {
          ok = false;
          why = "include needs a file name";
        } else if (file.empty()) {
          ok = false;
          why = "no such file beside the script or in tools/input_scripts/nav or tools/input_scripts";
        } else if (depth + 1 > kMaxIncludeDepth) {
          ok = false;
          why = fmt::format("includes nested deeper than {}", kMaxIncludeDepth);
        } else {
          const std::string norm = NormalIncludePath(file);
          if (std::find(include_stack.begin(), include_stack.end(), norm) != include_stack.end()) {
            ok = false;
            why = "include loop: " + file + " is already being included";
          } else {
            std::ifstream sub(file);
            if (!sub) {
              ok = false;
              why = "can't open " + file;
            } else {
              const size_t before = steps_.size();
              include_stack.push_back(norm);
              const int sub_top = depth ? top_line : line_number;
              const std::string sub_origin =
                  depth ? (origin.empty() ? "" : origin + " > ") + fmt::format("{}:{}", file_name, line_number) : "";
              if (!ParseLines(sub, file, depth + 1, sub_top, sub_origin, include_stack)) return false;
              include_stack.pop_back();
              REXLOG_INFO("[wwe2k14][input] script {} line {}: include {} ({} steps)", file_name, line_number, file,
                          steps_.size() - before);
            }
          }
        }
      } else if (cmd == "repeat") {
        emit = false;
        ok = OptionalNumber(words, n, -1) && n >= 0 && n <= kMaxRepeat;
        if (repeat_line) {
          ok = false;
          why = fmt::format("repeat blocks can't be nested (the one at line {} is still open)", repeat_line);
        } else if (ok) {
          repeat_line = line_number;
          repeat_count = n;
          repeat_start = steps_.size();
        }
      } else if (cmd == "end_repeat") {
        emit = false;
        ok = repeat_line != 0;
        if (!ok) why = "no open repeat";
        const size_t body_size = ok ? steps_.size() - repeat_start : 0;
        if (ok && repeat_start + (body_size + 1) * size_t(repeat_count) > kMaxSteps) {
          ok = false;
          why = fmt::format("expands to more than {} steps", kMaxSteps);
        }
        if (ok) {
          std::vector<Step> body(steps_.begin() + repeat_start, steps_.end());
          steps_.erase(steps_.begin() + repeat_start, steps_.end());
          for (int64_t pass = 1; pass <= repeat_count; ++pass) {
            Step log{Op::kLog, depth ? top_line : repeat_line, 0, {}, fmt::format("repeat {}/{}", pass, repeat_count)};
            if (depth) {
              log.sub_line = repeat_line;
              log.origin = (origin.empty() ? "" : origin + " > ") + fmt::format("{}:{}", file_name, repeat_line);
            }
            steps_.push_back(log);
            steps_.insert(steps_.end(), body.begin(), body.end());
          }
          repeat_line = 0;
        }
      } else {
        ok = false;
      }
      if (!ok) {
        parse_error_ = fmt::format("{}line {}: can't parse '{}'{}", depth ? file_name + " " : "", line_number, line,
                                   why.empty() ? "" : " (" + why + ")");
        REXLOG_ERROR("[wwe2k14][input] script {} {}", path, parse_error_);
        steps_.clear();
        return false;
      }
      if (emit) steps_.push_back(step);
    }
    if (repeat_line) {
      parse_error_ = fmt::format("{}line {}: repeat without end_repeat", depth ? file_name + " " : "", repeat_line);
      REXLOG_ERROR("[wwe2k14][input] script {} {}", path, parse_error_);
      steps_.clear();
      return false;
    }
    return true;
  }

  // After the whole script (with its includes) is in steps_: the checks that need all of it.
  bool CheckParsedSteps(const std::string& path) {
    // fail_if_file: at most kMaxFailIfFile patterns armed at once. Steps run strictly in order, so checking here
    // is exact.
    std::vector<std::string> armed;
    for (const Step& step : steps_) {
      if (step.op == Op::kFailIfFile) {
        if (std::find(armed.begin(), armed.end(), step.text) == armed.end()) armed.push_back(step.text);
        if (armed.size() > kMaxFailIfFile) {
          REXLOG_ERROR("[wwe2k14][input] script {} line {}: more than {} fail_if_file patterns armed at once", path,
                       L(step), kMaxFailIfFile);
          steps_.clear();
          return false;
        }
      } else if (step.op == Op::kClearFailIf) {
        if (step.text.empty()) armed.clear();
        else armed.erase(std::remove(armed.begin(), armed.end(), step.text), armed.end());
      }
    }
    // clip_start: one per NAME (after repeat expansion), since a second clip of that name would overwrite the
    // first one's files (or share them with it while it is still finishing).
    std::vector<std::string> clip_names;
    for (const Step& step : steps_) {
      if (step.op != Op::kClipStart) continue;
      if (std::find(clip_names.begin(), clip_names.end(), step.text) != clip_names.end()) {
        REXLOG_ERROR("[wwe2k14][input] script {} line {}: clip_start {}: that NAME is already used by an earlier "
                     "clip_start (one clip per NAME; inside a repeat, put the clip outside it)",
                     path, L(step), step.text);
        steps_.clear();
        return false;
      }
      clip_names.push_back(step.text);
    }
    return true;
  }

  // Runs steps until one has to wait for later frames, or stops at a `cvar` step (cvar_pending_) for OnFrame to
  // apply. Called with mutex_ held.
  void Advance() {
    if (forbidden_hit_) {  // OnFileOpened saw a fail_if_file pattern (and logged it)
      FailAndFinish();
      return;
    }
    while (index_ < steps_.size()) {
      Step& step = steps_[index_];
      if (!step_started_) {
        step_started_ = true;
        FlightOnScriptStep(step.line, int(step.op), step.text);  // no-op unless --wwe2k14_flight_recorder
        press_attempt_ = 0;
        preview_step_calls_ = music_seen::calls.load(std::memory_order_relaxed);
        step_start_frame_ = shot_order::StartFrame(after_shot_, index_, step.op == Op::kWaitFrames, frame_);   // S111 SHOTORDER: a `wait_frames` right after a shot counts from the shot's frame
        preview_seen_ = false;
        tab_phase_ = 0;
        preview_phase_ = 0, preview_cycles_ = 0, preview_cand_ = 0;
        state_hold_ = 0;
        state_frame_valid_ = false;
        if (step.op == Op::kWaitFile) {
          REXLOG_INFO("[wwe2k14][input] line {}: waiting for a file containing '{}' (frame {})", L(step),
                      step.text, frame_);
        }
        if (step.op == Op::kWaitEvent) {  // S110 BUSWAIT
          event_scan_ = event_mark_;  // the wait reads every event after its mark once, from here on (event_wait_core.h Poll)
          REXLOG_INFO("[wwe2k14][input] line {}: waiting for event {} (after bus seq {}, frame {})", L(step), step.text,
                      event_mark_, frame_);
        }
      }
      bool ends_frame = false;   // S111 SHOTORDER: a `screenshot` / `shot` step ends this frame's step loop (the next step runs one frame later, never more)
      switch (step.op) {
        case Op::kWaitFrames:
          if (frame_ - step_start_frame_ < step.frames) return;
          break;
        case Op::kWaitFile: {
          const bool seen = std::any_of(opens_.begin(), opens_.end(), [&](const auto& open) {
            return open.first >= sync_mark_ && open.second.find(step.text) != std::string::npos;
          });
          if (!seen) {
            if (frame_ - step_start_frame_ < step.frames) return;
            if (step.optional) {  // Session 10: wait_file ... optional
              // The sync point stays where the last file was seen, so a later wait_file still counts files that
              // opened during this wait (e.g. M3.PAC when a match skips the entrances this waited for).
              REXLOG_WARN("[wwe2k14][input] line {}: no file containing '{}' opened within {} frames (optional: "
                          "going on, frame {})", L(step), step.text, step.frames, frame_);
              break;
            }
            REXLOG_ERROR("[wwe2k14][input] script FAILED at line {}: no file containing '{}' opened within {} frames",
                         L(step), step.text, step.frames);
            FailAndFinish();
            return;
          }
          REXLOG_INFO("[wwe2k14][input] line {}: saw '{}' after {} frames", L(step), step.text,
                      frame_ - step_start_frame_);
          sync_mark_ = frame_;
          break;
        }
        case Op::kPressUntilFile: {
          // press_attempt_ is reset when the step starts (above); press_t0_ = frame of the current press.
          auto start_press = [&] {
            ++press_attempt_;
            press_t0_ = frame_;
            press_released_ = false;
            pad_ = step.pad;
            ++packet_;
            sync_mark_ = frame_;
          };
          if (press_attempt_ == 0) {
            start_press();
            return;
          }
          if (!press_released_) {
            if (frame_ - press_t0_ < step.hold) return;
            pad_ = {};
            ++packet_;
            press_released_ = true;
          }
          const bool seen = std::any_of(opens_.begin(), opens_.end(), [&](const auto& open) {
            return open.first >= press_t0_ && open.second.find(step.text) != std::string::npos;
          });
          if (!seen) {
            if (frame_ - press_t0_ < step.frames) return;
            if (press_attempt_ < step.tries) {
              REXLOG_WARN("[wwe2k14][input] line {}: no file containing '{}' within {} frames of press {}; "
                          "pressing again (frame {})", L(step), step.text, step.frames, press_attempt_, frame_);
              SaveScreenshot(fmt::format("retry_l{}_{}", Tag(step), press_attempt_));
              start_press();
              return;
            }
            REXLOG_ERROR("[wwe2k14][input] script FAILED at line {}: no file containing '{}' opened after {} presses",
                         L(step), step.text, press_attempt_);
            FailAndFinish();
            return;
          }
          REXLOG_INFO("[wwe2k14][input] line {}: saw '{}' {} frames after press {}", L(step), step.text,
                      frame_ - press_t0_, press_attempt_);
          sync_mark_ = frame_;
          break;
        }
        case Op::kPressUntilText: {
          // Session 77 (P7): press, then after the release look for TEXT on screen once per frame.
          auto start_press = [&] {
            ++press_attempt_;
            press_t0_ = frame_;
            press_released_ = false;
            pad_ = step.pad;
            ++packet_;
            sync_mark_ = frame_;
          };
          if (press_attempt_ == 0) {
            start_press();
            return;
          }
          if (!press_released_) {
            if (frame_ - press_t0_ < step.hold) return;
            pad_ = {};
            ++packet_;
            press_released_ = true;
          }
          const std::string found = screen_text::Find(step.text);
          if (found.empty()) {
            if (frame_ - press_t0_ < step.frames) return;
            if (press_attempt_ < step.tries) {
              REXLOG_WARN("[wwe2k14][input] line {}: '{}' not on screen within {} frames of press {}; pressing again "
                          "(screen text: {}, frame {})", L(step), step.text, step.frames, press_attempt_,
                          screen_text::Joined(), frame_);
              start_press();
              return;
            }
            if (step.optional) {  // Session 98
              REXLOG_WARN("[wwe2k14][input] line {}: '{}' not on screen after {} presses (optional: going on; screen "
                          "text: {}, frame {})", L(step), step.text, press_attempt_, screen_text::Joined(), frame_);
              sync_mark_ = frame_;
              break;
            }
            REXLOG_ERROR("[wwe2k14][input] script FAILED at line {}: '{}' not on screen after {} presses (screen "
                         "text: {})", L(step), step.text, press_attempt_, screen_text::Joined());
            FailWithScreenshot(fmt::format("text_fail_l{}", Tag(step)));
            return;
          }
          REXLOG_INFO("[wwe2k14][input] line {}: '{}' on screen {} frames after press {} ('{}')", L(step), step.text,
                      frame_ - press_t0_, press_attempt_, found);
          sync_mark_ = frame_;
          break;
        }
        case Op::kPressUntilPreview: {
          // lane 303: press, then look at what SetSong was last asked for (src/music_preview_seen.h).
          const auto matches = [&](int32_t id) { return step.want == -2 ? true : step.want < 0 ? (id >= 6001 && id <= 6999) : id == step.want; };
          auto start_press = [&] {
            ++press_attempt_;
            press_t0_ = frame_;
            press_released_ = false;
            preview_press_calls_ = music_seen::calls.load(std::memory_order_relaxed);
            pad_ = step.pad;
            ++packet_;
            sync_mark_ = frame_;
          };
          if (!step.keys.empty()) {
            // Walk mode: each row = MOVE press, settle, PREVIEW key press; the SetSong the preview makes says which row we are on. The editor does
            // NOT call SetSong on a cursor move (run 7208), only when the preview button is pressed; which button is unknown, so the candidates in
            // keys= are tried in turn until one produces a SetSong (kept in preview_key_ for the rest of the script).
            const uint32_t calls = music_seen::calls.load(std::memory_order_relaxed);
            const int32_t id = music_seen::last_id.load(std::memory_order_relaxed);
            auto press = [&](const PadState& p) { pad_ = p; ++packet_; sync_mark_ = frame_; preview_t_ = frame_; };
            auto release = [&] { pad_ = {}; ++packet_; preview_t_ = frame_; };
            const size_t key = preview_key_ >= 0 ? size_t(preview_key_) : preview_cand_ % step.keys.size();
            if (preview_phase_ == 0) {
              if (press_attempt_ >= step.tries) {
                if (step.optional) {
                  REXLOG_WARN("[wwe2k14][input] line {}: SetSong id {} not reached after {} rows (optional: going on; last id {})", L(step), step.want, press_attempt_, id);
                  sync_mark_ = frame_;
                  break;
                }
                REXLOG_ERROR("[wwe2k14][input] script FAILED at line {}: SetSong id {} not reached after {} rows (last id {})", L(step), step.want, press_attempt_, id);
                FailWithScreenshot(fmt::format("preview_fail_l{}", Tag(step)));
                return;
              }
              ++press_attempt_;
              preview_moves_done_ = 1;
              press(step.pad);
              preview_phase_ = 1;
            } else if (preview_phase_ == 1) {
              if (frame_ - preview_t_ >= step.hold) release(), preview_phase_ = preview_moves_done_ < step.moves ? 10 : 2;
            } else if (preview_phase_ == 10) {  // more moves for this row (step=N)
              if (frame_ - preview_t_ >= 8) {
                ++preview_moves_done_;
                press(step.pad);
                preview_phase_ = 1;
              }
            } else if (preview_phase_ == 2) {
              if (frame_ - preview_t_ >= 12) {
                preview_press_calls_ = calls;
                press(step.keys[key]);
                preview_phase_ = 3;
              }
            } else if (preview_phase_ == 3) {
              if (frame_ - preview_t_ >= step.hold) release(), preview_phase_ = 4;
            } else if (preview_phase_ == 4) {
              if (calls != preview_press_calls_) {
                if (preview_key_ < 0) {
                  preview_key_ = int(key);
                  REXLOG_INFO("[wwe2k14][input] line {}: the PREVIEW key is candidate {} (0-based) of keys= (SetSong {} came {} frames after it, row {})", L(step), key, id, frame_ - preview_t_, press_attempt_);
                }
                preview_seen_ = true;
                if (matches(id)) {
                  REXLOG_INFO("[wwe2k14][input] line {}: SetSong id {} reached after {} row(s)", L(step), id, press_attempt_);
                  sync_mark_ = frame_;
                  break;
                }
                if (step.has_exit) {
                  preview_t_ = frame_;
                  preview_phase_ = 7;  // X started a full-entrance preview that covers the menu: dwell, then leave it
                } else {
                  preview_phase_ = 0;
                }
              } else if (frame_ - preview_t_ >= step.frames) {
                if (preview_key_ >= 0) {  // the key is known: the row did not change or the press was lost: move on
                  preview_phase_ = 0;
                } else {
                  REXLOG_WARN("[wwe2k14][input] line {}: no SetSong after candidate key {} (frame {})", L(step), key, frame_);
                  preview_cand_ = (preview_cand_ + 1) % step.keys.size();
                  if (preview_cand_ == 0) ++preview_cycles_;
                  if (preview_cand_ == 0 && step.has_tab && preview_cycles_ % 2 == 1) {  // nothing answered: switch pane
                    press(step.pad2);
                    preview_phase_ = 5;
                  } else if (preview_cycles_ >= 4 && step.optional) {
                    REXLOG_WARN("[wwe2k14][input] line {}: no SetSong from any PREVIEW key candidate (optional: going on; last id {})", L(step), id);
                    sync_mark_ = frame_;
                    break;
                  } else if (preview_cycles_ >= 4) {
                    REXLOG_ERROR("[wwe2k14][input] script FAILED at line {}: none of the {} PREVIEW key candidates produced a SetSong ({} call(s) in this step, last id {})", L(step),
                                 step.keys.size(), calls - preview_step_calls_, id);
                    FailWithScreenshot(fmt::format("preview_fail_l{}", Tag(step)));
                    return;
                  } else {
                    preview_phase_ = 2;
                  }
                }
              }
            } else if (preview_phase_ == 5) {
              if (frame_ - preview_t_ >= step.hold) release(), preview_phase_ = 6;
            } else if (preview_phase_ == 6) {
              if (frame_ - preview_t_ >= 30) preview_phase_ = 2;
            } else if (preview_phase_ == 7) {
              if (frame_ - preview_t_ >= step.dwell) press(step.pad_exit), preview_phase_ = 8;
            } else if (preview_phase_ == 8) {
              if (frame_ - preview_t_ >= step.hold) release(), preview_phase_ = 9;
            } else if (preview_phase_ == 9) {
              if (frame_ - preview_t_ >= 75) preview_phase_ = 0;  // the menu is back
            }
            if (!preview_seen_ && calls != preview_step_calls_) preview_seen_ = true;
            return;
          }
          if (tab_phase_ == 1) {  // the tab key is down
            if (frame_ < tab_until_) return;
            pad_ = {};
            ++packet_;
            tab_phase_ = 2;
            tab_until_ = frame_ + 30;  // the pane switches and builds
            return;
          }
          if (tab_phase_ == 2) {
            if (frame_ < tab_until_) return;
            tab_phase_ = 0;
            start_press();
            return;
          }
          if (press_attempt_ == 0) {
            if (step.if_needed && music_seen::calls.load(std::memory_order_relaxed) != 0 &&
                matches(music_seen::last_id.load(std::memory_order_relaxed))) {
              REXLOG_INFO("[wwe2k14][input] line {}: preview id {} already the last SetSong, no press", L(step),
                          music_seen::last_id.load());
              sync_mark_ = frame_;
              break;
            }
            start_press();
            return;
          }
          if (!press_released_) {
            if (frame_ - press_t0_ < step.hold) return;
            pad_ = {};
            ++packet_;
            press_released_ = true;
          }
          const uint32_t calls = music_seen::calls.load(std::memory_order_relaxed);
          const int32_t id = music_seen::last_id.load(std::memory_order_relaxed);
          const bool called = calls != preview_press_calls_;
          if (calls != preview_step_calls_) preview_seen_ = true;
          if (called && matches(id)) {
            REXLOG_INFO("[wwe2k14][input] line {}: SetSong id {} reached {} frames after press {} ({} SetSong call(s) in this step)", L(step), id,
                        frame_ - press_t0_, press_attempt_, calls - preview_step_calls_);
            sync_mark_ = frame_;
            break;
          }
          // the row changed but is not the wanted one: the next press at once (a few frames for the menu to settle); no SetSong at all: wait INTERVAL
          const uint64_t wait = called ? uint64_t(step.hold) + 3 : step.frames;
          if (frame_ - press_t0_ < wait) return;
          if (press_attempt_ < step.tries) {
            if (!called && press_attempt_ % 10 == 0) {
              REXLOG_WARN("[wwe2k14][input] line {}: no SetSong after press {} ({} call(s) this step, last id {}); pressing again (frame {})", L(step),
                          press_attempt_, calls - preview_step_calls_, id, frame_);
            }
            if (step.has_tab && !preview_seen_ && !called) {  // the music pane is not active: switch pane first
              REXLOG_INFO("[wwe2k14][input] line {}: no SetSong yet: pressing the tab key (press {}, frame {})", L(step), press_attempt_, frame_);
              pad_ = step.pad2;
              ++packet_;
              tab_phase_ = 1;
              tab_until_ = frame_ + 6;
              sync_mark_ = frame_;
              return;
            }
            start_press();
            return;
          }
          if (step.optional) {
            REXLOG_WARN("[wwe2k14][input] line {}: SetSong id {} not reached after {} presses (optional: going on; {} call(s), last id {}, frame {})", L(step),
                        step.want, press_attempt_, calls - preview_step_calls_, id, frame_);
            sync_mark_ = frame_;
            break;
          }
          REXLOG_ERROR("[wwe2k14][input] script FAILED at line {}: SetSong id {} not reached after {} presses ({} call(s) this step, last id {})", L(step),
                       step.want, press_attempt_, calls - preview_step_calls_, id);
          FailWithScreenshot(fmt::format("preview_fail_l{}", Tag(step)));
          return;
        }
        case Op::kPressUntilState: {
          // Session 15 extension (E3): press, then after the release read the state once per frame.
          auto start_press = [&] {
            ++press_attempt_;
            press_t0_ = frame_;
            press_released_ = false;
            pad_ = step.pad;
            ++packet_;
            sync_mark_ = frame_;
          };
          if (press_attempt_ == 0) {
            // Session 30: `if_needed`: already there (a remembered cursor on its target) -> no press at all.
            if (step.if_needed) {
              const GuestState& state0 = states_[step.state];
              uint32_t raw0 = 0;
              if (ReadGuestState(state0, &raw0) && StateMatches(state0, raw0, step.compare)) {
                REXLOG_INFO("[wwe2k14][input] line {}: {} {} already met, no press ({})", L(step), state0.name,
                            step.compare.text, DescribeState(state0, true, raw0));
                sync_mark_ = frame_;
                break;
              }
            }
            start_press();
            return;
          }
          if (!press_released_) {
            if (frame_ - press_t0_ < step.hold) return;
            pad_ = {};
            ++packet_;
            press_released_ = true;
          }
          const GuestState& state = states_[step.state];
          uint32_t raw = 0;
          const bool readable = ReadGuestState(state, &raw);
          const bool met = readable ? StateMatches(state, raw, step.compare) : step.unreadable_ok;
          if (!met) {
            if (frame_ - press_t0_ < step.frames) return;
            if (press_attempt_ < step.tries) {
              REXLOG_WARN("[wwe2k14][input] line {}: {} {} not met within {} frames of press {} ({}); pressing "
                          "again (frame {})", L(step), state.name, step.compare.text, step.frames, press_attempt_,
                          DescribeState(state, readable, raw), frame_);
              start_press();
              return;
            }
            REXLOG_ERROR("[wwe2k14][input] script FAILED at line {}: {} {} not met after {} presses ({})", L(step),
                         state.name, step.compare.text, press_attempt_, DescribeState(state, readable, raw));
            FailAndFinish();
            return;
          }
          REXLOG_INFO("[wwe2k14][input] line {}: {} {} met {} frames after press {} ({})", L(step), state.name,
                      step.compare.text, frame_ - press_t0_, press_attempt_, DescribeState(state, readable, raw));
          sync_mark_ = frame_;
          break;
        }
        case Op::kSet:
          if (!(pad_ == step.pad)) {
            if (!(step.pad == PadState{})) {  // a new input, not a release
              sync_mark_ = frame_;
              event_mark_ = event_wait::Global().Newest();  // S110 BUSWAIT: a bus wait counts events from the last input too
            }
            pad_ = step.pad;
            ++packet_;
          }
          break;
        case Op::kScreenshot:   // S111 SHOTORDER: the request names this step's tick; the step ends the frame's step loop, the next step runs at frame + 1 (shot_order_core.h)
          REXLOG_INFO("[wwe2k14][input] line {}: screenshot '{}' (frame {})", L(step), step.text, frame_);
          SaveScreenshot(step.text);
          ends_frame = true;
          break;
        case Op::kShot:
        case Op::kRecord: {  // S108 SHOT: the host saves the record it draws next (and the host state it lacks), then the usual screenshot of the same frame
          if (step.op == Op::kShot) REXLOG_INFO("[wwe2k14][input] subject shot: {} label {}", step.value, step.text);
          else REXLOG_INFO("[wwe2k14][input] record: label {}", step.text);
          const std::string path = (wwe2k14::RunCaptureDir() / (step.text + ".rsc")).string();
          std::string why;
          if (!wwe2k14::g_record_save_owner || !wwe2k14::g_record_save_owner(path, why, shot_order::WantNow())) {   // S111 SHOTORDER: the record of the same tick as the picture below
            REXLOG_ERROR("[wwe2k14][input] script FAILED at line {}: {} '{}': the scene record cannot be saved: {} (frame {})", L(step), step.op == Op::kShot ? "shot" : "record", step.text,
                         why.empty() ? std::string("no scene host (the stream build has none)") : why, frame_);
            FailWithScreenshot(fmt::format("shot_fail_l{}", Tag(step)));
            return;
          }
          if (step.op == Op::kShot) SaveScreenshot(step.text);
          ends_frame = true;   // S111 SHOTORDER: as `screenshot` (a `record` too: the record is this step's tick, so the step after it runs one frame later)
          break;
        }
        case Op::kScreenshotEvery:  // Session 10: OnFrame takes them while the script runs
          periodic_every_ = step.frames;
          periodic_label_ = step.text;
          periodic_next_ = frame_ + step.frames;
          periodic_count_ = 0;
          periodic_dup_ = step.hold != 0;
          g_last_written_guest_frame.store(~0ull);   // S111 SHOTDIET: each periodic run starts with no frame written
          if (step.frames) {
            REXLOG_INFO("[wwe2k14][input] line {}: screenshot_every {} '{}' (frame {})", L(step), step.frames,
                        step.text, frame_);
          } else {
            REXLOG_INFO("[wwe2k14][input] line {}: screenshot_every 0 (stopped, frame {})", L(step), frame_);
          }
          break;
        case Op::kAnswerBox: {   // S111 BOOTPROMPT: add the row (no frame, no sync mark: the engine answers the box itself, BoxWatch)
          box_answer::Entry row;
          row.id = uint32_t(step.frames), row.buttons = step.pad.buttons, row.button = step.text, row.note = step.value;
          answers_.Add(row);
          REXLOG_INFO("[wwe2k14][input] line {}: answer_box {} {} {}", L(step), row.id, row.button, row.note);
          break;
        }
        case Op::kMouse: {   // S111 MOUSEVERBS: one scripted mouse event into the listener (UI thread); no frame, no sync mark: follow with wait_frames / wait_state
          mouse_script::Verb mv;
          std::string why;
          bool sent = mouse_script::Parse(step.text, step.value, mv, why);
          const mouse_script::InjectFn inject = mouse_script::g_inject.load();
          if (sent && !inject) why = "no mouse listener (the app installs src/mouse_menu.h)", sent = false;
          if (sent) sent = inject(mv, mouse_ptr_, why);
          if (!sent) {
            REXLOG_ERROR("[wwe2k14][input] script FAILED at line {}: {} {}: {} (frame {})", L(step), step.text, step.value, why, frame_);
            FailWithScreenshot(fmt::format("mouse_fail_l{}", Tag(step)));
            return;
          }
          REXLOG_INFO("[wwe2k14][input] line {}: {} {} (frame {})", L(step), step.text, step.value, frame_);
          break;
        }
        case Op::kScreenshotOnCut:   // S111 SHOTDIET: the host reads the watch once per drawn tick (cut_shot.h)
          if (step.value == "off") {
            StopCutShots();
            REXLOG_INFO("[wwe2k14][input] line {}: screenshot_on_cut off (frame {})", L(step), frame_);
          } else if (!wwe2k14::g_record_save_owner) {   // (review) no scene host reads the watch (the stream build: the owner is set only by the stream-free host start, as for `record`): fail, never a silent run with no shots
            REXLOG_ERROR("[wwe2k14][input] script FAILED at line {}: screenshot_on_cut '{}': no scene host (the stream build has none; the watch would never fire) (frame {})", L(step), step.text, frame_);
            FailWithScreenshot(fmt::format("cut_fail_l{}", Tag(step)));
            return;
          } else {
            StartCutShots(uint32_t(step.frames), step.text);
            REXLOG_INFO("[wwe2k14][input] line {}: screenshot_on_cut {} '{}' (frame {}): shots at the frame before each camera cut, the cut and +{} distinct frames", L(step), step.frames, step.text, frame_, step.frames);
          }
          break;
        case Op::kLog:
          REXLOG_INFO("[wwe2k14][input] line {}: {} (frame {})", L(step), step.text, frame_);
          last_log_ = step.text;  // Session 27: for --wwe2k14_input_result
          if (step.text.rfind("scene=", 0) == 0) {   // S103 GT round 3: a route window mark: the renderer's per-role GPU block is cut here (renderer/overlay.h GpuWindowMark)
            const size_t e = step.text.find_first_of(" \t", 6);
            rdr::GpuWindowMark(step.text.substr(6, e == std::string::npos ? std::string::npos : e - 6).c_str());
          }
          break;
        case Op::kScan: {  // Session 29 (src/mem_scan.h): runs here, on the game thread (the frame waits for it)
          std::string error;
          g_frame_time_ignore_next.store(true, std::memory_order_relaxed);  // this pause is not a hitch (bookmark.h)
          if (!scan::Run(step.text, step.value, error)) {
            REXLOG_ERROR("[wwe2k14][input] script FAILED at line {}: {} {}: {}", L(step), step.text, step.value,
                         error);
            FailAndFinish();
            return;
          }
          break;
        }
        case Op::kCheck: {
          // Session 29 (src/check_prompt.h): ask once (press_attempt_ is reset when a step starts), then read the answer
          // once per frame. The timeout is wall clock: fast-forwarded frames would shorten a frame count.
          if (press_attempt_ == 0) {
            press_attempt_ = 1;
            check_t0_ = std::chrono::steady_clock::now();
            if (!check::Ask(step.text, step.line)) {
              REXLOG_WARN("[wwe2k14][check] SKIP line {} (no on-screen overlay in this run, frame {}): {}", L(step),
                          frame_, step.text);
              break;
            }
            REXLOG_INFO("[wwe2k14][check] asking, line {} (frame {}): {}", L(step), frame_, step.text);
            return;
          }
          const double waited =
              std::chrono::duration<double>(std::chrono::steady_clock::now() - check_t0_).count();
          const int verdict = check::Poll();
          if (verdict == check::kNone && waited < double(std::max(1, int(REXCVAR_GET(wwe2k14_check_timeout_s))))) {
            return;
          }
          check::Done();
          if (verdict == check::kFail || verdict == check::kNone) {
            REXLOG_WARN("[wwe2k14][check] {} line {} after {:.1f} s (frame {}): {}", check::VerdictName(verdict),
                        L(step), waited, frame_, step.text);
          } else {
            REXLOG_INFO("[wwe2k14][check] {} line {} after {:.1f} s (frame {}): {}", check::VerdictName(verdict),
                        L(step), waited, frame_, step.text);
          }
          break;
        }
        case Op::kOnFail:
          quit_on_fail_ = step.text == "quit";
          break;
        case Op::kClipStart: {
          REXLOG_INFO("[wwe2k14][input] line {}: clip_start {} {} (frame {})", L(step), step.text, step.value,
                      frame_);
          double fps = 60, scale = 1;
          std::sscanf(step.value.c_str(), "%lf %lf", &fps, &scale);
          if (!clip::g_manager.Start(step.text, fps, scale, frame_)) {
            REXLOG_ERROR("[wwe2k14][input] script FAILED at line {}: clip_start refused", L(step));
            FailAndFinish();
            return;
          }
          break;
        }
        case Op::kClipStop:
          REXLOG_INFO("[wwe2k14][input] line {}: clip_stop {} (frame {})", L(step), step.text, frame_);
          clip::g_manager.StopFromScript(step.text, frame_);
          break;
        case Op::kQuit:
          // In-game clips (src/clip_capture.h): Finish stops a running clip and defers the quit until ffmpeg has
          // finished every clip (up to kClipQuitMaxFrames), as it does for every script end that quits.
          REXLOG_INFO("[wwe2k14][input] line {}: quit (frame {})", L(step), frame_);
          WWE2K14_COVERAGE_MARK(0u, std::string("quit"), frame_);
          Finish(true);
          return;
        case Op::kWatchZero:
          REXLOG_INFO("[wwe2k14][input] line {}: watch_zero 0x{:08X} (frame {})", L(step), uint32_t(step.frames),
                      frame_);
          if (!GuestWatchZero(uint32_t(step.frames))) {
            REXLOG_ERROR("[wwe2k14][input] script FAILED at line {}: watch_zero refused (reason in the [watch] line "
                         "above)", L(step));
            FailAndFinish();
            return;
          }
          break;
        case Op::kPage: {  // S110 GOTO: one request, then the game's own outcome (served, or refused / not served / timed out = FAIL)
          std::string why;
          if (press_attempt_++ == 0) why = menu_goto::Request(uint32_t(step.frames), step.hold != 0, page_ticket_);
          const int outcome = why.empty() ? menu_goto::Poll(page_ticket_, why) : -1;
          if (outcome == 0 && frame_ - step_start_frame_ < menu_goto::kScriptFrames) return;
          if (outcome == 1) {
            REXLOG_INFO("[wwe2k14][input] line {}: page {} served after {} frames (frame {})", L(step), step.frames, frame_ - step_start_frame_, frame_);
            break;
          }
          if (outcome == 0) why = menu_goto::Withdraw() ? "the game thread never took the request (is src/menu_goto.h built in?)" : "no outcome within the line's bound";
          REXLOG_ERROR("[wwe2k14][input] script FAILED at line {}: page {}: {}", L(step), step.frames, why);
          FailAndFinish();
          return;
        }
        case Op::kWm30Fire:    // S110 FIRELINE: one request, then the owner tick's verdict (fired / stepped = go on; busy / refused / failed / not served = FAIL)
        case Op::kWm30Step: {
            const wm30_script::Verb verb = step.op == Op::kWm30Fire ? wm30_script::Verb::kFire : wm30_script::Verb::kStep;
            std::string why;
            if (press_attempt_++ == 0) why = wm30_script::Request(verb, step.text);
            const int outcome = why.empty() ? wm30_script::Poll(verb, frame_ - step_start_frame_, why) : -1;
            if (outcome == 0) return;
            if (outcome == 1) {
              REXLOG_INFO("[wwe2k14][input] line {}: wm30_{} {} -> {} (frame {})", L(step), wm30_script::VerbWord(verb), step.text, why, frame_);
              break;
            }
            REXLOG_ERROR("[wwe2k14][input] script FAILED at line {}: wm30_{} {}: {}", L(step), wm30_script::VerbWord(verb), step.text, why);
            FailAndFinish();
            return;
          }
        case Op::kHome: {  // S110 HOMESTEP: the rules are src/menu_home_core.h; here only the presses (held 6 frames like `press`) and the log
          const bool first = press_attempt_ == 0;
          if (first) {
            press_attempt_ = 1;
            press_released_ = true;
          }
          if (!press_released_) {
            if (frame_ - press_t0_ < 6) return;
            pad_ = {};
            ++packet_;
            press_released_ = true;
            return;  // the game reads this neutral pad for a frame: a B right after a B is then a new press, not one held B
          }
          const menu_home::Decision d = menu_home::Step(frame_, first);
          if (d.act == menu_home::Act::kWait) return;
          if (d.act == menu_home::Act::kDone) {
            REXLOG_INFO("[wwe2k14][menu_home] {} (frame {})", d.log, frame_);
            sync_mark_ = frame_;
            break;
          }
          if (d.act == menu_home::Act::kFail) {
            REXLOG_ERROR("[wwe2k14][menu_home] FAILED: {} (frame {})", d.why, frame_);
            REXLOG_ERROR("[wwe2k14][input] script FAILED at line {}: home: {}", L(step), d.why);
            FailAndFinish();
            return;
          }
          REXLOG_INFO("[wwe2k14][menu_home] {} (frame {})", d.log, frame_);
          pad_ = {};
          pad_.buttons = d.act == menu_home::Act::kPressB ? 0x2000 : d.act == menu_home::Act::kPressA ? 0x1000 : 0x0004;  // B / A / LEFT (ParseButtons names)
          ++packet_;
          press_t0_ = frame_;
          press_released_ = false;
          sync_mark_ = frame_;
          return;
        }
        case Op::kDirector:  // S101 lane 161: queued for the owner tick (the answer and the read-back are `[director]` log lines)
          REXLOG_INFO("[wwe2k14][input] line {}: director {} (frame {})", L(step), step.text, frame_);
          situation::Submit(step.text);
          break;
        case Op::kWatchCmd:
          REXLOG_INFO("[wwe2k14][input] line {}: {} {} (frame {})", L(step), step.text, step.value, frame_);
          if (!RunGuestWatchCommand(step.text, step.value)) {  // watch / snap refused at run time
            REXLOG_ERROR("[wwe2k14][input] script FAILED at line {}: {} refused (reason in the [watch]/[snap] line "
                         "above)", L(step), step.text);
            FailAndFinish();
            return;
          }
          break;
        case Op::kCvar:
          cvar_pending_ = true;
          return;
        case Op::kDiagStage:
          diag::Stage(step.text);
          break;
        case Op::kDiagScene:
          if (!diag::Busy() && !step_diag_started_) {
            step_diag_started_ = true;
            diag::SceneStart(step.text);
            return;
          }
          if (diag::Busy()) return;  // OnFrame advances the scene's state machine
          step_diag_started_ = false;
          break;
        case Op::kDiagCapture:
          if (!diag::Busy() && !step_diag_started_) {
            step_diag_started_ = true;
            diag::CaptureStep(step.text, uint32_t(step.frames));
            if (diag::Busy()) return;
          }
          if (diag::Busy()) return;
          step_diag_started_ = false;
          break;
        case Op::kDiagAb:
          diag::Ab(step.text, step.value);  // (a missing / rejected setting is logged, not a script failure)
          break;
        case Op::kDiagRestore:
          diag::Restore();
          break;
        case Op::kLabel:
          break;
        case Op::kJumpPreview: {
          const int32_t id = music_seen::last_id.load(std::memory_order_relaxed);
          const bool stay = !(music_seen::calls.load(std::memory_order_relaxed) != 0 && id != step.want);  // jump only when a SetSong was seen and it is another id
          REXLOG_INFO("[wwe2k14][input] line {}: last SetSong id {} {} {}: {}", L(step), id, stay ? "==" : "!=", step.want,
                      stay ? "no jump" : "jump to label " + step.text);
          if (!stay) {
            size_t at = index_ + 1;
            while (at < steps_.size() && !(steps_[at].op == Op::kLabel && steps_[at].text == step.text)) ++at;
            if (at >= steps_.size()) {
              REXLOG_ERROR("[wwe2k14][input] script FAILED at line {}: no label '{}' further down", L(step), step.text);
              FailAndFinish();
              return;
            }
            index_ = at;  // the loop's ++index_ then steps past the label
          }
          break;
        }
        case Op::kMark:
          REXLOG_INFO("[wwe2k14][input] mark {}{}{} (frame {})", step.frames, step.text.empty() ? "" : " ",
                      step.text, frame_);
          rex::perf::timeline::Record("mark", uint32_t(step.frames), uint32_t(frame_));
          WWE2K14_COVERAGE_MARK(uint32_t(step.frames), step.text, frame_);
          GuestWatchOnMark(uint32_t(step.frames), step.text, frame_);  // marks.tsv while a watch/snap runs
          ab_flip_anchor::NoteMark(uint32_t(step.frames), uint64_t(frame_));  // S102 M7: --wwe2k14_ab_flip anchor=N (an in-run A/B follows the route's marks, not the absolute frame)
          break;
        case Op::kWaitState: {
          if (state_frame_valid_ && state_frame_ == frame_) return;  // one read per frame (Advance can rerun)
          const GuestState& state = states_[step.state];
          const bool first = !state_frame_valid_;
          state_frame_ = frame_;
          state_frame_valid_ = true;
          uint32_t raw = 0;
          const bool readable = ReadGuestState(state, &raw);
          const bool matches = readable && StateMatches(state, raw, step.compare);
          // Log the first value and every change in whether it matches at once; other value changes at most every
          // kStateLogInterval frames (a running counter such as match_clock would otherwise log every frame).
          const bool differs = readable != state_logged_readable_ || (readable && raw != state_logged_value_);
          if (first || matches != state_logged_match_ || (differs && frame_ - state_log_frame_ >= kStateLogInterval)) {
            REXLOG_INFO("[wwe2k14][input] line {}: wait_state {} {}: {} (frame {})", L(step), state.name,
                        step.compare.text, DescribeState(state, readable, raw), frame_);
            state_logged_readable_ = readable;
            state_logged_value_ = raw;
            state_logged_match_ = matches;
            state_log_frame_ = frame_;
          }
          if (matches) {
            if (++state_hold_ < step.hold) return;
          } else {
            state_hold_ = 0;
            if (frame_ - step_start_frame_ < step.frames) return;
            if (step.optional) {  // Session 10: wait_state ... optional
              REXLOG_WARN("[wwe2k14][input] line {}: wait_state {} {} not reached within {} frames (last: {}; "
                          "optional: going on, frame {})", L(step), state.name, step.compare.text, step.frames,
                          DescribeState(state, readable, raw), frame_);
              break;
            }
            REXLOG_ERROR("[wwe2k14][input] script FAILED at line {}: wait_state {} {} not reached within {} frames "
                         "(last: {})", L(step), state.name, step.compare.text, step.frames,
                         DescribeState(state, readable, raw));
            FailWithScreenshot(fmt::format("state_fail_l{}", Tag(step)));
            return;
          }
          REXLOG_INFO("[wwe2k14][input] line {}: state {} {} reached after {} frames ({}, held {} frames)",
                      L(step), state.name, step.compare.text, frame_ - step_start_frame_,
                      DescribeState(state, true, raw), step.hold);
          break;
        }
        case Op::kWaitEvent: {   // S110 BUSWAIT: the first bus event after the mark that matches (src/event_wait_core.h)
          event_wait::Event ev;
          uint64_t lost = 0;
          // S110 SCENESRC: one scan reads each event once, against the wait and its until clause (step.until.kind "" = none)
          const event_wait::Log::Hit hit =
              event_wait::Global().Poll(event_scan_, step.filter, step.until.kind.empty() ? nullptr : &step.until, ev, lost);
          const bool found = hit == event_wait::Log::Hit::kMatch;
          if (lost) {  // events after the mark this wait never read were dropped from the record: the event may have been among them
            if (step.optional) {
              REXLOG_WARN("[wwe2k14][input] line {}: wait_event {}: {} bus events after the mark were dropped unread (the record keeps the newest "
                          "{}; optional: going on, frame {})", L(step), step.text, lost, event_wait::Log::kRing, frame_);
              if (found) event_mark_ = ev.seq;
              break;
            }
            REXLOG_ERROR("[wwe2k14][input] script FAILED at line {}: wait_event {}: {} bus events after the mark were dropped unread (the record "
                         "keeps the newest {}): the event may have been among them; wait nearer the event (frame {})", L(step), step.text, lost,
                         event_wait::Log::kRing, frame_);
            FailWithScreenshot(fmt::format("event_fail_l{}", Tag(step)));
            return;
          }
          if (found) {
            REXLOG_INFO("[wwe2k14][input] line {}: event {} after {} frames (seq {}, bus frame {}, frame {}): {}", L(step), step.text,
                        frame_ - step_start_frame_, ev.seq, ev.frame, frame_, ev.fields);
            event_mark_ = ev.seq;
            break;
          }
          if (hit == event_wait::Log::Hit::kEnd) {  // S110 SCENESRC: the until event came first: what this waits for can no longer come
            // The mark stays: the ending event is not consumed (a later `wait_event finish` still sees it).
            if (step.optional) {
              REXLOG_WARN("[wwe2k14][input] line {}: wait_event {}: ended by {} after {} frames (seq {}, bus frame {}; optional: going on, "
                          "frame {}): {}", L(step), step.text, step.until.text, frame_ - step_start_frame_, ev.seq, ev.frame, frame_, ev.fields);
              break;
            }
            REXLOG_ERROR("[wwe2k14][input] script FAILED at line {}: wait_event {}: ended by {} after {} frames (seq {}, bus frame {}, frame {}): "
                         "{}", L(step), step.text, step.until.text, frame_ - step_start_frame_, ev.seq, ev.frame, frame_, ev.fields);
            FailWithScreenshot(fmt::format("event_fail_l{}", Tag(step)));
            return;
          }
          if (frame_ - step_start_frame_ < step.frames) return;
          if (step.optional) {
            REXLOG_WARN("[wwe2k14][input] line {}: wait_event {} not seen within {} frames (optional: going on, frame {})", L(step),
                        step.text, step.frames, frame_);
            break;
          }
          REXLOG_ERROR("[wwe2k14][input] script FAILED at line {}: wait_event {} not seen within {} frames ({} bus events since the mark)",
                       L(step), step.text, step.frames, event_wait::Global().Newest() - event_mark_);
          FailWithScreenshot(fmt::format("event_fail_l{}", Tag(step)));
          return;
        }
        case Op::kLogEvent: {   // S110 BUSWAIT: the newest bus event filed under a kind (src/event_wait_core.h Log::Last)
          event_wait::Event ev;
          if (event_wait::Global().Last(step.text, ev)) {
            REXLOG_INFO("[wwe2k14][input] line {}: last event {}: seq {}, bus frame {}: {} (frame {})", L(step), step.text, ev.seq,
                        ev.frame, ev.fields, frame_);
          } else {
            REXLOG_INFO("[wwe2k14][input] line {}: last event {}: none yet (frame {})", L(step), step.text, frame_);
          }
          break;
        }
        case Op::kWaitRender: {   // lane 147: the renderer's ready signal (src/render_signal.h), read directly (no event bus needed)
          const bool failed = step.text == "roster_ready" && wwe2k14::render_signal::Count("roster_failed") > 0;
          if (!failed && wwe2k14::render_signal::Count(step.text) > 0) {
            REXLOG_INFO("[wwe2k14][input] line {}: render {} after {} frames (frame {})", L(step), step.text,
                        frame_ - step_start_frame_, frame_);
            break;
          }
          if (!failed && frame_ - step_start_frame_ < step.frames) return;
          if (step.optional && !failed) {
            REXLOG_WARN("[wwe2k14][input] line {}: wait_event render {} not seen within {} frames (optional: going on, frame {})",
                        L(step), step.text, step.frames, frame_);
            break;
          }
          REXLOG_ERROR("[wwe2k14][input] script FAILED at line {}: wait_event render {} {}", L(step), step.text,
                       failed ? std::string("- the roster build failed (roster_failed)")
                              : fmt::format("not seen within {} frames", step.frames));
          FailWithScreenshot(fmt::format("render_fail_l{}", Tag(step)));
          return;
        }
        case Op::kLogText: {  // Session 30
          REXLOG_INFO("[wwe2k14][input] line {}: screen text: {} (frame {})", L(step), screen_text::Joined(2000),
                      frame_);
          if (step.frames) {
            std::string recent;
            for (const auto& [f, t] : screen_text::Recent(size_t(step.frames))) {
              recent += fmt::format("{}{} @{}", recent.empty() ? "" : " | ", t, f);
            }
            REXLOG_INFO("[wwe2k14][input] line {}: recent text (newest first): {}", L(step), recent);
          }
          break;
        }
        case Op::kPlugin: {  // Session 30 (#4)
          std::string msg;
          if (!WWE2K14_PROBE_COMMAND(step.text, step.value, msg)) {
            REXLOG_ERROR("[wwe2k14][input] script FAILED at line {}: plugin {}: {}", L(step), step.text, msg);
            FailAndFinish();
            return;
          }
          REXLOG_INFO("[wwe2k14][input] line {}: plugin {}: {}", L(step), step.text, msg);
          break;
        }
        case Op::kDumpStruct: {  // Session 30
          for (const structs::Def& d : structs_) {
            if (d.name != step.text) continue;
            const uint32_t addr = step.frames ? uint32_t(step.frames) : structs::BaseAddress(d);
            for (const std::string& line : structs::Dump(d, addr)) {
              REXLOG_INFO("[wwe2k14][input] line {}: {}", L(step), line);
            }
          }
          break;
        }
        case Op::kRenderDoc: {  // Session 76: through renderdoc.dll, loaded by ENABLE_VULKAN_RENDERDOC_CAPTURE=1
#if defined(_WIN32)
          RENDERDOC_API_1_0_0* api = nullptr;
          if (HMODULE m = GetModuleHandleW(L"renderdoc.dll"))
            if (auto get = reinterpret_cast<pRENDERDOC_GetAPI>(GetProcAddress(m, "RENDERDOC_GetAPI")))
              get(eRENDERDOC_API_Version_1_0_0, reinterpret_cast<void**>(&api));
          if (api) {
            // Session 98: a path template per capture (RenderDoc appends _frameN.rdc); else its default name, which can
            // repeat within a minute and overwrite.
            if (!step.text.empty()) api->SetLogFilePathTemplate(step.text.c_str());
            api->TriggerCapture();
            REXLOG_INFO("[wwe2k14][input] line {}: RenderDoc captures the next frame (frame {}){}{}", L(step), frame_,
                        step.text.empty() ? "" : " -> ", step.text);
          } else {
            REXLOG_WARN("[wwe2k14][input] line {}: renderdoc_capture: RenderDoc is not attached", L(step));
          }
#endif
          break;
        }
        case Op::kDumpMem: {  // Session 69
          const auto* p = REX_KERNEL_MEMORY()->TranslatePhysical<const uint8_t*>(uint32_t(step.frames));
          std::FILE* f = std::fopen(step.text.c_str(), "wb");
          const size_t n = f ? std::fwrite(p, 1, step.hold, f) : 0;
          if (f) std::fclose(f);
          REXLOG_INFO("[wwe2k14][input] line {}: dump_mem 0x{:08X} {} bytes -> {} ({})", L(step), uint32_t(step.frames),
                      step.hold, step.text, n == step.hold ? "ok" : "FAILED");
          break;
        }
        case Op::kWaitText:
        case Op::kAssertText: {  // Session 30
          const std::string found = screen_text::Find(step.text);
          if (step.op == Op::kAssertText) {
            if (found.empty()) {
              REXLOG_ERROR("[wwe2k14][input] script FAILED at line {}: assert_text '{}' not on screen (screen text: "
                           "{}, frame {})", L(step), step.text, screen_text::Joined(), frame_);
              FailWithScreenshot(fmt::format("text_fail_l{}", Tag(step)));
              return;
            }
            REXLOG_INFO("[wwe2k14][input] line {}: assert_text '{}' ok ('{}', frame {})", L(step), step.text, found,
                        frame_);
            break;
          }
          if (found.empty()) {
            if (frame_ - step_start_frame_ < step.frames) return;
            if (step.optional) {
              REXLOG_WARN("[wwe2k14][input] line {}: wait_text '{}' not on screen within {} frames (screen text: {}; "
                          "optional: going on, frame {})", L(step), step.text, step.frames, screen_text::Joined(),
                          frame_);
              break;
            }
            REXLOG_ERROR("[wwe2k14][input] script FAILED at line {}: wait_text '{}' not on screen within {} frames "
                         "(screen text: {})", L(step), step.text, step.frames, screen_text::Joined());
            FailWithScreenshot(fmt::format("text_fail_l{}", Tag(step)));
            return;
          }
          REXLOG_INFO("[wwe2k14][input] line {}: text '{}' on screen after {} frames ('{}')", L(step), step.text,
                      frame_ - step_start_frame_, found);
          sync_mark_ = frame_;
          break;
        }
        case Op::kAssertState:
        case Op::kLogState: {
          const GuestState& state = states_[step.state];
          uint32_t raw = 0;
          const bool readable = ReadGuestState(state, &raw);
          if (step.op == Op::kLogState) {
            REXLOG_INFO("[wwe2k14][input] line {}: state {} = {} (frame {})", L(step), state.name,
                        DescribeState(state, readable, raw), frame_);
            break;
          }
          if (!readable || !StateMatches(state, raw, step.compare)) {
            REXLOG_ERROR("[wwe2k14][input] script FAILED at line {}: assert_state {} {} (is {}, frame {})", L(step),
                         state.name, step.compare.text, DescribeState(state, readable, raw), frame_);
            FailWithScreenshot(fmt::format("state_fail_l{}", Tag(step)));
            return;
          }
          REXLOG_INFO("[wwe2k14][input] line {}: assert_state {} {} ok ({}, frame {})", L(step), state.name,
                      step.compare.text, DescribeState(state, true, raw), frame_);
          break;
        }
        case Op::kFailIfFile:
          if (std::find(forbidden_.begin(), forbidden_.end(), step.text) == forbidden_.end()) {
            forbidden_.push_back(step.text);
          }
          REXLOG_INFO("[wwe2k14][input] line {}: fail_if_file '{}' armed (frame {})", L(step), step.text, frame_);
          break;
        case Op::kClearFailIf:
          if (step.text.empty()) {
            forbidden_.clear();
          } else {
            forbidden_.erase(std::remove(forbidden_.begin(), forbidden_.end(), step.text), forbidden_.end());
          }
          REXLOG_INFO("[wwe2k14][input] line {}: clear_fail_if {} (frame {})", L(step),
                      step.text.empty() ? std::string("(all)") : "'" + step.text + "'", frame_);
          break;
      }
      ++index_;
      step_started_ = false;
      if (ends_frame) {   // S111 SHOTORDER
        shot_order::Ended(after_shot_, index_, frame_);
        return;
      }
    }
    REXLOG_INFO("[wwe2k14][input] script finished at frame {}; real controller active again", frame_);
    Finish(false);
  }

  // One key-down / key-up event (XINPUT_KEYSTROKE flags 1 / 2) for the first button or trigger whose state
  // differs from what the keystroke reader has been told so far. Called with mutex_ held.
  bool NextKeystroke(uint16_t& virtual_key, uint16_t& key_flags) {
    static constexpr std::pair<uint16_t, uint16_t> kButtonKeys[] = {
        {0x1000, 0x5800}, {0x2000, 0x5801}, {0x4000, 0x5802}, {0x8000, 0x5803},  // A B X Y
        {0x0200, 0x5804}, {0x0100, 0x5805},                                      // RB LB
        {0x0001, 0x5810}, {0x0002, 0x5811}, {0x0004, 0x5812}, {0x0008, 0x5813},  // dpad up down left right
        {0x0010, 0x5814}, {0x0020, 0x5815}, {0x0040, 0x5816}, {0x0080, 0x5817}};  // start back LS RS
    for (const auto& [mask, key] : kButtonKeys) {
      const bool is = pad_.buttons & mask;
      if (bool(keystroke_view_.buttons & mask) != is) {
        keystroke_view_.buttons ^= mask;
        virtual_key = key;
        key_flags = is ? 1 : 2;
        return true;
      }
    }
    constexpr uint8_t kTriggerThreshold = 30;  // XINPUT_GAMEPAD_TRIGGER_THRESHOLD
    for (auto [now, seen, key] : {std::tuple{pad_.lt, &keystroke_view_.lt, uint16_t(0x5806)},
                                  std::tuple{pad_.rt, &keystroke_view_.rt, uint16_t(0x5807)}}) {
      if ((now > kTriggerThreshold) != (*seen > kTriggerThreshold)) {
        *seen = now;
        virtual_key = key;
        key_flags = now > kTriggerThreshold ? 1 : 2;
        return true;
      }
    }
    return false;
  }

  // S111 BOOTPROMPT: once per guest frame, under mutex_, before the step runs. Reads the box (states msgbox / msgbox_text; msgbox_kind /
  // msgbox_button only while a listed box waits), asks the pure core (src/box_answer_core.h) and does what it says. A press is made only on an
  // idle pad and released only if the pad is still ours (no input of the script since: packet_ unchanged); sync_mark_ and event_mark_ are
  // never touched, so wait_file's open count and the bus waits see the run as without the answer.
  void BoxWatch() {
    if (answers_.Empty()) return;
    uint32_t st = 0, id = 0;
    const bool ok = ReadGuestState(states_[box_state_idx_], &st) && ReadGuestState(states_[box_text_idx_], &id);
    box_answer::Choice choice;
    if (ok && st == box_answer::kBoxWaiting && answers_.Listed(id))
      choice.readable = ReadGuestState(states_[box_kind_idx_], &choice.kind) && ReadGuestState(states_[box_cursor_idx_], &choice.cursor);
    const box_answer::Act a = answers_.Tick(frame_, ok, st, id, pad_ == PadState{}, choice);
    if (a.kind == box_answer::Act::kPress) {
      pad_ = PadState{};
      pad_.buttons = a.buttons;
      ++packet_;
      box_packet_ = packet_;
    } else if (a.kind == box_answer::Act::kRelease && packet_ == box_packet_ && pad_.buttons == a.buttons) {
      pad_ = PadState{};
      ++packet_;
    }
    if (!a.log.empty()) {
      if (a.warn) REXLOG_WARN("[wwe2k14][input] {}", a.log);
      else REXLOG_INFO("[wwe2k14][input] {}", a.log);
    }
  }

  // Session 27: a script failure (every "script FAILED" path) = remember it for --wwe2k14_input_result, then end.
  void FailAndFinish() {
    failed_ = true;
    batch_failed_ = true;  // Session 29: live batches
    // S110: a failed script still closes its coverage window, so what the run recorded (the window, icalls.tsv) is written
    // (run 1 of S110 failed at its last line and left an empty coverage folder).
    WWE2K14_COVERAGE_MARK(0u, std::string("fail"), frame_);
    // S106 0a: the policy (route's on_fail, --wwe2k14_input_fail_quit, live batch, diag hold) is read before Finish clears live_running_
    Finish(QuitOnScriptFail(ScriptFailState{quit_on_fail_, REXCVAR_GET(wwe2k14_input_fail_quit), live_running_, diag::On() && diag::Hold(), !REXCVAR_GET(wwe2k14_live).empty()}));
  }

  // Session 27: --wwe2k14_input_result=FILE: one line when the script ends, for a program that started the game with
  // a script (the launcher's logo import): "ok<TAB>LAST LOG TEXT" or "failed<TAB>line N<TAB>LAST LOG TEXT" (the last
  // `log` step before the end names the stage). Written once per run.
  void WriteResult() {
    const std::string path = REXCVAR_GET(wwe2k14_input_result);
    if (path.empty() || result_written_) return;
    result_written_ = true;
    const int line = index_ < steps_.size() ? steps_[index_].line : (steps_.empty() ? 0 : steps_.back().line);
    if (std::FILE* f = std::fopen(path.c_str(), "wb")) {
      const std::string text = failed_ ? fmt::format("failed\tline {}\t{}\n", line, last_log_)
                                       : fmt::format("ok\t{}\n", last_log_);
      std::fwrite(text.data(), 1, text.size(), f);
      std::fclose(f);
    }
    REXLOG_INFO("[wwe2k14][input] result {} (line {}, last log '{}') -> {}", failed_ ? "failed" : "ok", line,
                last_log_, path);
  }

  void Finish(bool quit) {
    // Session 95 review (F2): a diagnostic arm on the phone never hard-quits (the process exit would beat the activity's
    // poll and strand the chain); a failed route leaves hang.txt for the activity instead.
    if (diag::On()) {
      if (failed_) diag::RouteFailed(last_log_);
      if (diag::Hold()) quit = false;
    }
    WriteResult();
    active_ = false;
    check::Done();  // Session 29: a script that ends (or fails) takes its question off the screen
    if (live_running_) {  // Session 29: the live batch has ended (src/live_control.h reads it through LiveStatus)
      live_running_ = false;
      live_end_frame_ = frame_;
      live_failed_ = batch_failed_;
      REXLOG_INFO("[wwe2k14][live] batch {} {} at frame {} ({} frames)", live_batch_, batch_failed_ ? "FAILED" : "done",
                  frame_, frame_ - live_start_frame_);
    }
    periodic_every_ = 0;  // Session 10: screenshot_every ends with the script
    StopCutShots();       // S111 SHOTDIET: so does screenshot_on_cut
    if (const uint64_t dropped = shot_policy::g_write_gate.dropped.exchange(0))   // S111 SHOTDIET review N2: the run's total of shots dropped at the write cap, never silent
      REXLOG_WARN("[shot] {} screenshot(s) dropped: {} writes in flight", (unsigned long long)dropped, shot_policy::kMaxWrites);
    pad_ = {};
    keystroke_view_ = {};
    forbidden_.clear();
    forbidden_hit_ = false;
    ++packet_;
    // In-game clips (src/clip_capture.h; nothing runs while --wwe2k14_clip_dir is empty): every script end stops a
    // running clip, and a quit (`quit` or an on_fail quit) waits in OnFrame until each clip has finished (its json
    // written, ffmpeg done), at most kClipQuitMaxFrames. Without clips in flight the quit is immediate, as before.
    clip::g_manager.Stop(frame_, quit ? "script quits" : "script ended");
    if (quit && g_clips_in_flight.load() > 0) {
      REXLOG_INFO("[wwe2k14][input] quit waits for {} clip(s) to finish (frame {})", g_clips_in_flight.load(),
                  frame_);
      fail_quit_pending_ = true;
      fail_quit_frame_ = frame_;
      fail_quit_max_ = kClipQuitMaxFrames;
      return;
    }
    // Session 18: also for screenshots still being written (PNG encoding is slower than BMP; fast-forwarded runs
    // reach the quit a few ms after the last screenshot: run 1387 left two .png.part files). At most
    // kFailQuitMaxFrames; none in flight = quit at once, as before.
    if (quit && (g_screenshots_in_flight.load() > 0 || g_live_pictures_in_flight.load() > 0)) {  // (S100: and the new renderer's named pictures)
      REXLOG_INFO("[wwe2k14][input] quit waits for {} screenshot(s) to be written (frame {})",
                  g_screenshots_in_flight.load(), frame_);
      fail_quit_pending_ = true;
      fail_quit_frame_ = frame_;
      fail_quit_max_ = kFailQuitMaxFrames;
      return;
    }
    if (quit) case_script::TakeAndWait(failed_, "route quit");  // S101: every game run saves its black box (a case zip; ring on only)
    if (quit && g_request_quit) g_request_quit();
  }

  // A script failure that saves a screenshot first (wait_state / assert_state). With on_fail quit the quit is
  // deferred to OnFrame until the screenshot is written: quitting at once races the BMP write against the
  // process's hard exit (run 247 won by 8 ms at 720p; a 4K BMP is 9x larger).
  void FailWithScreenshot(const std::string& label) {
    failed_ = true;  // Session 27: --wwe2k14_input_result
    batch_failed_ = true;  // Session 29: live batches
    SaveScreenshot(label);
    // S106 0a: same policy as FailAndFinish (script_fail_policy.h)
    const bool quit = QuitOnScriptFail(ScriptFailState{quit_on_fail_, REXCVAR_GET(wwe2k14_input_fail_quit), live_running_, diag::On() && diag::Hold(), !REXCVAR_GET(wwe2k14_live).empty()});
    Finish(false);  // also stops a running clip; OnFrame then waits for it too
    if (quit) {
      fail_quit_pending_ = true;
      fail_quit_frame_ = frame_;
      fail_quit_max_ = g_clips_in_flight.load() > 0 ? kClipQuitMaxFrames : kFailQuitMaxFrames;
    }
  }

  // Recording: a `wait_frames` for the time since the last change, then a `set` with the new state.
  void Record(const PadState& pad) {
    // Ignore tiny stick jitter so recordings stay readable.
    auto close_to = [](int16_t a, int16_t b) { return std::abs(int(a) - int(b)) < 2048; };
    if (pad.buttons == recorded_.buttons && pad.lt == recorded_.lt && pad.rt == recorded_.rt &&
        close_to(pad.lx, recorded_.lx) && close_to(pad.ly, recorded_.ly) && close_to(pad.rx, recorded_.rx) &&
        close_to(pad.ry, recorded_.ry)) {
      return;
    }
    FlushRecordWait();
    recorded_ = pad;
    std::fprintf(record_file_, "set 0x%04X %u %u %d %d %d %d\n", pad.buttons, pad.lt, pad.rt, pad.lx, pad.ly,
                 pad.rx, pad.ry);
    std::fflush(record_file_);
  }

  void FlushRecordWait() {
    if (frame_ > record_frame_) std::fprintf(record_file_, "wait_frames %llu\n",
                                             static_cast<unsigned long long>(frame_ - record_frame_));
    record_frame_ = frame_;
  }

  std::mutex mutex_;
  std::mutex trace_mutex_;
  std::vector<std::string> traced_;
  uint64_t frame_ = 0;
  // Replay.
  bool active_ = false;
  std::vector<Step> steps_;
  size_t index_ = 0;
  bool step_started_ = false;
  uint64_t step_start_frame_ = 0;
  uint64_t page_ticket_ = 0;  // S110 GOTO: the `page` line's request (menu_goto_core.h Request / Poll)
  bool quit_on_fail_ = true;
  bool failed_ = false, result_written_ = false;  // Session 27: --wwe2k14_input_result
  std::string last_log_;
  PadState pad_;
  uint32_t packet_ = 1;
  PadState keystroke_view_;                                // pad state as last reported via keystrokes
  std::vector<std::pair<uint64_t, std::string>> opens_;    // (frame, lowercase path) while a script runs
  uint64_t sync_mark_ = 0;  // wait_file counts opens from here: the last input or the last wait_file
  uint64_t event_mark_ = 0;  // S110 BUSWAIT: wait_event counts bus events after this seq: the last input, the last matched wait_event
  uint64_t event_scan_ = 0;  // S110 BUSWAIT review: the running wait_event has read every bus event up to this seq (starts at event_mark_)
  uint32_t preview_step_calls_ = 0, preview_press_calls_ = 0;  // lane 303 press_until_preview: SetSong call counts at the step / press start
  bool preview_seen_ = false;                                   // ... a SetSong came during this step (the music pane is active)
  int preview_phase_ = 0, preview_cycles_ = 0;                 // ... walk mode: 0 press MOVE, 1 MOVE held, 2 settle, 3 key held, 4 wait for SetSong, 5 tab held, 6 after tab
  size_t preview_cand_ = 0;
  int preview_key_ = -1;                                        // ... the candidate key that produced a SetSong (kept across steps)
  uint64_t preview_t_ = 0;
  uint32_t preview_moves_done_ = 0;
  int tab_phase_ = 0;                                           // ... 0 none, 1 tab key held, 2 waiting after it
  uint64_t tab_until_ = 0;
  uint32_t press_attempt_ = 0;   // press_until_file: presses made so far in the current step
  uint64_t press_t0_ = 0;        // press_until_file: frame of the current press
  bool press_released_ = false;  // press_until_file: the current press's HOLD has ended
  bool cvar_pending_ = false;            // Advance stopped at a `cvar` step for OnFrame to apply
  bool step_diag_started_ = false;       // Session 95: a diag_scene is running
  shot_order::AfterShot after_shot_;     // S111 SHOTORDER: set when a `screenshot` / `shot` step ended its frame; read once by the next step's start
  uint64_t periodic_every_ = 0;          // Session 10: screenshot_every interval (0 = off)
  uint64_t periodic_next_ = 0;           // ... frame of the next one
  uint32_t periodic_count_ = 0;          // ... taken so far (label suffix)
  bool periodic_dup_ = false;            // S111 SHOTDIET: `dup`: repeated guest frames are written too
  std::string periodic_label_;           // ... label
  std::vector<std::string> forbidden_;   // armed fail_if_file patterns (lowercase)
  bool forbidden_hit_ = false;           // a forbidden file was opened; the next frame applies on_fail
  std::vector<GuestState> states_;       // states the script uses (states.toml entries + inline chains)
  mouse_script::Pointer mouse_ptr_;      // S111 MOUSEVERBS: the script's own pointer (a click with no X Y uses the last point)
  box_answer::Answerer answers_;         // S111 BOOTPROMPT: the `answer_box` table (BoxWatch)
  size_t box_state_idx_ = 0, box_text_idx_ = 0;  // ... its states (msgbox, msgbox_text, msgbox_kind, msgbox_button), resolved by the verb's parse
  size_t box_kind_idx_ = 0, box_cursor_idx_ = 0;
  uint32_t box_packet_ = 0;              // packet_ of the answer's press (released only while the pad is still that press)
  bool states_loaded_ = false;           // states.toml has been read (only when a script names a state)
  uint32_t state_hold_ = 0;              // wait_state: consecutive matching frames so far
  uint64_t state_frame_ = 0;             // wait_state: frame of the last read
  bool state_frame_valid_ = false;       // wait_state: a read has happened in the current step
  bool state_logged_readable_ = false;   // wait_state: what the last value log line showed (change logging)
  uint32_t state_logged_value_ = 0;
  bool state_logged_match_ = false;
  uint64_t state_log_frame_ = 0;         // wait_state: frame of the last value log line
  bool fail_quit_pending_ = false;       // FailWithScreenshot under on_fail quit: OnFrame quits when it's written
  uint64_t fail_quit_frame_ = 0;         // (also a quit waiting for in-game clips to finish: Finish)
  uint64_t fail_quit_max_ = kFailQuitMaxFrames;  // most frames that quit waits
  std::string parse_error_;              // Session 29: why the last Parse failed (for a live batch's reply)
  std::chrono::steady_clock::time_point check_t0_;  // Session 29: `check` asked at
  bool batch_failed_ = false;            // Session 29: the current script (or live batch) failed
  uint64_t live_batch_ = 0;              // Session 29: number of the latest live batch (0 = none yet)
  bool live_running_ = false;            // ... it has not ended yet
  bool live_failed_ = false;             // ... it ended with a failure (or a stop)
  uint64_t live_start_frame_ = 0, live_end_frame_ = 0;
  // Recording.
  std::FILE* record_file_ = nullptr;
  bool structs_loaded_ = false;                // Session 30: dump_struct (structs.toml, loaded at the first use)
  std::vector<structs::Def> structs_;
  bool record_states_loaded_ = false;          // Session 30: RecordStates
  std::vector<GuestState> record_states_;
  std::vector<uint64_t> record_values_;
  PadState recorded_;
  uint64_t record_frame_ = 0;
};

inline InputScript g_input_script;

// Session 33 (photo mode, src\photo_mode.h): sees player 1's pad after everything above and may change it (an idle
// pad for the game while the pad drives the camera). Null = nothing.
inline void (*g_pad_filter)(rex::input::X_INPUT_STATE* state) = nullptr;
// Session 55 (src\keyboard_typing.h): the key typed on the PC keyboard, pressed on the game's on-screen keyboard. Null =
// nothing.
inline void (*g_typing_pad_filter)(rex::input::X_INPUT_STATE* state) = nullptr;
// Session 67 (src\mouse_menu.h): the mouse's UP / DOWN / A in the list menus. Null = nothing.
inline void (*g_mouse_pad_filter)(rex::input::X_INPUT_STATE* state) = nullptr;
// Session 76 (src\keyboard_player.h): the player the keyboard (and so the mouse) is, 0 = player 1: the mouse's presses
// go to that player's reads.
inline std::atomic<int> g_mouse_user{0};
// Session 76 (src\keyboard_player.h): every player's reads on the title screen (who pressed Start becomes player 1).
// Null = nothing.
inline void (*g_title_pad_filter)(uint32_t user, rex::input::X_INPUT_STATE* state) = nullptr;
// Lane 291 (src/music_picker.h): while the USER PLAYLIST song picker is open it takes player 1's pad (the game gets an idle one). Runs
// after every filter above. Null = nothing.
inline void (*g_picker_pad_filter)(rex::input::X_INPUT_STATE* state) = nullptr;
// Lane 291: true while the game's text 50303 (the Dashboard hint of USER PLAYLIST) should be answered with our words (gfx_menu.h text hook).
inline bool (*g_music_hint_on)() = nullptr;
// Session 67 (src\mouse_menu.h): each text id the game's text manager looks up, with the caller (GetString hook in
// src\gfx_menu.h): the button legend's icons. Null = nothing.
inline void (*g_text_fetch_observer)(uint32_t id, uint32_t lr) = nullptr;
// Session 33: photo mode's per-frame step (VdSwap, kernel_overrides.h). Null = nothing.
inline void (*g_photo_frame_hook)(uint8_t* base) = nullptr;
// S114 PADVIS: the Android menu touch's mode step (src/touch_padvis.h OnFrame, VdSwap). Null = nothing (never set off Android).
inline void (*g_touch_frame_hook)(uint64_t frame) = nullptr;
// Session 34: the 30 Years of WrestleMania jump's per-frame step (src/wm30_jump.h, VdSwap). Null = nothing.
inline void (*g_wm30_frame_hook)(uint64_t frame) = nullptr;
// Session 57: exact readback in the create modes (src/create_readback.h, VdSwap). Null = nothing.
inline void (*g_readback_frame_hook)(uint64_t frame) = nullptr;
// Session 58: the session timeline for problem reports (src/session_log.h, VdSwap). Null = nothing.
inline void (*g_session_frame_hook)(uint64_t frame) = nullptr;
// Session 58: the same, told of every file the game opens (kernel_overrides.h LogFileOpen). Null = nothing.
inline void (*g_readback_file_hook)(const std::string& path, uint64_t frame) = nullptr;
// Session 57: no skipped draws during the in-game loads (src/load_pipeline_wait.h, VdSwap). Null = nothing.
inline void (*g_pipeline_wait_frame_hook)(uint64_t frame) = nullptr;

// The host pad filters (keyboard player on the title, photo mode, typing, the menu mouse) on one XamInputGetState
// answer.
inline void ApplyPadFilters(uint32_t user_index, uint32_t flags, ppc_ptr_t<rex::input::X_INPUT_STATE> state,
                            uint32_t result) {
  if (g_title_pad_filter && result == 0 && state && (!(flags & 0xFF) || (flags & 0x01)))
    g_title_pad_filter(user_index & 0xFF, &*state);
  if (g_pad_filter && result == 0 && state && ((user_index & 0xFF) == 0 || (user_index & 0xFF) == 0xFF) &&
      (!(flags & 0xFF) || (flags & 0x01)))
    g_pad_filter(&*state);
  if (g_typing_pad_filter && result == 0 && state && ((user_index & 0xFF) == 0 || (user_index & 0xFF) == 0xFF) &&
      (!(flags & 0xFF) || (flags & 0x01)))
    g_typing_pad_filter(&*state);
  // Session 76: the mouse is the keyboard's player (player 1 unless the keyboard is a player of its own).
  const uint32_t mouse_user = uint32_t(g_mouse_user.load(std::memory_order_relaxed));
  if (g_mouse_pad_filter && result == 0 && state &&
      ((user_index & 0xFF) == mouse_user || (mouse_user == 0 && (user_index & 0xFF) == 0xFF)) &&
      (!(flags & 0xFF) || (flags & 0x01)))
    g_mouse_pad_filter(&*state);
  if (g_picker_pad_filter && result == 0 && state && ((user_index & 0xFF) == 0 || (user_index & 0xFF) == 0xFF) &&
      (!(flags & 0xFF) || (flags & 0x01)))
    g_picker_pad_filter(&*state);
}

inline uint32_t XamInputGetStateOverride(uint32_t user_index, uint32_t flags,
                                         ppc_ptr_t<rex::input::X_INPUT_STATE> state) {
  // Session 77: the filters are part of what the game sees without a replay, so a v2 recording holds the filtered
  // state and its playback (which does not call this lambda) skips them: the playback host's keyboard, mouse or
  // photo mode cannot change replayed input. A v1 recording (before Session 77, recorded before the filters) still
  // gets them on playback, as when it was checked.
  const uint32_t result = replay::g_replay.State(user_index, flags, state, [&] {
    const uint32_t r = g_input_script.GetState(user_index, flags, state);
    ApplyPadFilters(user_index, flags, state, r);
    return r;
  });
  if (replay::g_replay.FiltersOnPlayback()) ApplyPadFilters(user_index, flags, state, result);
  return result;
}

inline uint32_t XamInputGetCapabilitiesOverride(uint32_t user_index, uint32_t flags,
                                                ppc_ptr_t<rex::input::X_INPUT_CAPABILITIES> caps) {
  return replay::g_replay.Caps(user_index, flags, caps,
                               [&] { return g_input_script.GetCapabilities(user_index, flags, caps); });
}

inline uint32_t XamInputGetKeystrokeExOverride(mapped_u32 user_index_ptr, uint32_t flags,
                                               ppc_ptr_t<rex::input::X_INPUT_KEYSTROKE> keystroke) {
  const uint32_t result = replay::g_replay.Keystroke(user_index_ptr, flags, keystroke,
                                                     [&] { return g_input_script.GetKeystroke(user_index_ptr, flags, keystroke); });
  // Lane 291 / 292 (review S2): while the USER PLAYLIST picker is open the game reads the pad through keystrokes too (its menus step on
  // them): the SDK's call ran (its key state stays current), and the game is told there is nothing, so the picker's A / B / D-pad do not
  // also move the menu underneath. Counted, the number is in the picker's close line.
  if (user_index_ptr) {
    const uint32_t user = uint32_t(*user_index_ptr) & 0xFF;
    if (user == 0 || user == 0xFF) {
      if (music_picker::PickerIsOpen()) {
        music_picker::g_keystrokes_while_open.fetch_add(1, std::memory_order_relaxed);
        return kXamEmpty;
      }
      // Just closed (SF2): the A / B that closed it is still down; the game would read its KEYDOWN / REPEAT keystrokes (a re-open loop, or
      // backing out of the editor). The latch is cleared by XamInputGetState seeing the buttons released.
      if (result == 0 && keystroke && music_picker::LatchBlocksKeystroke(uint16_t(keystroke->flags), uint16_t(keystroke->virtual_key))) return kXamEmpty;
    }
  }
  return result;
}

}  // namespace wwe2k14

// hooks: input_script.hooks.cpp
