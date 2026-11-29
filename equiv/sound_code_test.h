// S111 MENUTEST, Q10.4 (docs\research\s111\MENUS100_INV.md; docs\systems\menus.md section 5 item 6): the menu sound code sub_823BCFD8 (r4 = the
// press bit, r5 passed on): which code it hands to the sound entry sub_8240AEC8(code, 0, r5), or that it hands none. Included by equiv_tests.cpp
// (menus100_tests.h) inside namespace equiv; not a header of its own.
//
// Ours = a MODEL of the menus.md rule (nothing of ours implements it): 32 (back) -> 1; the directions -> 2 (d-pad 1 / 2 / 4 / 8, left stick
// 0x10000 .. 0x80000, right stick 0x100000 .. 0x800000); LB / RB / LT / RT (0x100 / 0x200 / 0x400 / 0x800) -> 8; the refused word 0x80000000 -> 3;
// accept and every other button / value -> 0, except the four bits 0x1000000 .. 0x8000000, which return 0 with no sound call at all (found by the
// tester's first run, which REFUTED the rule without that line). The sound entry sub_8240AEC8 is STUBBED (coverage tier): it logs its r3 / r4 / r5, so the output is
// "which call the tail jump made" (or "none" when the function returned without one).
namespace soundcode {

constexpr int kBits[] = {1, 2, 4, 8, 16, 32, 64, 128, 256, 512, 1024, 2048, 4096, 8192, 16384, 32768, 0x10000, 0x20000, 0x40000, 0x80000, 0x100000,
                         0x200000, 0x400000, 0x800000, 0x1000000, 0x2000000, 0x4000000, 0x8000000};

std::vector<Field> Fields() {
  std::vector<Field> f;
  std::vector<double> hints = {0, -2147483648.0, 2147483647.0};
  for (int b : kBits) hints.push_back(b);
  f.push_back(IntField("in_r4", -2147483648.0, 2147483647.0, 16, hints));
  f.push_back(IntField("in_r5", 0, 7, 0));
  return f;
}

std::string g_call;
int StubSound(const Wwe2k14EquivHost* h) {
  g_call = "code=" + std::to_string(int32_t(uint32_t(h->get_gpr(3)))) + " r4=" + std::to_string(int32_t(uint32_t(h->get_gpr(4)))) +
           " r5=" + std::to_string(int32_t(uint32_t(h->get_gpr(5))));
  h->set_gpr(3, 0);
  return 1;
}

int Game(const Test& t, const Case& c, Out& out, std::string&) {
  g_call = "none";
  H->set_gpr(4, uint64_t(int64_t(int32_t(t.I(c, "in_r4"))))), H->set_gpr(5, uint64_t(t.I(c, "in_r5")));
  const int rc = H->call(t.target);
  if (rc != 1) return rc;
  out["sound"] = g_call;
  return 1;
}

// twin: 0 = the rule; 1 = the shoulders / triggers read as directions (code 2)
void Model(const Test& t, const Case& c, Out& out, int twin) {
  const uint32_t v = uint32_t(int32_t(t.I(c, "in_r4")));
  int code = 0;
  if (v == 32) code = 1;
  else if (v == 0x80000000u) code = 3;
  else if (v == 256 || v == 512 || v == 1024 || v == 2048) code = twin == 1 ? 2 : 8;
  else if ((v >= 1 && v <= 8 && (v & (v - 1)) == 0) || (v >= 0x10000 && v <= 0x800000 && (v & (v - 1)) == 0)) code = 2;
  // found by the tester (first run: REFUTED at 0x1000000): the four bits 0x1000000 / 0x2000000 / 0x4000000 / 0x8000000 return 0 without any sound call
  if (v == 0x1000000u || v == 0x2000000u || v == 0x4000000u || v == 0x8000000u) {
    out["sound"] = "none";
    return;
  }
  out["sound"] = "code=" + std::to_string(code) + " r4=0 r5=" + std::to_string(t.I(c, "in_r5"));
}
void Ours(const Test& t, const Case& c, Out& out) { Model(t, c, out, 0); }
void OursTwinShoulder(const Test& t, const Case& c, Out& out) { Model(t, c, out, 1); }

std::vector<std::pair<uint32_t, StubFn>> Stubs() { return {{0x8240AEC8, StubSound}}; }

}  // namespace soundcode
