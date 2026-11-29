// S111 BUDGET: unit for src/mouse_smart_core.h (the SmartMenu lists' press step: the walk by list position, the accept, the
// wheel, the gate, the press budget's lapse) over a fake SmartMenu (its live list record, src\menu_scroll.h) and a frame
// clock. Pure: no game, no SDK.
//   mouse_smart_unit                 run every case (exit 0 = all pass)
//   mouse_smart_unit --plant NAME    NAME = budget_kept (the press budget survives a new list and the step's expiry, as
//                                    MOUSEBOX built it): the checks must SEE the plant, so it exits 1 (prove: expect-fail)
#include <atomic>
#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include <vector>

#include "../../src/mouse_smart_core.h"
#include "mouse_budget_cases.h"  // the budget-scope case every mouse core's unit runs

namespace sc = wwe2k14::mouse_smart_core;
namespace ms = wwe2k14::menu_scroll;
namespace ma = wwe2k14::mouse_ask;

static int g_fail = 0;
#define CHECK(c, ...)                          \
  do {                                         \
    if (!(c)) {                                \
      ++g_fail;                                \
      std::printf("FAIL line %d: ", __LINE__); \
      std::printf(__VA_ARGS__);                \
      std::printf("\n");                       \
    }                                          \
  } while (0)

struct BudgetKeptTraits : sc::Traits {
  static void LapseBudget(int&) {}
};

// The press step's state, as src\mouse_menu.h State holds it.
struct St {
  ma::AskCell ask;
  ma::CountCell wheel;
  int active_target = -2, presses = 0;
  uint64_t next_frame = 0;
  uint32_t step_sm = 0, step_list = 0;
  uint64_t step_frame = 0;
};

constexpr uint32_t kSm = 0x50000000;

// The fake SmartMenu: context 0 live, its list record (scroll, count, the item map), the cursor item, the open list.
struct Env {
  std::map<uint32_t, uint32_t> mem;
  int cursor = 0;
  uint32_t list = 10;
  bool ramp_busy = false;
  uint32_t Rd(uint32_t a) const {
    auto it = mem.find(a);
    return it == mem.end() ? 0u : it->second;
  }
  int Cursor(uint32_t) const { return cursor; }
  void StoreCursor(uint32_t, int item) { cursor = item; }
  uint32_t List(uint32_t) const { return list; }
  bool RampBusy(uint32_t) const { return ramp_busy; }
  void SetList(const std::vector<int>& items, int scroll) {
    mem[kSm + ms::kContextOffset] = 0;
    const uint32_t rec = ms::ListRecord(kSm, 0);
    mem[rec] = uint32_t(scroll);
    mem[rec + ms::kListItemCountOffset] = uint32_t(items.size());
    for (size_t p = 0; p < items.size(); ++p) mem[rec + ms::kListItemMapOffset + 4 * uint32_t(p)] = uint32_t(items[p]);
  }
};

// One game frame with the mixin filling: the press bits played as the list input would (UP / DOWN = the item one list position
// up / down, the accept recorded with the cursor item).
template <class T>
struct Sim {
  Env env;
  St s;
  uint64_t frame = 1000;
  bool open = true, ignore_moves = false, done = false;
  std::vector<int> accepted;
  int presses_seen = 0;
  Sim() { env.SetList({0, 2, 3, 5, 7, 8}, 0); }
  uint32_t Fill() {
    ++frame;
    done = false;
    const uint32_t bits = sc::Step<T>(s, env, kSm, open, frame, done);
    const auto rd = [this](uint32_t a) { return env.Rd(a); };
    if (bits & (sc::kPressUp | sc::kPressDown)) {
      ++presses_seen;
      const int pos = ms::ListPosOf(kSm, rd, env.cursor), to = ms::ListItemAt(kSm, rd, pos + (bits & sc::kPressDown ? 1 : -1));
      if (!ignore_moves && to >= 0) env.cursor = to;
    }
    if (bits & sc::kPressAccept) accepted.push_back(env.cursor);
    return bits;
  }
  void Frames(int n) {
    for (int i = 0; i < n; ++i) Fill();
  }
};

template <class T>
static void RunAll() {
  // 1. A hover far away: the cursor goes on the target's neighbour by list position and one DOWN lands on it; nothing accepted.
  {
    Sim<T> m;
    m.s.ask.Aim(7, ma::Src::kOs);  // item 7 = position 4
    m.Frames(6);
    CHECK(m.env.cursor == 7 && m.accepted.empty() && m.presses_seen == 1, "hover item 7: cursor %d, accepts %zu, presses %d",
          m.env.cursor, m.accepted.size(), m.presses_seen);
    CHECK(m.s.ask.Load().target < 0 && m.done, "the hover is spent on reaching the item and the step is done");
  }
  // 2. A click: walked to, accepted once.
  {
    Sim<T> m;
    m.s.ask.Click(3, ma::Src::kOs);
    m.Frames(8);
    CHECK(m.accepted.size() == 1 && m.accepted[0] == 3, "click item 3: accepts %zu", m.accepted.size());
  }
  // 3. The gate closed (a message box over the list): the asks are dropped, nothing pressed, done.
  {
    Sim<T> m;
    m.s.ask.Click(5, ma::Src::kOs);
    m.s.wheel.Set(2, ma::Src::kOs);
    m.open = false;
    m.Frames(1);
    m.open = true;
    m.Frames(6);
    CHECK(m.accepted.empty() && m.env.cursor == 0 && m.s.wheel.Load().n == 0 && m.s.ask.Load().target < 0,
          "gate closed: asks dropped (cursor %d, accepts %zu)", m.env.cursor, m.accepted.size());
  }
  // 4. The wheel: one notch = one DOWN, two frames apart; no press while the row slide runs.
  {
    Sim<T> m;
    m.s.wheel.Set(2, ma::Src::kOs);
    m.env.ramp_busy = true;
    m.Frames(3);
    CHECK(m.presses_seen == 0, "no press while the row slide runs (%d)", m.presses_seen);
    m.env.ramp_busy = false;
    m.Frames(4);
    CHECK(m.presses_seen == 2 && m.env.cursor == 3, "two notches: two DOWN presses (%d, cursor %d)", m.presses_seen, m.env.cursor);
  }
  // 5. A target the list does not hold (item 4 is not accepted into it): dropped, nothing pressed.
  {
    Sim<T> m;
    m.s.ask.Click(4, ma::Src::kOs);
    m.Frames(4);
    CHECK(m.s.ask.Load().target < 0 && m.presses_seen == 0 && m.accepted.empty(), "item 4 not in the list: dropped");
  }
  // 6. A list read wrong (the game ignores our moves): given up after kMaxPresses presses.
  {
    Sim<T> m;
    m.ignore_moves = true;
    m.s.ask.Click(8, ma::Src::kOs);
    m.Frames(4 * sc::kMaxPresses);
    CHECK(m.presses_seen == sc::kMaxPresses && m.s.ask.Load().target < 0 && m.accepted.empty(),
          "an unreachable item: %d presses then dropped", m.presses_seen);
  }
  // 7. S111 BUDGET (tools\input_scripts\mouse_budget_cases.h): the budget belongs to one visit of one list. kMaxPresses + 4
  //    lapses (in turn the step not run for longer than its expiry, and another list opened), each with the cursor on item 0
  //    and a click on item 2 (one walking press), are each accepted.
  {
    struct Adapter {
      Sim<T> m;
      void Lapse(int i) {
        if (i % 2 == 0) m.frame += sc::kLapseFrames + 10;  // the list lost the input: the press step expired
        else m.env.list = m.env.list == 10 ? 11 : 10;    // another list of the SmartMenu
        m.env.cursor = 0;
      }
      void Click() { m.s.ask.Click(2, ma::Src::kOs); }
      void Frames(int n) { m.Frames(n); }
      size_t Accepts() const { return m.accepted.size(); }
    } a;
    const int n = sc::kMaxPresses + 4;
    const size_t got = mouse_budget::BudgetScopeAccepts(a, n);
    CHECK(got == size_t(n), "%d lapses, each clicked once on item 2: one accept each (accepts %zu)", n, got);
  }
}

int main(int argc, char** argv) {
  std::string plant;
  if (argc >= 3 && std::strcmp(argv[1], "--plant") == 0) plant = argv[2];
  if (plant.empty()) RunAll<sc::Traits>();
  else if (plant == "budget_kept") RunAll<BudgetKeptTraits>();
  else {
    std::printf("unknown plant %s\n", plant.c_str());
    return 2;
  }
  std::printf("mouse_smart_unit: %d failed%s%s\n", g_fail, plant.empty() ? "" : " (plant ",
              plant.empty() ? "" : (plant + ")").c_str());
  return g_fail ? 1 : 0;  // a planted twin is caught when this is 1 (the proof runs it as expect-fail)
}
