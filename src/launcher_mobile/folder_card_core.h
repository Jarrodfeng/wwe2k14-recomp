// wwe2k14 phone launcher, S112 FOLDERPOP (docs\research\s112\FOLDERPOP.md; Jarrod: "a pop up over the home page that clearly explains
// the requirements for setting the folder and why"). The folder card's rules, no ImGui: whether the card shows over HOME and which
// buttons it carries, from the files folder's state (UserFolder.java through platform::GetUserFolder) and the launcher's own flags.
// The card and SAVES' WHERE YOUR FILES ARE group drive the same calls (App::ChangeFolder: "pick" / "continue" / "skip"); the card is the
// notice, not a second flow. Drawn by App::DrawCard (Card::kFolder); checked by tools\tests\folder_card_test.cpp.
#pragma once

#include <string>

namespace folder_card {

struct State {
  std::string state;        // platform::UserFolder::state: "app", or "migrate" (a 0.5.x shared folder waits to be copied in)
  bool resume = false;      // platform::UserFolder::resume: a copy was started and can continue as it is
  bool busy = false;        // App::folder_busy_: a ChangeUserFolder has not answered (the picker is open or the copy runs)
  bool later = false;       // App::folder_later_: NOT NOW this launch (the card returns next launch, and when PLAY is refused)
  bool skip_armed = false;  // App::skip_armed_: START FRESH tapped once (the second tap skips the copy)
  bool declined = false;    // platform::UserFolder::declined not empty: START FRESH left the 0.5.x folder on record (UserFolder.java)
};

struct Plan {
  bool show = false;             // the card is up over HOME (modal)
  bool enabled = false;          // the folder buttons take taps (off while a change has not answered)
  const char* primary = "";      // the first button's words
  const char* primary_how = "";  // its ChangeUserFolder how
  bool pick_again = false;       // CHOOSE THE FOLDER AGAIN under CONTINUE (the grant may be gone, or the wrong folder was picked)
  const char* fresh = "";        // START FRESH, armed: TAP AGAIN TO START FRESH (ChangeUserFolder "skip")
  bool copy_later = false;       // SAVES' COPY MY OLD FILES (ChangeUserFolder "later"): START FRESH left the old folder on record
};

// A fresh install (no 0.5.x folder) is state "app": no card. NOT NOW hides it for this launch only. S112 FOLDERPOP review (the coordinator:
// a mistaken START FRESH never costs the old files): after START FRESH the state is "app" (no card again), and SAVES keeps COPY MY OLD
// FILES while the old folder is on record (the record ends when a copy of it commits).
inline Plan Decide(const State& s) {
  Plan p;
  if (s.state != "migrate") {
    p.copy_later = s.declined;
    p.enabled = s.declined && !s.busy;
    return p;
  }
  if (s.later) return p;
  p.show = true;
  p.enabled = !s.busy;
  p.primary = s.resume ? "CONTINUE COPYING MY FILES" : "CHOOSE FOLDER";
  p.primary_how = s.resume ? "continue" : "pick";
  p.pick_again = s.resume;
  p.fresh = s.skip_armed ? "TAP AGAIN TO START FRESH" : "START FRESH";
  return p;
}

}  // namespace folder_card
