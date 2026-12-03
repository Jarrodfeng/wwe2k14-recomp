// wwe2k14 launcher - S113 LOGOSLOTS-F (docs\research\s113\LOGOSLOTS_F.md): what both launchers do with the logo slot setting
// (logo_slots_setting.h) besides the flag: the save as a game at that count sees it, and the one-time backup before the first run at more
// slots than the save's logo file holds. The import that grows a full file is logo_write.h WriteLogosSafely (grow_to).
// Included by logo_write.h after logo_save_core.h (which needs stb_image before it).
#pragma once

#include <string>
#include <vector>

#include "logo_save_core.h"

namespace launcher {

inline constexpr const char* kLogoSlotsBackupWhy = "before 100 logo slots";

// The save as a game started at `setting` slots sees it: a readable save whose logo file holds fewer slots gets free slots up to the
// setting (the game pads a short file in memory the same way, LOGOSLOTS family A), so the grid, the free count and PlanLogoJobs see them.
// The file grows only when a picture goes into one of them (WriteLogosSafely's grow_to); file_slots keeps the file's own count.
inline LogoSave WithLogoSlots(LogoSave s, int setting) {
  const int want = LogoSlotsSetting(setting);
  if (s.error.empty() && int(s.slots.size()) < want) s.slots.resize(size_t(want));
  return s;
}

// Before a game run at `run_slots` slots on the save `s` (ReadLogoSave, pixels not needed): when that save's logo file holds fewer slots,
// the whole save is backed up under `root` with the label kLogoSlotsBackupWhy, once (not again while this save's newest backup is that
// one). The game's next logo save at that count writes every slot, and an older version of the recomp or a 360 cannot open the grown file
// (LOGOSLOTS-A: the boot reader copies it unbounded). "" or the reason the backup failed; `made` = a backup was made.
inline std::string BackupBeforeLogoSlots(const fs::path& root, const LogoSave& s, int run_slots, bool* made = nullptr) {
  if (made) *made = false;
  const int run = LogoSlotsSetting(run_slots);
  if (run <= kLogoSlots) return "";  // (a run at the game's 20 reads every file the launcher or the game makes at 20)
  if (!s.logos_file || !s.error.empty() || s.file_slots >= run) return "";
  const std::vector<Backup> mine = ListBackupsIn(root, s.title_dir);
  const std::string why = kLogoSlotsBackupWhy;
  if (!mine.empty() && mine.front().label.size() >= why.size() &&
      mine.front().label.compare(mine.front().label.size() - why.size(), why.size(), why) == 0)
    return "";
  const std::string e = MakeBackupIn(root, s.title_dir, why);
  if (made) *made = e.empty();
  return e;
}

inline std::string BackupBeforeLogoSlots(const fs::path& root, const fs::path& user_root, int run_slots, bool* made = nullptr) {
  return BackupBeforeLogoSlots(root, ReadLogoSave(user_root, false), run_slots, made);
}

// LOGOSLOTS-F review (the main session's rule, 2026-12-02): the count a game run on the save under `user_root` takes. `asked` = the highest
// count its command line asks for (LogoSlotsHighestInArgs). The run takes at least the logo file's own count: at 20 the game cannot open a
// grown file (LOGOSLOTS-A: it reads past it at boot), so a reset setting, a fresh launcher or a lower value typed in Extra flags never
// starts it at 20 with one. A run at more slots than the file holds first makes BackupBeforeLogoSlots's backup; when that fails the run
// takes the file's own 20 (the file stays as it is, the next start tries again), never an unprotected growth.
struct LogoSlotsRun {
  int slots = kLogoSlots;  // the run's --wwe2k14_logo_slots
  bool backed_up = false;  // the "before 100 logo slots" backup was made now
  std::string note;        // one line for the player when the run does not take what was asked ("" = as asked)
};
inline LogoSlotsRun PrepareLogoSlotsRun(const fs::path& backup_root, const fs::path& user_root, int asked) {
  LogoSlotsRun r;
  r.slots = LogoSlotsSetting(asked);
  const LogoSave s = ReadLogoSave(user_root, false);
  const int file = s.logos_file && s.error.empty() ? s.file_slots : 0;
  if (file > kLogoSlots && r.slots < kLogoSlotsMax)
    r.slots = kLogoSlotsMax, r.note = "Logo slots at 100: your logo file has " + std::to_string(file) + " slots, which the game at 20 cannot open.";
  const std::string e = BackupBeforeLogoSlots(backup_root, s, r.slots, &r.backed_up);
  if (e.empty()) return r;
  if (file <= kLogoSlots) r.slots = kLogoSlots, r.note = "Logo slots stay at 20 this time: the backup could not be made (" + e + ").";
  else r.note = "The backup before 100 logo slots could not be made (" + e + "); your logo file has " + std::to_string(file) + " slots, so the game takes 100.";
  return r;
}

}  // namespace launcher
