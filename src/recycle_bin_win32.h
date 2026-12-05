// S112 SUPERDELETE review: the ONE Windows move of a file to the Recycle Bin, for the Arena Viewer's MODS panel and Superstar Importer
// (src\assets\view\mods_win32.cpp, Plat().recycle) and the launcher's MODS > SUPERSTARS DELETE (src\launcher\app\mods_superstars.inc). Header
// only, so the launcher does not link the viewer's platform layer. Include it after the unit's own <windows.h> / <shellapi.h>; link shell32.
#pragma once
#ifdef _WIN32
#include <windows.h>
#include <shellapi.h>

#include <filesystem>
#include <string>

namespace wwe2k14 {

// true = in the Recycle Bin. FOF_WANTNUKEWARNING: where the bin cannot take the file (a network drive, a drive with the bin switched off, a file
// too big for it) Windows asks before deleting it for good, instead of deleting it silently (FOF_NOCONFIRMATION alone answers yes).
inline bool RecycleBinMove(const std::filesystem::path& file, std::string& err) {
  std::wstring from = file.wstring();
  from.push_back(L'\0');  // SHFileOperation wants a double-null list
  SHFILEOPSTRUCTW op = {};
  op.wFunc = FO_DELETE;
  op.pFrom = from.c_str();
  op.fFlags = FOF_ALLOWUNDO | FOF_NOCONFIRMATION | FOF_SILENT | FOF_NOERRORUI | FOF_WANTNUKEWARNING;
  const int rc = SHFileOperationW(&op);
  if (rc != 0 || op.fAnyOperationsAborted) {
    err = "Recycle Bin error " + std::to_string(rc);
    return false;
  }
  return true;
}

}  // namespace wwe2k14
#endif
