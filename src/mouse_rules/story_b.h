// story_b: this family's adapters / constants (pure: the host unit compiles it) and, inside #ifndef WWE2K14_MOUSE_RULES_HOST, its SDK code (S114 MOUSECORE).
// S114 MS_STORY_B / STORYREST (docs\research\s114\MS_STORY_B.md, STORYREST.md): Create-a-Story casting / match editing. Its group /
// record pages use the core's group form (Cells::group): the MATCH CONDITIONS page (unit 12265) is the fixed record 276 (no adapter);
// the casting editor (12246) picks its group at run time through src\mouse_rules\story_groups.h (the story group adapters).
#pragma once

#include "story_groups.h"
