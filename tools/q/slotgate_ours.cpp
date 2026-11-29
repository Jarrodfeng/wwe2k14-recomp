// slotgate_ours: the OUR side of `q slotgate` (S111 SLOTLINTS): runs src\renderer_scene\stage_slot_vis.h SlotLookSkipped (the real header, compiled, not a copy)
// on every input line and prints 1 = skipped, 0 = drawn. Built by tools\q\qslotgate.py; reads stdin, one case per line:
//   slot flags arena phase w3934 st23112 look_byte1 w394C w3970 hide_ranges st22116 st22120 st22124 st21180 W0 W1 W2 W3
// flags = the 50001 record byte +6 (bit0 e, bit1 w, bit2 h, bit3 g). 0 game runs, no game data.
#include <cstdint>
#include <cstdio>

#include "stage_slot_vis.h"

int main() {
  unsigned slot, flags, arena, phase, a, b, c, d, e, f, g, h, i, j, k, l, m, n;
  while (std::scanf("%u %u %u %u %u %u %u %u %u %u %u %u %u %u %u %u %u %u", &slot, &flags, &arena, &phase, &a, &b, &c, &d, &e, &f, &g, &h, &i, &j, &k, &l, &m, &n) == 18) {
    rdr_scene::SlotVisWords w;
    w.known = true;
    w.phase = phase;
    w.w3934 = a;
    w.st23112 = b;
    w.look_byte1 = c != 0;
    w.w394C = d;
    w.w3970 = e;
    w.hide_ranges = f != 0;
    w.arena = arena;
    w.st22116 = g;
    w.st22120 = h;
    w.st22124 = i;
    w.st21180 = j;
    w.st21200[0] = k;
    w.st21200[1] = l;
    w.st21200[2] = m;
    w.st21200[3] = n;
    for (auto& list : w.hide) for (auto& x : list) x = 0xFFFF;
    for (auto& x : w.hide_always) x = 0xFFFF;
    uint8_t rec[rdr_scene::kStageRecordSize] = {};
    rec[6] = uint8_t(flags);
    rec[9] = 0x80;   // the head test passes (SlotRecordShown): the model exists and is not hidden
    std::printf("%d\n", rdr_scene::SlotLookSkipped(rec, slot, w) ? 1 : 0);
  }
  return 0;
}
