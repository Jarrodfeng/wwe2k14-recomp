// S115 PCHOPT: the precompiled header of our TOOL targets (the game's plain units have src/pch_units.h, main.cpp src/pch_main.h):
//  - CMakeLists.txt: wwe2k14_launcher (target_precompile_headers; the Dear ImGui sources skip it);
//  - src/launcher_mobile/CMakeLists.txt: the phone launcher (+ its PC test build) and libviewer.so;
//  - tools/assets/build_viewer.ps1: the asset viewer's own units (clang++ -x c++-header once, then -include-pch).
// STL first (the order the game units already compile in: no Windows macro exists yet), then the heavy third-party headers that take no
// configuration macro from our units, each only where the target's include folders have it. Never here: windows.h (units set NOMINMAX
// before it), Vulkan (units set VK_NO_PROTOTYPES / VK_USE_PLATFORM_* before it), stb (STBI_ONLY_* before it), <format> (the phone build
// is C++20 on the NDK's libc++), any header of ours (an edit would rebuild every unit of these targets).
#pragma once
#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>
#if __has_include(<nlohmann/json.hpp>)
#include <nlohmann/json.hpp>
#endif
#if __has_include(<imgui.h>)
#include <imgui.h>
#endif
