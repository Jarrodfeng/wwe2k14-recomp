// wwe2k14 - kernel export overrides: NtCreateFile / NtOpenFile (S115 LONGPOLE: moved verbatim out of src/kernel_overrides.h, which declares it;
// the REX_HOOK line is in src/kernel_overrides.hooks.cpp). This unit includes only the features this body calls.
#include "kernel_overrides.h"
#include "bookmark.h"  // Session 29: no automatic bookmark right after a load
#include "boot_skip.h"  // --wwe2k14_skip_boot_screens (Session 12, default off)
#include "event_bus.h"  // --wwe2k14_events (Session 91 step 7, default off): archive loads
#include "file_trace.h"  // --wwe2k14_file_trace (Session 8 task 7, default off)
#include "flight_recorder.h"  // FlightOnFileOpen, CacheHandleOpened
#include "input_script.h"  // g_input_script (wait_file), g_readback_file_hook
#include "load_turbo.h"  // --wwe2k14_load_turbo / _boot / _menu (Session 12, default off)
#include "load_watch.h"  // S105 A6W: load_probe::NoteOpen
#include "mods.h"  // --wwe2k14_mods (Session 17 item 1A, default off): mods::OpenRedirect
#include "renderer_scene/game_load_follow.h"  // S110 ENTRBLACK round 5: the arena pac the game opens is asked for at once

namespace wwe2k14 {

// --- File opens (CLAUDE.md harness: structured log of file opens) ---

// The path as the game passed it (relative to root_directory when that's a real directory handle).
inline std::string GuestObjectPath(ppc_ptr_t<rex::system::X_OBJECT_ATTRIBUTES> attrs) {
  if (!attrs) return "<no attributes>";
  const uint32_t name_ptr = attrs->name_ptr;
  if (!name_ptr) return "<no name>";
  auto* name = REX_KERNEL_MEMORY()->TranslateVirtual<rex::system::X_ANSI_STRING*>(name_ptr);
  const uint32_t length = name->length, pointer = name->pointer;
  if (!pointer || !length) return "";
  return std::string(REX_KERNEL_MEMORY()->TranslateVirtual<const char*>(pointer), length);
}

inline void LogFileOpen(const char* call, ppc_ptr_t<rex::system::X_OBJECT_ATTRIBUTES> attrs,
                        uint32_t disposition, uint32_t access, uint32_t result, mapped_u32 handle_out) {
  const std::string path = GuestObjectPath(attrs);
  g_frame_file_opens.fetch_add(1, std::memory_order_relaxed);  // Session 73 (frame_stats.h)
  load_probe::NoteOpen(path.data(), path.size(), result, handle_out ? uint32_t(*handle_out) : 0);  // S105 A6W: PAC opens only, before the log switch below
  if (result == 0) g_input_script.OnFileOpened(path);  // wait_file sync points / recording comments
  if (result == 0) rdr_scene::loadfollow::NoteGameOpen(path);  // S110 ENTRBLACK round 5: pac\bg\bgNN.pac -> our arena load starts with the game's
  if (result == 0) bookmark::NoteFileOpen(g_guest_frame);  // Session 29: no automatic bookmark right after a load
  if (result == 0) g_load_turbo.OnFileOpened(path);    // no-op unless --wwe2k14_load_turbo*
  if (result == 0 && g_readback_file_hook) g_readback_file_hook(path, g_guest_frame.load());  // --wwe2k14_readback_loads
  BootSkipOnFileOpen(g_guest_frame.load());            // --wwe2k14_skip_boot_screens bookkeeping
  if (result == 0) events::OnFileOpened(path, g_guest_frame.load());  // --wwe2k14_events: archive loads
  FileTraceOnOpen(path, result, handle_out ? uint32_t(*handle_out) : 0);  // no-op unless --wwe2k14_file_trace
  // Session 89: watch cache: handles (MATCH HIGHLIGHTS' Spectacular.rps) - their writes / reads / closes are logged
  // ([wwe2k14][cachefile], flight_recorder.h).
  if (result == 0 && handle_out && path.size() >= 6) {
    std::string lower = path.substr(0, 6);
    for (auto& c : lower) c = char(std::tolower(uint8_t(c)));
    if (lower == "cache:") CacheHandleOpened(uint32_t(*handle_out), path);
  }
  FlightOnFileOpen(call[2] == 'O', path, disposition, access, result == 0 && handle_out ? uint32_t(*handle_out) : 0,
                   result);  // no-op unless --wwe2k14_flight_recorder
  if (!REXCVAR_GET(wwe2k14_log_file_opens)) return;
  static constexpr const char* kDispositions[] = {"supersede", "open", "create", "open_if", "overwrite",
                                                  "overwrite_if"};
  const uint32_t root = attrs ? uint32_t(attrs->root_directory) : 0;
  const std::string root_note =
      (root && root != 0xFFFFFFFD) ? fmt::format(" (relative to handle 0x{:X})", root) : "";
  REXLOG_INFO("[wwe2k14][file] {} '{}'{} {} access=0x{:X} -> 0x{:08X}{} frame={}", call, path,
              root_note, disposition < 6 ? kDispositions[disposition] : "?", access, result,
              result == 0 && handle_out ? fmt::format(" handle=0x{:X}", uint32_t(*handle_out)) : "",
              g_guest_frame.load());
}

uint32_t NtCreateFileOverride(mapped_u32 handle_out, uint32_t desired_access,
                                     ppc_ptr_t<rex::system::X_OBJECT_ATTRIBUTES> object_attrs,
                                     ppc_ptr_t<rex::system::X_IO_STATUS_BLOCK> io_status_block,
                                     mapped_u64 allocation_size_ptr, uint32_t file_attributes,
                                     uint32_t share_access, uint32_t creation_disposition,
                                     uint32_t create_options) {
  // Session 88 (endless loading screens in v0.2.17: Defeat / Defend the Streak, Create an Entrance, the moveset
  // editor; unconfirmed cause): v0.2.17 mounted cache: (MATCH HIGHLIGHTS), which also switched on the game's two
  // large caches that no earlier build had: CAR.cac (sub_822AE1B0 -> sub_822B41A0, 200 MB) and EditEx.cac
  // (sub_823011C0, 400 MB). Both are refused here exactly as without cache: (v0.2.16 and before: no such file), so
  // only the highlights file (Spectacular.rps) uses the partition. --wwe2k14_cache_all_files lets them through.
  if (!REXCVAR_GET(wwe2k14_cache_all_files)) {
    using rex::X_HANDLE;  // (the status / handle macros below name these unqualified)
    using rex::X_STATUS;
    std::string path = GuestObjectPath(object_attrs);
    for (auto& c : path) c = char(std::tolower(uint8_t(c)));
    if (path.find("cache:") != std::string::npos &&
        (path.ends_with("\\car.cac") || path.ends_with("\\editex.cac"))) {
      if (io_status_block) {
        io_status_block->status = X_STATUS_NO_SUCH_FILE;
        io_status_block->information = uint32_t(rex::filesystem::FileAction::kDoesNotExist);
      }
      *handle_out = X_INVALID_HANDLE_VALUE;
      LogFileOpen("NtCreateFile", object_attrs, creation_disposition, desired_access, X_STATUS_NO_SUCH_FILE,
                  handle_out);
      return X_STATUS_NO_SUCH_FILE;
    }
  }
  mods::OpenRedirect redirect(object_attrs);  // no-op unless --wwe2k14_mods and a replacement exists
  uint32_t result = rex::kernel::xboxkrnl::NtCreateFile_entry(
      handle_out, desired_access, object_attrs, io_status_block, allocation_size_ptr, file_attributes,
      share_access, creation_disposition, create_options);
  LogFileOpen("NtCreateFile", object_attrs, creation_disposition, desired_access, result, handle_out);
  return result;
}

uint32_t NtOpenFileOverride(mapped_u32 handle_out, uint32_t desired_access,
                                   ppc_ptr_t<rex::system::X_OBJECT_ATTRIBUTES> object_attributes,
                                   ppc_ptr_t<rex::system::X_IO_STATUS_BLOCK> io_status_block,
                                   uint32_t open_options) {
  mods::OpenRedirect redirect(object_attributes);  // no-op unless --wwe2k14_mods and a replacement exists
  uint32_t result = rex::kernel::xboxkrnl::NtOpenFile_entry(handle_out, desired_access, object_attributes,
                                                            io_status_block, open_options);
  LogFileOpen("NtOpenFile", object_attributes, 1 /* open */, desired_access, result, handle_out);
  return result;
}

}  // namespace wwe2k14
