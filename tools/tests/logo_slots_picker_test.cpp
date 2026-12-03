// S113 LOGOSLOTS-C: the unit of src/logo_slots_picker_core.h, built and run by tools/tests/logo_slots_picker_test.ps1 (which passes the
// repo root as argv[1] for the static checks of src/logo_slots_picker.h and its include in src/wwe2k14_app.h). 0 game runs.
//   (a) the row names: the game's "%s %02d" (sub_8299E8A0, format 0x82050D38) for rows 1..20 is what MakeName makes from row 1's stem,
//       and rows 21..100 continue it ("... 21" .. "... 100"); a stem with digits, a text that does not end " 01" and a long stem;
//   (b) the sizes: the picker's ceiling (the base's 230-row tables, whole pages), the class's name table ending where its fields begin
//       (+39768), the console blob size;
//   (c) static: each hook once, each with the game's original on the Count() == 20 path, every count from logo_slots.h (no literal 100
//       in the code), the include once and right after logo_slots.h.
#include <cstdio>
#include <cstring>
#include <fstream>
#include <regex>
#include <sstream>
#include <string>

#include "logo_slots_picker_core.h"

int32_t wwe2k14_logo_slots = 20;  // the cvar logo_slots.h declares (the stub's REXCVAR_DECLARE is an extern)

namespace {
int fails = 0;
#define CHECK(x)                                                    \
  do {                                                              \
    if (!(x)) {                                                     \
      std::printf("FAIL line %d: %s\n", __LINE__, #x);              \
      ++fails;                                                      \
    }                                                               \
  } while (0)

namespace lp = wwe2k14::logo_slots::picker;
namespace ls = wwe2k14::logo_slots;

// A model of the game's row name: sprintf(tmp, "%s %02d", text, i + 1), then a bounded copy into 70 bytes (69 characters and the NUL).
std::string GameName(const std::string& text, unsigned i) {
  char tmp[256];
  std::snprintf(tmp, sizeof tmp, "%s %02d", text.c_str(), int(i + 1));
  return std::string(tmp).substr(0, lp::kNameBytes - 1);
}

std::string Make(const std::string& stem, unsigned i) {
  char out[lp::kNameBytes];
  lp::MakeName(stem, i, out);
  CHECK(out[lp::kNameBytes - 1] == 0);
  return std::string(out);
}

std::string ReadFile(const std::string& path) {
  std::ifstream f(path, std::ios::binary);
  std::stringstream s;
  s << f.rdbuf();
  return s.str();
}

size_t CountOf(const std::string& text, const std::string& word) {
  size_t n = 0;
  for (size_t at = text.find(word); at != std::string::npos; at = text.find(word, at + word.size())) ++n;
  return n;
}
}  // namespace

int main(int argc, char** argv) {
  // (a) names
  for (const std::string text : {std::string("CUSTOM LOGO"), std::string("Logo 2K14"), std::string("x")}) {
    char row0[lp::kNameBytes] = {};
    const std::string g0 = GameName(text, 0);
    std::memcpy(row0, g0.c_str(), g0.size());
    const std::string stem = lp::NameStem(row0, lp::kNameBytes);
    CHECK(stem == text);
    for (unsigned i = 0; i < ls::kConsoleSlots; ++i) CHECK(Make(stem, i) == GameName(text, i));
    for (unsigned i = ls::kConsoleSlots; i < ls::kMaxSlots; ++i) CHECK(Make(stem, i) == GameName(text, i));
  }
  CHECK(Make("CUSTOM LOGO", 20) == "CUSTOM LOGO 21");
  CHECK(Make("CUSTOM LOGO", ls::kMaxSlots - 1) == "CUSTOM LOGO " + std::to_string(ls::kMaxSlots));
  {
    char cut[lp::kNameBytes] = {};
    std::memset(cut, 'A', lp::kNameBytes - 1);  // a row 0 the bound cut before its number: kept whole
    CHECK(lp::NameStem(cut, lp::kNameBytes) == std::string(lp::kNameBytes - 1, 'A'));
    CHECK(Make(std::string(80, 'B'), 30).size() == lp::kNameBytes - 1);  // a long stem is cut as the game's bounded copy cuts it
    char unterminated[lp::kNameBytes];
    std::memset(unterminated, 'C', sizeof unterminated);  // no NUL inside the 70 bytes: read only 70
    CHECK(lp::NameStem(unterminated, lp::kNameBytes).size() == lp::kNameBytes);
  }

  // (b) sizes
  CHECK(lp::kPickerMaxSlots == 230);
  CHECK(ls::kMaxSlots <= lp::kPickerMaxSlots && ls::kMaxSlots % ls::kPerPage == 0);
  CHECK(ls::Pages(ls::kMaxSlots) == ls::kMaxSlots / 10 && ls::Pages(ls::kConsoleSlots) == 2);
  CHECK(lp::kOffNames + ls::kConsoleSlots * lp::kNameBytes == 39768);  // sub_8299E930 writes its own fields from +39768
  CHECK(lp::kOffUsed + 4 * lp::kBaseRows == lp::kOffStamp);           // the two 920-byte row tables sub_829B8FA0 clears
  CHECK(ls::BlobBytes(ls::kConsoleSlots) == lp::kConsoleBlob);
  CHECK(lp::kSideNames == ls::kMaxSlots - ls::kConsoleSlots);
  // the manager's buffer (sub_8294E360): the logo screens ask 0x64582C (sub_82968558, sub_8296CB88); the second save-data controller asks
  // 0xD00000 (its ctor sub_8296B8C8 and sub_8296A4D0: 41 slots) and its picker state sub_8296B378 builds the logo picker on that buffer.
  // Both are raised to N slots; at 20 nothing changes; a request below a console file or already big enough is the game's.
  CHECK(lp::BufferBytes(lp::kConsoleBlob, ls::kMaxSlots) == ls::BlobBytes(ls::kMaxSlots));
  CHECK(lp::BufferBytes(0xD00000u, ls::kMaxSlots) == ls::BlobBytes(ls::kMaxSlots));
  CHECK(lp::BufferBytes(lp::kConsoleBlob, ls::kConsoleSlots) == lp::kConsoleBlob);
  CHECK(lp::BufferBytes(0xD00000u, ls::kConsoleSlots) == 0xD00000u);
  CHECK(lp::BufferBytes(lp::kConsoleBlob - 1, ls::kMaxSlots) == lp::kConsoleBlob - 1);
  CHECK(lp::BufferBytes(ls::BlobBytes(ls::kMaxSlots) + 16, ls::kMaxSlots) == ls::BlobBytes(ls::kMaxSlots) + 16);

  // (c) static
  if (argc > 1) {
    const std::string root = argv[1];
    const std::string h = ReadFile(root + "/src/logo_slots_picker.h");
    const std::string app = ReadFile(root + "/src/wwe2k14_app.h");
    CHECK(!h.empty() && !app.empty());
    const char* hooks[] = {"sub_8294E360", "sub_8299C3D0", "sub_8299DCF0", "sub_8299DD28", "sub_8299DEC0", "sub_8299DF08",
                           "sub_8299DF88", "sub_8299DFA8", "sub_8299E8A0", "sub_8299E2F8", "sub_8299E488"};
    for (const char* f : hooks) {
      const std::string name(f);
      if (CountOf(h, "REX_HOOK_RAW(" + name + ")") != 1) std::printf("hook %s not once\n", f), ++fails;
      if (CountOf(h, "__imp__" + name + "(ctx, base)") != 1) std::printf("hook %s: the original not called once\n", f), ++fails;
    }
    CHECK(CountOf(h, "REX_HOOK_RAW(") == sizeof hooks / sizeof hooks[0]);
    // Every count and size comes from logo_slots.h: no literal 100 / 0x64582C in the code (comments stripped).
    const std::string code = std::regex_replace(h, std::regex("//[^\n]*"), "");
    CHECK(!std::regex_search(code, std::regex("[^0-9A-Fa-fx]100[^0-9]")));
    CHECK(code.find("0x64582C") == std::string::npos && code.find("6576172") == std::string::npos);
    CHECK(CountOf(code, "lp::BufferBytes(ctx.r4.u32, wwe2k14::logo_slots::Count())") == 1);  // the buffer hook sizes every request through it
    CHECK(CountOf(app, "#include \"logo_slots_picker.h\"") == 1);
    // after the switch's header (the other logo-slot families add theirs beside it, in any order)
    const size_t a = app.find("#include \"logo_slots.h\""), b = app.find("#include \"logo_slots_picker.h\"");
    CHECK(a != std::string::npos && b != std::string::npos && a < b);
  } else {
    std::printf("(static checks skipped: no repo root given)\n");
  }

  std::printf("%s (%d failed)\n", fails ? "FAILED" : "PASSED", fails);
  return fails ? 1 : 0;
}
