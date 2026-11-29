// S111 EQUIVINDIRECT (the two MENUTEST refusals, MENUS100 Q1.3 and Q2.4): the first tester cases whose target calls through a register. Each
// declares the indirect call sites it stubs (Test::indirect, tools\equiv\indirect.py) and drives the call through a fake object whose
// vtable words are the addresses of stubbed game functions. Included by equiv_tests.cpp (menus100_tests.h) inside namespace equiv; not a
// header of its own. Contains no game code: the stub addresses are guest addresses used as handles (a stub answers the entry, the body never
// runs).
//
// Q1.3 switch_sequence sub_8225E790(r3 = the 80-byte overlay, r4 = kind, r5 = factory) vs docs\systems\menu_exits.md section 1: constructs r3 as
// sequence 4, keeps kind at +68 and the factory at +72, turns kind 3 / 4 into 15 when sub_82B5AA48() != 0 (Universe), writes the kind to
// 0x836EE3B8, runs the factory, then the overlay's vslot 0 with r4 = 1, returns r3. Order of the calls (read from the listing, not the page):
// ctor, the Universe test, factory (r3 = the Universe answer), vslot 0. The two indirect calls: +80 the factory word [obj+72] (the test's two
// factories, both stubbed), +98 [[obj]] = vtable word 0 of the overlay's image vtable (stubbed).
//
// Q2.4 the startup stepper sub_827DCDB0(r3 = sequence 3) vs docs\systems\menus.md section 6: the loop picks the next state from the step's answer
// (yes = row +4, no = row +8 of the 14-row table at 0x83625298; the next-state columns of the page's table are the model's own words), forces
// state 11 when seq +68 != 0 (and clears it), runs the LEAVING state's hook (row +12 of the state left, not the new one: the first run of this
// case REFUTED the page's "new state's hook"; a return of 1 leaves with the new state already stored), deletes the old step, builds the new
// state's step with the row factory (row +0), and sets the visited byte 0x839246B8 + state. The five indirect calls: the step's done slot
// (vtable +36), its answer slot (+48), the hook, the delete (slot 0), the factory; the row factories and hooks are the image words of the table
// (the test stubs all 9 + 5). The heap-word restore sub_82C2DE28 (two kernel imports) is stubbed. A call budget (more than kBudget factory /
// hook calls: the hook answers 1, a factory a step) bounds a state cycle the stubs would never leave; the model counts the same.
namespace seqsw {

constexpr uint32_t kFacA = 0x82519858, kFacB = 0x8225DBA0, kSlot0 = 0x8225E838, kKindWord = 0x836EE3B8;

std::vector<Field> Fields() {
  std::vector<Field> f;
  f.push_back(IntField("kind", 0, 20, 1, {3, 4, 15}));
  f.push_back(IntField("universe", 0, 2, 0, {0, 1}));
  f.push_back(IntField("fac", 0, 1, 0));
  return f;
}

std::vector<std::string> g_log;
uint32_t g_obj = 0;
std::string Hex(uint32_t v) {
  char b[16];
  std::snprintf(b, sizeof b, "%X", v);
  return b;
}
int StubCtor(const Wwe2k14EquivHost* h) {
  g_log.push_back(std::string("ctor(") + (uint32_t(h->get_gpr(3)) == g_obj ? "obj" : "?") + "," + std::to_string(uint32_t(h->get_gpr(4))) + ")");
  return 1;
}
int StubUniverse(const Wwe2k14EquivHost* h) {
  g_log.push_back("universe");
  h->set_gpr(3, uint64_t(g_test->I(*g_case, "universe")));
  return 1;
}
template <uint32_t A>
int StubFactory(const Wwe2k14EquivHost* h) {
  g_log.push_back("factory " + Hex(A) + "(" + std::to_string(uint32_t(h->get_gpr(3))) + ")");
  return 1;
}
int StubSlot0(const Wwe2k14EquivHost* h) {
  g_log.push_back(std::string("slot0(") + (uint32_t(h->get_gpr(3)) == g_obj ? "obj" : "?") + "," + std::to_string(uint32_t(h->get_gpr(4))) + ")");
  return 1;
}

int Game(const Test& t, const Case& c, Out& out, std::string&) {
  g_log.clear();
  g_obj = H->scratch(80, 16);
  std::memset(G(g_obj), 0, 80);
  W32(kKindWord, 0x7777u);
  H->set_gpr(3, g_obj), H->set_gpr(4, uint64_t(t.I(c, "kind"))), H->set_gpr(5, t.I(c, "fac") ? kFacB : kFacA);
  const int rc = H->call(t.target);
  if (rc != 1) return rc;
  std::string s;
  for (size_t i = 0; i < g_log.size(); ++i) s += (i ? ";" : "") + g_log[i];
  out["calls"] = s;
  out["kind"] = IntText(R32(g_obj + 68)), out["factory"] = HexText(R32(g_obj + 72)), out["kind_word"] = IntText(R32(kKindWord));
  out["r3"] = uint32_t(H->get_gpr(3)) == g_obj ? "obj" : HexText(uint32_t(H->get_gpr(3)));
  return 1;
}

// `three_only` = the planted twin: the Universe rule turns kind 3 only (not 4).
void Model(const Test& t, const Case& c, Out& out, bool three_only) {
  const uint32_t kind = uint32_t(t.I(c, "kind")), uni = uint32_t(t.I(c, "universe")), fac = t.I(c, "fac") ? kFacB : kFacA;
  const uint32_t k = (uni != 0 && (kind == 3 || (kind == 4 && !three_only))) ? 15 : kind;
  out["calls"] = "ctor(obj,4);universe;factory " + Hex(fac) + "(" + std::to_string(uni) + ");slot0(obj,1)";
  out["kind"] = IntText(k), out["factory"] = HexText(fac), out["kind_word"] = IntText(k), out["r3"] = "obj";
}
void Ours(const Test& t, const Case& c, Out& out) { Model(t, c, out, false); }
void OursTwin3Only(const Test& t, const Case& c, Out& out) { Model(t, c, out, true); }

std::vector<std::pair<uint32_t, StubFn>> Stubs() {
  return {{0x82C3A298, StubCtor}, {0x82B5AA48, StubUniverse}, {kFacA, StubFactory<kFacA>}, {kFacB, StubFactory<kFacB>}, {kSlot0, StubSlot0}};
}
std::vector<Indirect> Decl() {
  return {{0x8225E790, 0x80, {kFacA, kFacB}}, {0x8225E790, 0x98, {kSlot0}}};
}

}  // namespace seqsw

namespace startup {

constexpr uint32_t kTable = 0x83625298, kState = 0x839246FC, kVisited = 0x839246B8, kRows = 14, kBudget = 40;
constexpr uint32_t kDone = 0x823BE810, kAnswer = 0x829F80D8, kDelete = 0x823BE7A0, kHeap = 0x82C2DE28;
constexpr uint32_t kFacs[] = {0x82803F08, 0x82803DA0, 0x827FFDA8, 0x82803618, 0x82802C88, 0x828020A0, 0x82800070, 0x827FFE38, 0x827FF998};
constexpr uint32_t kHooks[] = {0x828036A8, 0x82800158, 0x827FFA08, 0x827FF440, 0x8341D4A0};
// docs\systems\menus.md section 6, the "next yes / no" column, every row the page's (rows 10 and 11: 5 / 5, put on the page by the
// EQUIVINDIRECT review from the table words; the model reads no next state from the image, so a wrong row of the page refutes)
constexpr int kYes[kRows] = {1, 3, 3, 4, 5, 10, 5, 5, 12, 5, 5, 5, 13, 9};
constexpr int kNo[kRows] = {1, 7, 3, 4, 5, 6, 5, 8, 9, 5, 5, 5, 13, 9};

std::vector<Field> Fields() {
  std::vector<Field> f;
  f.push_back(IntField("state", 0, 13, 0, {0, 5, 10, 11}));
  f.push_back(IntField("have_step", 0, 1, 1));
  f.push_back(IntField("done", 0, 2, 1, {0, 1}));
  f.push_back(IntField("answer", 0, 2, 1, {0, 1}));
  f.push_back(IntField("forced", 0, 2, 0, {0, 1}));
  f.push_back(IntField("fac_ret", 0, 1, 1));
  f.push_back(IntField("hook_ret", 0, 2, 1, {0, 1}));
  return f;
}

std::vector<std::string> g_log;
uint32_t g_obj = 0;
int g_n = 0;
std::string Hex(uint32_t v) {
  char b[16];
  std::snprintf(b, sizeof b, "%X", v);
  return b;
}
int StubDone(const Wwe2k14EquivHost* h) {
  g_log.push_back("done");
  h->set_gpr(3, uint64_t(g_test->I(*g_case, "done")));
  return 1;
}
int StubAnswer(const Wwe2k14EquivHost* h) {
  g_log.push_back("answer");
  h->set_gpr(3, uint64_t(g_test->I(*g_case, "answer")));
  return 1;
}
int StubDelete(const Wwe2k14EquivHost* h) {
  g_log.push_back("delete(" + std::to_string(uint32_t(h->get_gpr(4))) + ")");
  return 1;
}
int StubHeap(const Wwe2k14EquivHost*) { return 1; }
template <uint32_t A>
int StubFac(const Wwe2k14EquivHost* h) {
  g_log.push_back("fac " + Hex(A));
  ++g_n;
  h->set_gpr(3, (g_n > int(kBudget) || g_test->I(*g_case, "fac_ret")) ? g_obj : 0);
  return 1;
}
template <uint32_t A>
int StubHook(const Wwe2k14EquivHost* h) {
  g_log.push_back("hook " + Hex(A));
  ++g_n;
  h->set_gpr(3, g_n > int(kBudget) ? 1 : uint64_t(g_test->I(*g_case, "hook_ret")));
  return 1;
}

int Game(const Test& t, const Case& c, Out& out, std::string&) {
  g_log.clear(), g_n = 0;
  const uint32_t s = H->scratch(80, 16);
  g_obj = H->scratch(16, 16);
  const uint32_t vt = H->scratch(64, 16);
  std::memset(G(s), 0, 80), std::memset(G(g_obj), 0, 16), std::memset(G(vt), 0, 64);
  W32(g_obj, vt), W32(vt + 0, kDelete), W32(vt + 36, kDone), W32(vt + 48, kAnswer);
  W32(s + 64, t.I(c, "have_step") ? g_obj : 0), W32(s + 68, uint32_t(t.I(c, "forced")));
  W32(kState, uint32_t(t.I(c, "state")));
  for (uint32_t i = 0; i < kRows; ++i) W8(kVisited + i, 0);
  H->set_gpr(3, s);
  const int rc = H->call(t.target);
  if (rc != 1) return rc;
  std::string l;
  for (size_t i = 0; i < g_log.size(); ++i) l += (i ? ";" : "") + g_log[i];
  out["calls"] = l;
  out["state"] = IntText(R32(kState)), out["forced"] = IntText(R32(s + 68));
  out["step"] = R32(s + 64) == 0 ? "none" : R32(s + 64) == g_obj ? "step" : HexText(R32(s + 64));
  std::string v;
  for (uint32_t i = 0; i < kRows; ++i) v += char('0' + R8(kVisited + i));
  out["visited"] = v;
  const uint32_t r = uint32_t(H->get_gpr(3));
  out["r3"] = r == g_obj ? "step" : IntText(r);
  return 1;
}

// `swap5` = the planted twin: state 5's yes / no next states swapped.
void Model(const Test& t, const Case& c, Out& out, bool swap5) {
  int state = int(t.I(c, "state"));
  uint32_t forced = uint32_t(t.I(c, "forced"));
  bool step = t.I(c, "have_step") != 0;
  const uint32_t done = uint32_t(t.I(c, "done")), answer = uint32_t(t.I(c, "answer"));
  std::string visited(kRows, '0');
  std::vector<std::string> log;
  int n = 0;
  auto next = [&](int s, bool yes) -> int {
    int y = kYes[s], no = kNo[s];
    if (s == 5 && swap5) std::swap(y, no);
    return yes ? y : no;
  };
  uint32_t ret = 0;
  auto finish = [&] {
    std::string l;
    for (size_t i = 0; i < log.size(); ++i) l += (i ? ";" : "") + log[i];
    out["calls"] = l;
    out["state"] = IntText(state), out["forced"] = IntText(forced), out["step"] = step ? "step" : "none", out["visited"] = visited;
    out["r3"] = step && ret == 0xFFFFFFFFu ? "step" : IntText(ret);
  };
  if (step) {
    log.push_back("done");
    if (done == 0) return ret = 0, finish();
  }
  for (;;) {
    const int old = state;   // the row pointer is taken before the answer: the hook is the LEAVING state's (row +12 of the state left)
    if (step) {
      log.push_back("answer");
      state = next(state, answer != 0);
      if (forced != 0) state = 11, forced = 0;
    } else {
      state = next(state, true);
    }
    const uint32_t hook = R32(kTable + 16u * uint32_t(old) + 12);
    if (hook) {
      log.push_back("hook " + Hex(hook));
      ++n;
      const uint32_t r = n > int(kBudget) ? 1u : uint32_t(t.I(c, "hook_ret"));
      if (r == 1) return ret = 1, finish();
    }
    if (step) log.push_back("delete(1)");
    step = false;
    const uint32_t fac = R32(kTable + 16u * uint32_t(state));
    if (fac) {
      log.push_back("fac " + Hex(fac));
      ++n;
      step = n > int(kBudget) || t.I(c, "fac_ret") != 0;
    }
    visited[size_t(state)] = '1';
    if (step) break;
  }
  ret = 0xFFFFFFFFu;
  finish();
}
void Ours(const Test& t, const Case& c, Out& out) { Model(t, c, out, false); }
void OursTwinSwap5(const Test& t, const Case& c, Out& out) { Model(t, c, out, true); }

std::vector<std::pair<uint32_t, StubFn>> Stubs() {
  std::vector<std::pair<uint32_t, StubFn>> v = {{kDone, StubDone}, {kAnswer, StubAnswer}, {kDelete, StubDelete}, {kHeap, StubHeap}};
  v.push_back({kFacs[0], StubFac<kFacs[0]>}), v.push_back({kFacs[1], StubFac<kFacs[1]>}), v.push_back({kFacs[2], StubFac<kFacs[2]>});
  v.push_back({kFacs[3], StubFac<kFacs[3]>}), v.push_back({kFacs[4], StubFac<kFacs[4]>}), v.push_back({kFacs[5], StubFac<kFacs[5]>});
  v.push_back({kFacs[6], StubFac<kFacs[6]>}), v.push_back({kFacs[7], StubFac<kFacs[7]>}), v.push_back({kFacs[8], StubFac<kFacs[8]>});
  v.push_back({kHooks[0], StubHook<kHooks[0]>}), v.push_back({kHooks[1], StubHook<kHooks[1]>}), v.push_back({kHooks[2], StubHook<kHooks[2]>});
  v.push_back({kHooks[3], StubHook<kHooks[3]>}), v.push_back({kHooks[4], StubHook<kHooks[4]>});
  return v;
}
std::vector<Indirect> Decl() {
  Indirect fac{0x827DCDB0, 0x114, {}}, hook{0x827DCDB0, 0xCC, {}};
  // S111 EQUIVSAFE review: a declared target no run reaches keeps a test from PROVEN (an arm of the call never ran), so the factory site
  // declares the 7 row factories a next state can build: not rows 0 and 2 (kFacs[0] at table +0, kFacs[2] at +32: no next-state column
  // names state 0 or 2). Their stubs stay: reached anyway, the site's entry is undeclared there (NOT-ISOLABLE).
  for (uint32_t a : kFacs)
    if (a != kFacs[0] && a != kFacs[2]) fac.targets.push_back(a);
  for (uint32_t a : kHooks) hook.targets.push_back(a);
  return {{0x827DCDB0, 0x28, {kDone}}, {0x827DCDB0, 0x7C, {kAnswer}}, hook, {0x827DCDB0, 0xF4, {kDelete}}, fac};
}

}  // namespace startup

void AddIndirect(std::vector<Test>& v) {
  Test a;
  a.name = "switch_seq", a.target = 0x8225E790, a.fields = seqsw::Fields(), a.stubs = seqsw::Stubs(), a.indirect = seqsw::Decl();
  a.what = "EQUIVINDIRECT Q1.3: switch_sequence (kind rule 3 / 4 -> 15 under Universe, order of the factory and the overlay's vslot 0) vs menu_exits 1 (indirect calls declared)";
  a.game = seqsw::Game, a.ours = seqsw::Ours;
  v.push_back(a);
  Test a2 = a;
  a2.name = "switch_seq.twin_3only", a2.what = "planted twin: the Universe rule turns kind 3 only", a2.ours = seqsw::OursTwin3Only, a2.twin_of = "switch_seq";
  v.push_back(a2);
  // S111 EQUIVSAFE planted tests (each must end NOT-ISOLABLE, never PROVEN): the declaration names a target the call does not reach.
  // wrongdecl: site +80 declared {kFacA, kSlot0}: fac=1 really reaches kFacB (stubbed, so registered): the entry's lr names the site, the
  // target is undeclared there (tools\equiv\indirect_seen.py). nostub: kFacB is not stubbed either (declared kFacA / kSlot0 only, no stub for
  // kFacB): the real function is neither allowed nor stubbed, so the indirect call ends in the SDK's InvalidFunctionTrap (exit 9).
  Test a3 = a;
  a3.name = "switch_seq.plant_wrongdecl", a3.what = "planted: site +80 declares a wrong target (kFacB is really reached)", a3.twin_of = "";
  a3.indirect = {{0x8225E790, 0x80, {seqsw::kFacA, seqsw::kSlot0}}, {0x8225E790, 0x98, {seqsw::kSlot0}}};
  v.push_back(a3);
  Test a4 = a3;
  a4.name = "switch_seq.plant_nostub", a4.what = "planted: the real target kFacB is neither declared nor stubbed";
  a4.stubs.erase(std::remove_if(a4.stubs.begin(), a4.stubs.end(), [](const auto& s) { return s.first == seqsw::kFacB; }), a4.stubs.end());
  v.push_back(a4);
  Test b;
  b.name = "startup_step", b.target = 0x827DCDB0, b.fields = startup::Fields(), b.stubs = startup::Stubs(), b.indirect = startup::Decl();
  b.what = "EQUIVINDIRECT Q2.4: the startup stepper over the 14-row table (next by answer, forced 11, hook, delete, factory) vs menus.md section 6 (indirect calls declared)";
  b.game = startup::Game, b.ours = startup::Ours;
  v.push_back(b);
  Test b2 = b;
  b2.name = "startup_step.twin_swap5", b2.what = "planted twin: the title state's yes / no next states swapped", b2.ours = startup::OursTwinSwap5, b2.twin_of = "startup_step";
  v.push_back(b2);
}
