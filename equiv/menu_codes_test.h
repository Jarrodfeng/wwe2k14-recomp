// S111 MENUTEST (docs\research\s111\MENUTEST.md): two small menu rules the pages state, proven against the game's code. Included by equiv_tests.cpp
// (menus100_tests.h) inside namespace equiv; not a header of its own.
//
// setup_code_map: sub_8283A990 (r3 = the SmartMenu, [r3+364] = the screen code): menus.md section 7 / MENUNAMES 1: the codes 1330..1335 stand for
// the six fixed match types 0, 3, 13, 14, 35, 15 (mode 3), the setup codes 2000..2118 for type = code - 2000, every other code answers 119.
// Ours = a MODEL of that rule (no code of ours implements it); the planted twin stops the setup range one short (2118 answers 119).
//
// seq_front: sub_8283ABD8 (r3 = the sequence manager): 1 when the current sequence id (sub_82C3A170, STUBBED: coverage tier) is 75, 80 or 81, else 0.
// Ours = src\menu_goto_core.h IsFrontEndSeq, CALLED (the one list of ours: menu_goto.h Tick's `front`, ReadyWhy and menu_home_core.h use it;
// review S111 MENUTEST: the first version copied Tick's inline expression, so a change of ours went untested); the planted twin drops 81.
namespace menucodes {

constexpr int kMap[6] = {0, 3, 13, 14, 35, 15};

std::vector<Field> MapFields() {
  std::vector<Field> f;
  f.push_back(IntField("[in_r3+364]", -2147483648.0, 2147483647.0, 2000,
                       {-1, 0, 1329, 1330, 1331, 1332, 1333, 1334, 1335, 1336, 1999, 2000, 2118, 2119, 2147483647.0, -2147483648.0}));
  return f;
}

int MapGame(const Test& t, const Case& c, Out& out, std::string&) {
  const uint32_t obj = H->scratch(512, 16);
  std::memset(G(obj), 0, 512);
  W32(obj + 364, uint32_t(int32_t(t.I(c, "[in_r3+364]"))));
  H->set_gpr(3, obj);
  const int rc = H->call(t.target);
  if (rc != 1) return rc;
  out["index"] = IntText(int32_t(uint32_t(H->get_gpr(3))));
  return 1;
}

void MapModel(const Test& t, const Case& c, Out& out, bool twin) {
  const int32_t v = int32_t(t.I(c, "[in_r3+364]"));
  int r = 119;
  if (v >= 1330 && v <= 1335) r = kMap[v - 1330];
  else if (v >= 2000 && v < (twin ? 2118 : 2119)) r = v - 2000;
  out["index"] = IntText(r);
}
void MapOurs(const Test& t, const Case& c, Out& out) { MapModel(t, c, out, false); }
void MapOursTwin(const Test& t, const Case& c, Out& out) { MapModel(t, c, out, true); }

std::vector<Field> FrontFields() {
  std::vector<Field> f;
  f.push_back(IntField("ret#sub_82C3A170", -1, 200, 75, {74, 75, 76, 79, 80, 81, 82}));
  return f;
}
int StubSeqId(const Wwe2k14EquivHost* h) {
  h->set_gpr(3, uint64_t(g_test->I(*g_case, "ret#sub_82C3A170")));
  return 1;
}
int FrontGame(const Test& t, const Case&, Out& out, std::string&) {
  H->set_gpr(3, H->scratch(64, 16));
  const int rc = H->call(t.target);
  if (rc != 1) return rc;
  out["front"] = IntText(int32_t(uint32_t(H->get_gpr(3))));
  return 1;
}
void FrontOurs(const Test& t, const Case& c, Out& out) {
  out["front"] = IntText(wwe2k14::menu_goto::IsFrontEndSeq(uint32_t(int32_t(t.I(c, "ret#sub_82C3A170")))));
}
void FrontOursTwin(const Test& t, const Case& c, Out& out) {
  const uint32_t seq = uint32_t(int32_t(t.I(c, "ret#sub_82C3A170")));
  out["front"] = IntText(seq == 75 || seq == 80);
}
std::vector<std::pair<uint32_t, StubFn>> FrontStubs() { return {{0x82C3A170, StubSeqId}}; }

// repeat_init: sub_82C4D8B8 (r3 = a pad's hold-and-repeat record): menus.md section 5 item 2: "timings 18 / 2 / 2 / 0": the record's word +0 = 1,
// halfwords +4 = 18 (updates before the first repeat), +6 = 2, +8 = 2, +10 = 0; no other byte of the 16 is written. Straight-line (0 branches), so
// the tester can at best answer AGREES-UNCOVERED ("the branch counts list no branch"). The planted twin: +4 = 17.
std::vector<Field> RepeatFields() {
  std::vector<Field> f;
  f.push_back(IntField("fill", 0, 255, 0, {0, 255}));
  return f;
}
int RepeatGame(const Test& t, const Case& c, Out& out, std::string&) {
  const uint32_t obj = H->scratch(32, 16);
  std::memset(G(obj), int(t.I(c, "fill")), 32);
  H->set_gpr(3, obj);
  const int rc = H->call(t.target);
  if (rc != 1) return rc;
  std::string s;
  for (uint32_t i = 0; i < 16; ++i) s += HexText(R8(obj + i)).substr(8);
  out["bytes"] = s, out["r3_is_obj"] = H->get_gpr(3) == obj ? "yes" : "no";
  return 1;
}
void RepeatModel(const Test& t, const Case& c, Out& out, int first) {
  uint8_t b[16];
  std::memset(b, int(t.I(c, "fill")), 16);
  const uint8_t set[12] = {0, 0, 0, 1, 0, uint8_t(first), 0, 2, 0, 2, 0, 0};
  std::memcpy(b, set, 12);
  std::string s;
  for (uint8_t v : b) s += HexText(v).substr(8);
  out["bytes"] = s, out["r3_is_obj"] = "yes";
}
void RepeatOurs(const Test& t, const Case& c, Out& out) { RepeatModel(t, c, out, 18); }
void RepeatOursTwin(const Test& t, const Case& c, Out& out) { RepeatModel(t, c, out, 17); }

}  // namespace menucodes
