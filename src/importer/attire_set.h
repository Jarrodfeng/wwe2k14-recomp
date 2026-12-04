// S112 ATTIRES (Jarrod, 2026-12-03 22:0x: an imported superstar carries up to 15 attires like the stock wrestlers, and each may have an entrance
// attire from its own .pac). The ONE shape the importer core (lane ATTCORE: the card, the pack build, the game side) and the importer window (lane
// ATTUI: the ATTIRES window in src\assets\view\ui_importer.cpp) share. Pure std. Fixed by the main session so both lanes build side by side:
// a lane that needs more adds it in its own files, never by changing these fields.
#pragma once

#include <string>
#include <vector>

namespace importer {

// Jarrod first asked 15; the game names a model id x 100 + attire x 10 + kind (one digit for the attire: sub_822C2B20 +48, the entrance pre-reader
// sub_827E5528 +158, S112 ATTCORE), so a character has at most 10. Jarrod (2026-12-03 22:3x): "Attires cap is 10, uncapping is more work and I've
// already updated playtesters on this change".
constexpr int kMaxAttires = 10;

// One row of the ATTIRES window: column 1 = the ring attire, column 2 = the entrance attire.
struct AttireSource {
  std::string ring;      // the picked .pac (or .zip) path, as CHOOSE .ZIP OR .PAC gives it today; row 0's ring is the card's main source
  std::string entrance;  // a separately picked .pac whose model is this row's ENTRANCE attire; "" = none picked
  bool ring_has_entrance = false;  // the ring pac carries its own entrance attire (InspectSource's has_entrance); used when `entrance` is ""
  std::string name;  // S112 ATTIRENAME: the name the game's attire select shows for rows 1.. ("" = "Attire N"; attire_card.h CleanName / DefaultName)
};

// Row 0 always exists (the ring attire every card has); rows 1.. are the added attires, at most kMaxAttires in all.
using AttireList = std::vector<AttireSource>;

inline bool CanAddAttire(const AttireList& l) { return static_cast<int>(l.size()) < kMaxAttires; }

}  // namespace importer
