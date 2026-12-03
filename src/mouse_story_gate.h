// wwe2k14 - S111 FIXSTORY: the mouse inside Create-A-Story, which runs in the in-game sequence. docs\research\s111\FIXSTORY.md.
//
// Create-A-Story's editor runs in sequence 9 (CCutSceneStartupSequence 11, then CGameMainSequence 9: docs\systems\creation_suite.md
// section 1) under a placeholder match card of game mode 4 (the story mode word G+18576, G = 0x8376AAF4: src\scene_stage_logic.h). The
// mouse layers took sequence 9 for a match and refused everything there ("never in a match"), so the story editor's widgets and its
// message box (the "Welcome to Create-A-Story!" SKIP TUTORIAL / TUTORIAL list) took no hover, no click and no right click.
// The rule here: sequence 9 holds the mouse UNLESS the game is running its Create-A-Story editor, read from the editor's own objects
// (S111 FIXSTORY review: the structure, not a recent input fill, which a message box or a story widget filling in a story-mode MATCH
// would also give):
//   - the story program P (vtable 0x82057BD0, ctor sub_82A19C20) is the scene manager's listener: its base ctor sub_8231A710 stores P
//     at [0x836F2E58] + 5432 + 20, its base dtor sub_8231A758 clears that word again;
//   - P is in state 1 (P+4; its update sub_82A19D58: 0 waits for the story root, 1 runs the story object, 2 / 3 finish and delete P
//     and the root, and write the exit word the in-game end reads to go on to a match or the menus);
//   - its story object Q = P+12 (vtable 0x820585B0, ctor sub_82A3EAF8) was built in an editor mode: Q+28 = the mode word
//     [0x839295C0] at P's state 1 (sub_82A19890): 0 = NEW (sub_8225E620: the editor, sub_82A3E498), 1 = EDIT (sub_8225E690, the
//     edit child sub_82A4DAB0). Mode 2, the playback after a story's match (sub_827AEDD8, sub_827BA758), is not the creator: held;
//   - the in-game flow's current state is a scene state (class vtable 0x82032AB8, ids 23..27, ctor sub_827BDE80; the in-game flow
//     F = [0x8376A970], set by sub_8276D410, cleared by sub_8276D488; F+4 = its state, SetState sub_827A9AE0): the editor's stage
//     holds in state 23, the match-load state. Every gameplay state (12 the running match, 2 / 3 / 4 / 6 / 21 ...) is another class,
//     so a story program the scene manager builds DURING a match (the mid-match scene path sub_82738060 creates the manager R in a
//     gameplay state, and its part init sub_8231A978 builds P when G+18576 == 4) never opens the gate;
//   - and the game mode word is story (4).
// S114 SMALLS: one exception outside the editor: the story's cutscene CHOICE overlay waiting for a pick (src\mouse_story_choice.h:
// a menu over a scene, the main session's decision 2026-12-02 23:19) lets the mouse act in sequence 9 too (Editor::choice_up).
// The in-match pause keeps its own path (src\mouse_menu.h PauseHasMouse, src\mouse_ingame.h).
// Users: src\mouse_menu.h MouseTaken (the listener's entry), src\mouse_creation.h On (the creation families), src\ui_box_recorder.h
// Active (the draw recorder). One log line each time the answer changes in sequence 9.
// The pure part (core::) is unit-tested in tools\input_scripts\mouse_story_unit.cpp; WWE_MOUSE_STORY_GATE_CORE_ONLY leaves out the game part.
#pragma once

#include <atomic>
#include <cstdint>

#include "mouse_story_choice.h"  // S114 SMALLS: the cutscene choice overlay (its game part follows this file's CORE_ONLY switch)

namespace wwe2k14::mouse_story_gate {

namespace core {

constexpr uint32_t kSequenceInGame = 9;
constexpr uint32_t kGameModeStory = 4;
constexpr uint32_t kProgramVtable = 0x82057BD0;  // the story program P (sub_82A19C20 +2C)
constexpr uint32_t kProgramRunsStory = 1;        // P+4: state 1 runs the story object (sub_82A19D58)
constexpr uint32_t kStoryVtable = 0x820585B0;    // the story object Q (sub_82A3EAF8 +3C)
constexpr uint32_t kStoryModeLastEditor = 1;     // Q+28: 0 NEW, 1 EDIT; 2 = playback (not the creator)
constexpr uint32_t kSceneStateVtable = 0x82032AB8;  // the in-game flow's scene states 23..27 (sub_827BDE80 +2C)

// What the gate reads of the game (0 / ~0 where an object is absent).
struct Editor {
  uint32_t game_mode = 0;     // G+18576
  uint32_t program_vt = 0;    // [P], P = [[0x836F2E58] + 5452]
  uint32_t program_state = 0; // P+4
  uint32_t story_vt = 0;      // [Q], Q = P+12
  uint32_t story_mode = ~0u;  // Q+28
  uint32_t flow_state_vt = 0; // [S], S = [[0x8376A970] + 4], the in-game flow's current state
  uint32_t flow_state_id = 0; // S+4 (for the log)
  bool choice_up = false;     // S114 SMALLS: the story's cutscene choice overlay waits for a pick (mouse_story_choice::ChoiceUp)
};

// The Create-A-Story editor runs: its program runs its story object, built in an editor mode, in the story game mode, while the
// in-game flow is in a scene state (never a gameplay state).
inline bool EditorRuns(const Editor& e) {
  return e.game_mode == kGameModeStory && e.flow_state_vt == kSceneStateVtable && e.program_vt == kProgramVtable &&
         e.program_state == kProgramRunsStory && e.story_vt == kStoryVtable && e.story_mode <= kStoryModeLastEditor;
}

// The mouse stays out: sequence `seq` is the in-game one, the Create-A-Story editor does not run and no cutscene choice waits.
inline bool MatchHoldsMouse(uint32_t seq, const Editor& e) {
  return seq == kSequenceInGame && !EditorRuns(e) && !e.choice_up;
}

}  // namespace core

}  // namespace wwe2k14::mouse_story_gate

#ifndef WWE_MOUSE_STORY_GATE_CORE_ONLY

#include <rex/logging.h>

#include "mouse_hit.h"  // Word (the page-checked guest read)

namespace wwe2k14::mouse_story_gate {

constexpr uint32_t kSequenceManagerPtr = 0x839400F8, kSequenceIdOffset = 48;
constexpr uint32_t kGameModeWord = 0x8376AAF4 + 18576;  // G+18576 (src\scene_stage_logic.h kG / kGameMode)
constexpr uint32_t kSceneRootPtr = 0x836F2E58;          // the scene manager R (sub_8230F390)
constexpr uint32_t kListenerOffset = 5432 + 20;         // R + 5432 (sub_8231C2B8) + 20: the listener P (sub_8231A710)
constexpr uint32_t kProgramState = 4, kProgramStory = 12, kStoryMode = 28;
constexpr uint32_t kInGameFlowPtr = 0x8376A970, kFlowState = 4, kFlowStateId = 4;  // sub_8276D410; SetState sub_827A9AE0 +5C

// The current sequence's id (9 = in game, 75 = the main menu), 0 if none.
inline uint32_t SequenceId() {
  const uint32_t mgr = mouse_hit::Word(kSequenceManagerPtr), seq = mgr ? mouse_hit::Word(mgr) : 0;
  return seq ? mouse_hit::Word(seq + kSequenceIdOffset) : 0;
}

// Any thread: the editor's words (page-checked reads; an object being deleted reads as absent or not in state 1).
inline core::Editor ReadEditor() {
  core::Editor e;
  e.choice_up = mouse_story_choice::ChoiceUp();
  e.game_mode = mouse_hit::Word(kGameModeWord);
  const uint32_t F = mouse_hit::Word(kInGameFlowPtr), S = F ? mouse_hit::Word(F + kFlowState) : 0;
  if (S) e.flow_state_vt = mouse_hit::Word(S), e.flow_state_id = mouse_hit::Word(S + kFlowStateId);
  const uint32_t R = mouse_hit::Word(kSceneRootPtr), P = R ? mouse_hit::Word(R + kListenerOffset) : 0;
  if (!P) return e;
  e.program_vt = mouse_hit::Word(P), e.program_state = mouse_hit::Word(P + kProgramState);
  const uint32_t Q = mouse_hit::Word(P + kProgramStory);
  if (!Q) return e;
  e.story_vt = mouse_hit::Word(Q), e.story_mode = mouse_hit::Word(Q + kStoryMode);
  return e;
}

// Any thread: the mouse stays out (a match); false in the front end and while the Create-A-Story editor runs.
inline bool MatchHoldsMouse() {
  const uint32_t seq = SequenceId();
  if (seq != core::kSequenceInGame) return false;
  const core::Editor e = ReadEditor();
  const bool holds = core::MatchHoldsMouse(seq, e);
  static std::atomic<int> s_last{-1};
  if (s_last.exchange(holds ? 1 : 0) != (holds ? 1 : 0))
    REXLOG_INFO("[wwe2k14][mouse] sequence 9: {} (game mode {}, flow state {:08X} id {}, story program {:08X} state {}, story "
                "object {:08X} mode {})",
                holds         ? "the mouse is held (a match)"
                : e.choice_up ? "Create-A-Story cutscene choice: the mouse acts"
                              : "Create-A-Story editor: the mouse acts",
                e.game_mode, e.flow_state_vt,
                int32_t(e.flow_state_id), e.program_vt, e.program_state, e.story_vt, int32_t(e.story_mode));
  return holds;
}

}  // namespace wwe2k14::mouse_story_gate

#endif  // WWE_MOUSE_STORY_GATE_CORE_ONLY
