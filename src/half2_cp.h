// wwe2k14 - the SDK's command processor, looked up once (moved verbatim from half2_hooks.h, S115 SPLIT-3: d3d_layer.h and the
// D3D layer headers call wwe2k14::half2::Cp() and must compile on their own, in a hooks part, without half2_hooks.h's hooks).
#pragma once

#include <atomic>

#include <rex/graphics/command_processor.h>
#include <rex/graphics/graphics_system.h>
#include <rex/system/kernel_state.h>

#include "guest_gpu_only.h"  // lane 241 (3b): no command processor under guest_gpu_only

namespace wwe2k14::half2 {

inline rex::graphics::CommandProcessor* Cp() {
  if (wwe2k14::GuestGpuOnly()) return nullptr;  // lane 241 (3b): the SDK built no command processor; no lookup per call on the draw path
  static std::atomic<rex::graphics::CommandProcessor*> cached{nullptr};
  rex::graphics::CommandProcessor* cp = cached.load(std::memory_order_relaxed);
  if (!cp) {
    auto* runtime = REX_KERNEL_STATE() ? REX_KERNEL_STATE()->emulator() : nullptr;
    auto* graphics = runtime ? runtime->graphics_system() : nullptr;
    // The runtime's graphics system is the SDK's GraphicsSystem (single inheritance from the interface).
    cp = graphics ? static_cast<rex::graphics::GraphicsSystem*>(graphics)->command_processor() : nullptr;
    if (cp) cached.store(cp, std::memory_order_relaxed);
  }
  return cp;
}

}  // namespace wwe2k14::half2
