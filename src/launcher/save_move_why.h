// wwe2k14 launcher - S115 SAVEMOVEFAIL (docs\research\s115\SAVEMOVEFAIL.md): why Windows refused to move the save into its slot, in words
// the player can act on. The move (save_slots_core.h detail::FinishMigration) renames each save item into slots\.NN.migrating. Windows
// refuses a folder rename with ERROR_ACCESS_DENIED while any program holds a file or a folder INSIDE that folder open, whatever share mode
// it used (measured on scratch folders for the note: a file open for read, read + write, read + write + delete, and a change watcher on a
// subfolder all refused it; a watcher on the moved folder itself or on its parent did not). Defender's Controlled folder access refuses
// changes in Documents to an app that is not on its allow list. Windows only (the registry); the unit is
// tools\launcher\s115_tests\save_slots_pc_test.cpp.
#pragma once

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <string>
#include <system_error>

#pragma comment(lib, "advapi32.lib")  // RegGetValueW

namespace saveslots::pc {

// Defender's Controlled folder access as Windows has it set: 1 = on (it blocks), 0 = off or never set, 2..6 = audit or disk-only modes
// (they do not block a rename in Documents), -1 = the setting could not be read. A Group Policy value wins over the Windows Security
// switch. Read only; these keys are readable without admin (Everyone: read, on the PC the note was written on).
inline int ControlledFolderAccess() {
  DWORD v = 0, size = sizeof(v);
  if (RegGetValueW(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Policies\\Microsoft\\Windows Defender\\Windows Defender Exploit Guard\\Controlled Folder Access",
                   L"EnableControlledFolderAccess", RRF_RT_REG_DWORD, nullptr, &v, &size) == ERROR_SUCCESS)
    return int(v);
  v = 0, size = sizeof(v);
  const LSTATUS r = RegGetValueW(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Microsoft\\Windows Defender\\Windows Defender Exploit Guard\\Controlled Folder Access",
                                 L"EnableControlledFolderAccess", RRF_RT_REG_DWORD, nullptr, &v, &size);
  if (r == ERROR_SUCCESS) return int(v);
  return r == ERROR_FILE_NOT_FOUND ? 0 : -1;  // (no key or no value: never switched on)
}

// What the launcher adds to a failed move's message ("" = nothing to add: not a refusal by Windows). `ec`: the rename's error
// (saveslots::MigrateIfNeeded's move_error); `game_running`: a game exe runs now (launcher_system.h GameRunning); `cfa`:
// ControlledFolderAccess().
inline std::string MoveFailHelp(const std::error_code& ec, bool game_running, int cfa) {
  if (!ec || ec.category() != std::system_category()) return "";
  const int v = ec.value();
  if (v != ERROR_ACCESS_DENIED && v != ERROR_SHARING_VIOLATION && v != ERROR_LOCK_VIOLATION) return "";
  if (game_running) return "WWE 2K14 is running and has your save open: close the game, then TRY AGAIN.";
  const std::string open =
      "Windows refuses to move a folder while another program has a file or folder inside it open: most often a File Explorer window "
      "showing a folder inside your save, a cloud or backup sync (OneDrive, Google Drive, Dropbox) or an antivirus scan. Close those "
      "windows, pause the sync, then TRY AGAIN.";
  const std::string allow =
      "allow wwe2k14_launcher.exe in Windows Security > Virus & threat protection > Manage ransomware protection > Allow an app through "
      "Controlled folder access";
  if (cfa == 1)
    return "Windows Security's Controlled folder access is ON and guards Documents, where your save is: if Windows showed an "
           "\"Unauthorized changes blocked\" notice for the launcher, " + allow + ", then TRY AGAIN. Otherwise: " + open;
  if (cfa < 0) return open + " (If Windows Security's Controlled folder access is on, " + allow + ".)";
  return open;
}

}  // namespace saveslots::pc
