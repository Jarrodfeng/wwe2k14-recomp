// wwe2k14 launcher - S115 SAVEMOVEFAIL (docs\research\s115\SAVEMOVEFAIL.md): why Windows stopped the move of the save into its slot, in
// words the player can act on. The move (save_slots_core.h detail::FinishMigration) renames each save item into slots\.NN.migrating.
// Windows refuses a folder rename with ERROR_ACCESS_DENIED while any program holds a file or a folder INSIDE that folder open, whatever
// share mode it used (measured for the note); since S115 SAVEMOVECOPY (docs\research\s115\SAVEMOVECOPY.md) such an item is COPIED
// instead, so what still stops the move is a file no other program may read (the game, or a backup / sync / antivirus program holding it
// alone), or a copy Windows will not let the launcher write (Defender's Controlled folder access guards Documents from apps not on its
// allow list). Windows only (the registry); the unit is tools\launcher\s115_tests\save_slots_pc_test.cpp.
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

// What the launcher adds to a failed move's message ("" = nothing to add: not a refusal by Windows). `ec`: the error the move stopped on
// (saveslots::MigrateIfNeeded's move_error: a file the copy could not read, or a copy it could not write); `game_running`: a game exe runs
// now (launcher_system.h GameRunning); `cfa`: ControlledFolderAccess().
inline std::string MoveFailHelp(const std::error_code& ec, bool game_running, int cfa) {
  if (!ec || ec.category() != std::system_category()) return "";
  const int v = ec.value();
  if (v != ERROR_ACCESS_DENIED && v != ERROR_SHARING_VIOLATION && v != ERROR_LOCK_VIOLATION) return "";
  if (game_running) return "WWE 2K14 is running and has your save open: close the game, then TRY AGAIN.";
  // S115 SAVEMOVECOPY: a program that only reads a file (File Explorer, an indexer, a sync client) no longer stops the move (the item is
  // copied); what stops it is a program that keeps the file to itself. SAVEMOVECOPY review: that is said only for what Windows reports as
  // held elsewhere (a sharing / lock violation, save_slots_core.h detail::HeldElsewhere's rule); an access denied (the file's permissions, a copy Windows would not
  // let the launcher write) gets the Controlled folder access words when they may apply, else nothing (the message has the OS's words).
  const std::string open =
      "Another program has a file in your save open and does not let other programs read it, so the launcher could not copy it into the "
      "slot: for example a backup or sync program (OneDrive, Google Drive, Dropbox) or an antivirus scan busy with that file. Let it finish "
      "or close it, then TRY AGAIN.";
  const std::string allow =
      "allow wwe2k14_launcher.exe in Windows Security > Virus & threat protection > Manage ransomware protection > Allow an app through "
      "Controlled folder access";
  if (cfa == 1)
    return "Windows Security's Controlled folder access is ON and guards Documents, where your save is: if Windows showed an "
           "\"Unauthorized changes blocked\" notice for the launcher, " + allow + ", then TRY AGAIN. Otherwise: " + open;
  if (v == ERROR_ACCESS_DENIED) return cfa < 0 ? "If Windows Security's Controlled folder access is on, " + allow + ", then TRY AGAIN." : "";
  if (cfa < 0) return open + " (If Windows Security's Controlled folder access is on, " + allow + ".)";
  return open;
}

}  // namespace saveslots::pc
