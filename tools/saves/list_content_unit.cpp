// S111 LISTUNIT: the SDK's own save-data enumerate, offline, on a mirror of a tester's userdata.
//
//   list_content_unit.exe <content_root> [xuid_hex] [title_id_hex] [items_per_enumerate]
//
// What runs is the SDK's code, linked from its built library: rex::system::xam::ContentManager::ListContent (the no-header
// fallback of content_manager.cpp, ListFiles of filesystem_win.cpp) and rex::system::XStaticEnumerator<XCONTENT_DATA>::AppendItem /
// WriteItems (xenumerator.cpp). The few lines that XamContentCreateEnumerator_entry (xam_content.cpp) adds around them (the item loop
// for the HDD, then the xuid 0 "common" pass) are repeated here, because the entry itself needs a guest heap (mapped_u32 handle).
// WriteItems gets a plain host buffer of items_per_enumerate x 308 bytes: what xeXamEnumerate hands it is the guest buffer's host
// address, the same bytes.
//
// It prints per item: index, device word, display name, file name, as a guest reader of the buffer sees them (explicit big-endian
// reads at 308 * k, file name at +264, device at +0), then checks:
//   1  the host list (ListContent) against the folders on disk (case-insensitive sort, as ListFiles sorts)
//   2  the buffer's bytes against the host list (device word, content type, display name, file name, per item)
//   3  the second WriteItems answers 18 (no more files), and the buffer past the last item is untouched
//   4  what game job sub_82900B48 would mark: every item whose file name has the extension ".cas" (the text from the first '.' within
//      42 bytes), slot NN from the first two digits
// Exit 0 when all hold; 1 when one differs (each failure prints a "FAIL" line); 2 on a usage / setup error.
// Nothing from the game is copied: the content root is read from where it is (out\bench\...), never into the repo.
// The units row (tools\handback\check_units.py) runs it on the main checkout's mirror; absent, the unit is listed "not run: needs ...":
// check-args: {main}\out\bench\userdata_tester_roh
// check-needs: {main}\out\bench\userdata_tester_roh
#include <algorithm>
#include <cctype>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <string>
#include <vector>

#include <rex/system/xam/content_manager.h>
#include <rex/system/xenumerator.h>

namespace fs = std::filesystem;
using rex::system::XContentType;
using rex::system::xam::ContentManager;
using rex::system::xam::XCONTENT_AGGREGATE_DATA;
using rex::system::xam::XCONTENT_DATA;

static int g_fails = 0;
static void Fail(const std::string& what) {
  ++g_fails;
  std::printf("FAIL %s\n", what.c_str());
}

static uint32_t Be32(const uint8_t* p) { return uint32_t(p[0]) << 24 | uint32_t(p[1]) << 16 | uint32_t(p[2]) << 8 | p[3]; }

static std::string Hex(uint64_t v, int digits) {
  char b[32];
  std::snprintf(b, sizeof b, "%0*llX", digits, (unsigned long long)v);
  return b;
}

static std::string Lower(std::string s) {
  for (auto& c : s) c = char(std::tolower((unsigned char)c));
  return s;
}

// What a guest reader sees of item k in the buffer: raw bytes only, no SDK type.
struct GuestItem {
  uint32_t device, type;
  std::string display, file;
};
static GuestItem ReadGuest(const uint8_t* buf, size_t k) {
  const uint8_t* it = buf + 308 * k;
  GuestItem g;
  g.device = Be32(it + 0);
  g.type = Be32(it + 4);
  for (int i = 0; i < 128; ++i) {  // UTF-16BE at +8
    const uint16_t c = uint16_t(it[8 + 2 * i] << 8 | it[8 + 2 * i + 1]);
    if (!c) break;
    g.display += c < 0x80 ? char(c) : '?';
  }
  for (int i = 0; i < 42 && it[264 + i]; ++i) g.file += char(it[264 + i]);  // the game reads at most 42 bytes
  return g;
}

// sub_82900B48's test of one item: the text from the first '.' within 42 bytes of the file name, compared with that of the pattern
// "%02dCustomSuperStar.cas" (".cas"); the slot from the first two digits. -1 = not a match, -2 = match without two digits.
static int GameSlot(const std::string& file) {
  const size_t dot = file.find('.');
  if (dot == std::string::npos || file.compare(dot, std::string::npos, ".cas") != 0) return -1;
  if (file.size() < 2 || !std::isdigit((unsigned char)file[0]) || !std::isdigit((unsigned char)file[1])) return -2;
  return (file[0] - '0') * 10 + (file[1] - '0');
}

int main(int argc, char** argv) {
  fs::path root;
  if (argc >= 2) {
    root = argv[1];
  } else {  // check_units runs the exe bare: the save mirror of this checkout, else of the checkout above (a worktree sits under the main one)
    std::error_code ec;
    for (fs::path d = fs::current_path(ec); !d.empty() && root.empty(); d = d.parent_path()) {
      const fs::path m = d / "out" / "bench" / "userdata_tester_roh";
      if (fs::is_directory(m, ec)) root = m;
      if (d == d.parent_path()) break;
    }
    if (root.empty()) {  // game-derived data, not in the repo: no mirror on this machine = nothing to check
      std::printf("SKIP: no out\\bench\\userdata_tester_roh here or above, and no folder argument\n");
      return 0;
    }
  }
  if (!fs::is_directory(root)) {
    std::fprintf(stderr, "no such folder: %s\n", argv[1]);
    return 2;
  }
  uint64_t xuid = 0;
  if (argc > 2) {
    xuid = std::strtoull(argv[2], nullptr, 16);
  } else {  // the one 16-hex-digit folder that is not 0000000000000000
    for (auto& d : fs::directory_iterator(root)) {
      const std::string n = d.path().filename().string();
      if (d.is_directory() && n.size() == 16 && n != "0000000000000000") xuid = std::strtoull(n.c_str(), nullptr, 16);
    }
  }
  const uint32_t title = argc > 3 ? uint32_t(std::strtoul(argv[3], nullptr, 16)) : 0x545408B2u;
  const uint32_t per = argc > 4 ? uint32_t(std::strtoul(argv[4], nullptr, 10)) : 354u;
  constexpr uint32_t kHdd = 1, kSaveType = 1;  // the log's "enumerate user=0 device=1 type=1"

  static_assert(sizeof(XCONTENT_DATA) == 308, "stride");
  static_assert(offsetof(XCONTENT_DATA, file_name_raw) == 264, "file name offset");
  std::printf("root=%s xuid=%s title=%08X device=%u type=%u items_per_enumerate=%u\n", root.string().c_str(),
              Hex(xuid, 16).c_str(), title, kHdd, kSaveType, per);

  ContentManager cm(nullptr, root);

  // --- what XamContentCreateEnumerator_entry does for device 1 (HDD): user content, then the common (xuid 0) content
  rex::system::XStaticEnumerator<XCONTENT_DATA> e(nullptr, per);
  const std::vector<XCONTENT_AGGREGATE_DATA> host = cm.ListContent(kHdd, xuid, XContentType(kSaveType), title);
  for (const auto& d : host) *e.AppendItem() = d;
  size_t common = 0;
  if (xuid != 0) {
    const auto c = cm.ListContent(kHdd, 0, XContentType(kSaveType), title);
    common = c.size();
    for (const auto& d : c) *e.AppendItem() = d;
  }
  std::printf("ListContent(user) = %zu items, ListContent(xuid 0) = %zu, enumerator item_count = %zu\n", host.size(), common,
              e.item_count());

  std::printf("host list (what ListContent returned, before the enumerator):\n");
  for (size_t k = 0; k < host.size(); ++k) {
    std::string disp;
    for (char16_t c : host[k].display_name()) disp += c < 0x80 ? char(c) : '?';
    std::printf("  h%-3zu device 0x%08X type %u title %08X xuid %s  %-24s '%s'\n", k, uint32_t(host[k].device_id),
                uint32_t(XContentType(host[k].content_type)), uint32_t(host[k].title_id), Hex(uint64_t(host[k].xuid), 16).c_str(),
                host[k].file_name().c_str(), disp.c_str());
  }

  // --- check 1: the host list against the folders on disk, sorted without case (ListFiles' order)
  std::vector<std::string> disk;
  const fs::path dir = root / Hex(xuid, 16) / Hex(title, 8) / Hex(kSaveType, 8);
  if (fs::is_directory(dir))
    for (auto& d : fs::directory_iterator(dir))
      if (d.is_directory()) disk.push_back(d.path().filename().string());
  std::sort(disk.begin(), disk.end(), [](const std::string& a, const std::string& b) { return Lower(a) < Lower(b); });
  std::printf("folders on disk under %s: %zu\n", dir.string().c_str(), disk.size());
  if (host.size() != disk.size())
    Fail("host list has " + std::to_string(host.size()) + " items, the folder has " + std::to_string(disk.size()));
  for (size_t k = 0; k < std::min(host.size(), disk.size()); ++k)
    if (host[k].file_name() != disk[k]) {
      Fail("host item " + std::to_string(k) + " file '" + host[k].file_name() + "' != sorted folder '" + disk[k] + "'");
      break;
    }

  // --- WriteItems into a buffer of per x 308 bytes, filled with 0xEE so an untouched region shows
  std::vector<uint8_t> buf(size_t(per) * 308, 0xEE);
  uint32_t written = 0;
  const uint32_t r1 = e.WriteItems(0, buf.data(), &written);
  std::printf("WriteItems #1 -> %u, written %u\n", r1, written);
  uint32_t written2 = 0;
  const uint32_t r2 = e.WriteItems(0, buf.data(), &written2);
  std::printf("WriteItems #2 -> %u (18 = no more files)\n", r2);
  if (r1 != 0) Fail("WriteItems #1 answered " + std::to_string(r1));
  if (written != e.item_count()) Fail("WriteItems wrote " + std::to_string(written) + ", item_count is " + std::to_string(e.item_count()));
  if (r2 != 18) Fail("WriteItems #2 answered " + std::to_string(r2) + ", not 18");

  // --- the guest's view, item by item
  std::printf("%5s %10s %-30s %-24s %s\n", "item", "device", "display name", "file name (+264)", "game slot");
  std::vector<int> marks;
  for (uint32_t k = 0; k < written; ++k) {
    const GuestItem g = ReadGuest(buf.data(), k);
    const int slot = GameSlot(g.file);
    std::printf("%5u 0x%08X %-30s %-24s %d\n", k, g.device, g.display.c_str(), g.file.c_str(), slot);
    if (slot >= 0) marks.push_back(slot);
    // check 2: against the host list
    if (k < host.size()) {
      const auto& h = host[k];
      if (g.device != uint32_t(h.device_id) || g.type != uint32_t(XContentType(h.content_type)) || g.file != h.file_name() ||
          g.display != [&] {
            std::string s;
            for (char16_t c : h.display_name()) s += c < 0x80 ? char(c) : '?';
            return s;
          }())
        Fail("item " + std::to_string(k) + " in the buffer differs from the host item: device 0x" + Hex(g.device, 8) + " file '" +
             g.file + "' vs '" + h.file_name() + "'");
    }
    if (g.device != kHdd) Fail("item " + std::to_string(k) + " device word 0x" + Hex(g.device, 8) + ", not 1");
    if (g.type != kSaveType) Fail("item " + std::to_string(k) + " content type " + std::to_string(g.type) + ", not 1");
  }

  // --- check 3: the rest of the buffer is as it was
  size_t dirty = 0;
  for (size_t i = size_t(written) * 308; i < buf.size(); ++i) dirty += buf[i] != 0xEE;
  std::printf("bytes written past the last item: %zu\n", dirty);
  if (dirty) Fail("WriteItems wrote " + std::to_string(dirty) + " bytes past the last item");

  // --- check 4: job 146's marks
  std::sort(marks.begin(), marks.end());
  std::printf("job 146 would mark %zu slot(s)", marks.size());
  if (!marks.empty()) std::printf(": %d .. %d", marks.front(), marks.back());
  std::printf("\n");
  size_t want = 0;
  for (auto& n : disk) want += Lower(n).size() > 4 && Lower(n).compare(Lower(n).size() - 4, 4, ".cas") == 0;
  if (marks.size() != want)
    Fail("job 146 would mark " + std::to_string(marks.size()) + " slots, the folder holds " + std::to_string(want) + " *.cas");

  std::printf("%s (%d failure%s)\n", g_fails ? "RESULT: DIFFERS" : "RESULT: the SDK's list and buffer are right", g_fails,
              g_fails == 1 ? "" : "s");
  return g_fails ? 1 : 0;
}
