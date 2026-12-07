// S115 save slots: turn a TEST copy of a user-data mirror into a slotted one, with the launchers' own core (src\launcher\save_slots_core.h),
// so a game check can start on a save folder that holds slots: the save in ROOT moves into slot 1 (MigrateIfNeeded, byte-checked), then
// --empty N makes an empty slot N and --active N makes slot N the active one. Never point it at a real save: tools\save\slots_make_test.ps1
// refuses any ROOT outside out\.
#include <cstdio>
#include <cstdlib>
#include <string>

#include "launcher/save_slots_core.h"

int main(int argc, char** argv) {
  if (argc < 2) {
    std::fprintf(stderr, "usage: slots_make_test ROOT [--empty N] [--active N]\n");
    return 2;
  }
  const std::filesystem::path root = std::filesystem::u8path(argv[1]);
  int empty = 0, active = 0;
  for (int i = 2; i + 1 < argc; i += 2) {
    const std::string a = argv[i];
    if (a == "--empty") empty = std::atoi(argv[i + 1]);
    else if (a == "--active") active = std::atoi(argv[i + 1]);
    else return std::fprintf(stderr, "unknown option %s\n", a.c_str()), 2;
  }
  std::string e = saveslots::MigrateIfNeeded(root);
  if (!e.empty()) return std::fprintf(stderr, "migrate: %s\n", e.c_str()), 1;
  if (empty) {
    e = saveslots::NewEmpty(root, empty, "Check slot " + std::to_string(empty));
    if (!e.empty()) return std::fprintf(stderr, "new empty %d: %s\n", empty, e.c_str()), 1;
  }
  if (active) {
    e = saveslots::SetActive(root, active);
    if (!e.empty()) return std::fprintf(stderr, "set active %d: %s\n", active, e.c_str()), 1;
  }
  for (const saveslots::SlotInfo& s : saveslots::List(root))
    if (s.exists) std::printf("slot %d: %s (save: %s)%s\n", s.index, s.name.c_str(), s.has_save ? "yes" : "no", s.index == saveslots::Active(root) ? "  ACTIVE" : "");
  return 0;
}
