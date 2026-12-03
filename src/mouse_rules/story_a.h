// story_a: this family's adapters / constants (pure: the host unit compiles it) and, inside #ifndef WWE2K14_MOUSE_RULES_HOST, its SDK code (S114 MOUSECORE).
#pragma once

#include <cstdint>

// S114 SMALLS (docs\research\s114\SMALLS.md): Create-a-Story's cutscene CHOICE overlay O (vtable 0x82058410, unit 12159, ctor
// sub_82A3A7B8), shown over a scene in story playback. O is its own input mixin (row +20, count +24, wrap +28, on +32). sub_82A39698
// opens a choice: the choice set at +232, the option count in +24, the input on (slot 6), the mode +224 = 1; the generic move steps
// the row; the accept (slot 22 sub_82A3A6C0) sets +228 = 1, which the story's script reads (sub_82A39478); sub_82A39620 resets it
// (mode 0, count 0). The caption mode is +224 = 2 with the input off (sub_82A3AB08). Option k is element 41 + k of the layout [O+468]
// (sub_82A392B8 stores 41 / 42 / 43 at O+1040..; the draw sub_82A3B098 sets option k's text there and colours the cursor's). The
// mouse reaches it in sequence 9 through src\mouse_story_choice.h (the gate's "choice up" exception).
namespace wwe2k14::mouse_story_a {
constexpr uint32_t kChoiceVtable = 0x82058410, kChoiceLayout = 468, kChoiceMode = 224, kChoiceRows = 24, kChoiceAnswered = 228;
constexpr uint32_t kChoiceModeShown = 1;
constexpr uint64_t kChoiceModes = 1ull << kChoiceModeShown;
constexpr int32_t kChoiceFirst = 41;
}  // namespace wwe2k14::mouse_story_a
