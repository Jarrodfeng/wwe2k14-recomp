// wwe2k14 launcher - Create-a-Logo import (Session 25 item 1). No UI code here.
//
// The player picks PNGs; the launcher backs up the save and writes each picture straight into a free slot of the Create-a-Logo save,
// as the game saves its own logos (S113 LOGOWRITE, logo_write.h: the game's sums computed, the file read back and checked as the game
// checks it, the backup put back on a failure). No game run. Format: docs\systems\save_logos.md.
//
// Backups live in %LOCALAPPDATA%\wwe2k14-launcher\backups\YYYYMMDD_HHMMSS\ (the last 10 are kept).
//
// S113 ANDLOGO: everything without a Windows API is in logo_save_core.h / logo_write.h (the phone launcher imports logos with them); this
// file keeps the PC's backup folder and the wrappers the PC page calls (logos.inc).

#pragma once

#include "launcher_core.h"
#include "logo_save_core.h"
#include "logo_write.h"
// Needs stb_image.h (stbi_zlib_decode_buffer, stbi_load_from_memory) included before this header (launcher_main.cpp does, once, with
// the implementation; including it again here would compile the implementation twice).

namespace launcher {

inline fs::path BackupRoot() { return LocalDataDir() / "backups"; }
// The backups of the save folder `title_dir` (empty: all), newest first.
inline std::vector<Backup> ListBackups(const fs::path& title_dir = {}) { return ListBackupsIn(BackupRoot(), title_dir); }
// Copies title_dir to a new dated backup and keeps the newest 10. Returns "" or the reason it failed.
inline std::string MakeBackup(const fs::path& title_dir, const std::string& why, fs::path* made = nullptr) {
  return MakeBackupIn(BackupRoot(), title_dir, why, made);
}
// Puts a backup back (a "before restore" backup first, then a byte-for-byte check). The game must be closed.
inline std::string RestoreBackup(const Backup& b, const fs::path& title_dir) { return RestoreBackupIn(BackupRoot(), b, title_dir); }

}  // namespace launcher
