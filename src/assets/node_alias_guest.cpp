// S111 NODENAMES: in the game exe, node_alias.h reads the alias names from guest memory: the image the game runs from (the same bytes as the
// player's out\harness\index\image.bin, which the tools read instead). Exe only: listed in CMakeLists.txt, never in a tool's build, so a tool
// that includes node_alias.h links no SDK. The reader is installed by a static initializer (before main; node_alias.h reads it at the first
// alias lookup, a wrestler piece's load, long after the image is in guest memory).
#include "node_alias.h"

#include <cstring>

#include <rex/memory/utils.h>
#include <rex/system/kernel_state.h>

namespace assets {
namespace {

bool ReadGuestImage(uint32_t address, uint8_t out[16]) {
  auto* memory = REX_KERNEL_MEMORY();
  if (!memory) return false;
  const auto* host = memory->TranslateVirtual<const uint8_t*>(address);
  if (!host) return false;
  std::memcpy(out, host, 16);
  return true;
}

[[maybe_unused]] const bool kGuestReaderInstalled = (NodeAliasImageReader() = &ReadGuestImage, true);

}  // namespace
}  // namespace assets
