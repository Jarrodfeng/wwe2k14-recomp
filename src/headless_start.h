// wwe2k14 - the exe's headless start, shared by the equivalence tester (src\equiv\equiv_host.h RunHeadless) and the Bink self-test
// (src\bink_serve.h, --wwe2k14_bink_selftest). Both are entered from Wwe2k14App::OnPostInitLogging before any window, GPU or game thread.
//   QuietProcess      no Windows error dialog for a fault, no abort() message box / report dialog; SIGABRT (REX_FATAL ends in std::abort)
//                     exits the process with 9
//   StartToolRuntime  a rex::Runtime in the SDK's tool mode (kernel_init = rex::kernel::InitializeKernel, tool_mode = true: guest memory,
//                     kernel state, the VFS; no GPU), LoadXexImage("game:\\default.xex") (the image's data as the loader writes it; no
//                     module launch, so no game thread) and FunctionDispatcher::InitializeFunctionTable from the image. Which functions
//                     are registered in the table is the caller's choice. The runtime is never destroyed (the callers end with _Exit).
// Windows only (the callers are).
#pragma once

#ifdef _WIN32
#include <csignal>
#include <cstdlib>
#include <filesystem>
#include <string>

#include <rex/image_info.h>
#include <rex/kernel/init.h>
#include <rex/logging.h>
#include <rex/runtime.h>
#include <rex/system/function_dispatcher.h>

#include "platform/compat.h"  // <windows.h>: SetErrorMode

namespace wwe2k14::headless {

inline void QuietProcess() {
  SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX | SEM_NOOPENFILEERRORBOX);
  _set_abort_behavior(0, _WRITE_ABORT_MSG | _CALL_REPORTFAULT);
  std::signal(SIGABRT, [](int) { std::_Exit(9); });
}

// Null with `why` set when a step fails (the text names the step).
inline rex::Runtime* StartToolRuntime(const rex::PPCImageInfo& image, const std::filesystem::path& game_root,
                                      const std::filesystem::path& user_root, std::string& why) {
  if (game_root.empty()) {
    why = "no game files (--game_data_root, or game_data\\extracted above the exe)";
    return nullptr;
  }
  auto* runtime = new rex::Runtime(game_root, user_root);  // never destroyed (_Exit)
  rex::RuntimeConfig config;
  config.kernel_init = rex::kernel::InitializeKernel;
  config.tool_mode = true;
  if (const rex::X_STATUS s = runtime->Setup(std::move(config)); XFAILED(s)) {
    why = fmt::format("Runtime::Setup {:08X}", s);
    return nullptr;
  }
  if (const rex::X_STATUS s = runtime->LoadXexImage("game:\\default.xex"); XFAILED(s)) {
    why = fmt::format("LoadXexImage(game:\\default.xex) {:08X} (game files: {})", s, game_root.string());
    return nullptr;
  }
  if (!runtime->function_dispatcher()->InitializeFunctionTable(image.code_base, image.code_size, image.image_base, image.image_size,
                                                               true)) {
    why = "InitializeFunctionTable";
    return nullptr;
  }
  return runtime;
}

}  // namespace wwe2k14::headless
#endif  // _WIN32
