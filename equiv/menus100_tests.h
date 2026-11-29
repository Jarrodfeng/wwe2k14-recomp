// S111 M100-COMP (MENUS100 wave 2): the menu questions the equivalence tester answers, one header each, registered here. Included by
// equiv_tests.cpp inside namespace equiv, after the Test / Field types and the placement namespace; AddMenus100 is called by Tests().
// (Our own headers come in through menus100_pre.h at the top of equiv_tests.cpp: nothing is #included from here.)
#include "menu_lookup_test.h"     // Q5.3: sub_83424808 vs src\menu_goto_core.h
#include "resolver_gate_test.h"   // Q3.5: sub_8283A900 (the resolver's code-1497 test) vs src\launch_gate.h ResolverGate
#include "text_bank_test.h"       // Q11.1: GetString sub_822563F8, id -> key slot, vs the note's rule
#include "menu_pulse_test.h"      // Q12.4: the selected-row pulse ramp step sub_823BBD10 vs the MC_PULSE rule
#include "menu_codes_test.h"      // Q6.2 / Q6.3: sub_8283A990 (code -> match type), sub_8283ABD8 (sequence 75 / 80 / 81)
#include "sound_code_test.h"      // Q10.4: the menu sound code sub_823BCFD8, press bit -> code, vs menus.md section 5
#include "indirect_cases.h"       // EQUIVINDIRECT Q1.3 / Q2.4: switch_sequence and the startup stepper (indirect calls declared); AddIndirect

void AddMenus100(std::vector<Test>& v) {
  Test a;
  a.name = "menu_lookup", a.target = 0x83424808, a.fields = lookup::Fields();
  a.what = "M100-COMP Q5.3: the flow table (menu, item) lookup vs src\\menu_goto_core.h ReadTableWith / MarkSeen (ours called directly)";
  a.game = lookup::Game, a.ours = lookup::Ours;
  v.push_back(a);
  Test a2 = a;
  a2.name = "menu_lookup.twin_noindex", a2.what = "planted twin: the lookup ignores the menu's index range", a2.ours = lookup::OursTwinNoIndex, a2.twin_of = "menu_lookup";
  v.push_back(a2);
  Test b;
  b.name = "resolver_1497", b.target = 0x8283A900, b.fields = resolvergate::Fields();
  b.what = "M100-COMP Q3.5: the resolver's code-1497 test (SM+364 <= 100 signed) vs src\\launch_gate.h ResolverGate (ours called directly)";
  b.game = resolvergate::Game, b.ours = resolvergate::Ours;
  v.push_back(b);
  Test b2 = b;
  b2.name = "resolver_1497.twin_unsigned", b2.what = "planted twin: the menu compared unsigned", b2.ours = resolvergate::OursTwinUnsigned, b2.twin_of = "resolver_1497";
  v.push_back(b2);
  Test c;
  c.name = "text_bank", c.target = 0x822563F8, c.fields = textbank::Fields(), c.stubs = textbank::Stubs();
  c.what = "M100-COMP Q11.1: GetString's id -> key slot (40000..79999 by 60000 / 50000 / 45000) vs the MENUS100_INV note's rule (a model; list lookup stubbed)";
  c.game = textbank::Game, c.ours = textbank::Ours;
  v.push_back(c);
  Test c2 = c;
  c2.name = "text_bank.twin_swap", c2.what = "planted twin: the 50000 and 45000 slots swapped", c2.ours = textbank::OursTwinSwap, c2.twin_of = "text_bank";
  v.push_back(c2);
  Test d;
  d.name = "menu_pulse", d.target = 0x823BBD10, d.fields = pulse::Fields();
  d.what = "MC_PULSE Q12.4: the selected-row pulse ramp step (linear ping-pong per channel, clamped turns, x dt) vs the note's rule (a model)";
  d.game = pulse::Game, d.ours = pulse::Ours;
  v.push_back(d);
  Test d2 = d;
  d2.name = "menu_pulse.twin_noclamp", d2.what = "planted twin: the ramp turns without clamping to the bound", d2.ours = pulse::OursTwinNoClamp, d2.twin_of = "menu_pulse";
  v.push_back(d2);
  Test s;
  s.name = "sound_code", s.target = 0x823BCFD8, s.fields = soundcode::Fields(), s.stubs = soundcode::Stubs();
  s.what = "MENUTEST Q10.4: the menu sound code (press bit -> code 0 / 1 / 2 / 3 / 8, or none) vs the menus.md section 5 rule (a model; sound entry sub_8240AEC8 stubbed)";
  s.game = soundcode::Game, s.ours = soundcode::Ours;
  v.push_back(s);
  Test s2 = s;
  s2.name = "sound_code.twin_shoulder", s2.what = "planted twin: LB / RB / LT / RT read as directions (code 2)", s2.ours = soundcode::OursTwinShoulder, s2.twin_of = "sound_code";
  v.push_back(s2);
  Test e;
  e.name = "setup_code_map", e.target = 0x8283A990, e.fields = menucodes::MapFields();
  e.what = "MENUTEST Q6.2: the screen code -> match type map (1330..1335 -> 0 3 13 14 35 15, 2000..2118 -> code - 2000, else 119) vs the menus.md section 7 rule (a model)";
  e.game = menucodes::MapGame, e.ours = menucodes::MapOurs;
  v.push_back(e);
  Test e2 = e;
  e2.name = "setup_code_map.twin_2118", e2.what = "planted twin: the setup range stops one short (2118 answers 119)", e2.ours = menucodes::MapOursTwin, e2.twin_of = "setup_code_map";
  v.push_back(e2);
  Test g;
  g.name = "seq_front", g.target = 0x8283ABD8, g.fields = menucodes::FrontFields(), g.stubs = menucodes::FrontStubs();
  g.what = "MENUTEST Q6.3: sequence 75 / 80 / 81 test (the exit 24 gate) vs src\\menu_goto_core.h IsFrontEndSeq (ours called directly; sequence id sub_82C3A170 stubbed)";
  g.game = menucodes::FrontGame, g.ours = menucodes::FrontOurs;
  v.push_back(g);
  Test g2 = g;
  g2.name = "seq_front.twin_no81", g2.what = "planted twin: 81 dropped", g2.ours = menucodes::FrontOursTwin, g2.twin_of = "seq_front";
  v.push_back(g2);
  Test h;
  h.name = "repeat_init", h.target = 0x82C4D8B8, h.fields = menucodes::RepeatFields();
  h.what = "MENUTEST Q3.6: a pad's hold-and-repeat record initialiser (words 1, 18, 2, 2, 0) vs the menus.md section 5 timings 18 / 2 / 2 / 0 (a model; straight-line: no branch to cover)";
  h.game = menucodes::RepeatGame, h.ours = menucodes::RepeatOurs;
  v.push_back(h);
  Test h2 = h;
  h2.name = "repeat_init.twin_17", h2.what = "planted twin: the first repeat after 17 updates", h2.ours = menucodes::RepeatOursTwin, h2.twin_of = "repeat_init";
  v.push_back(h2);
  AddIndirect(v);
}
