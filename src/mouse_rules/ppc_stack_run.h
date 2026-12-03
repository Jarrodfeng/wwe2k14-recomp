// ppc_stack_run: the words a guest function writes into its own stack frame, decoded at run time from the instructions in the
// player's own image (S114 PARTGRID review; rule 1: a table the game builds in its code is read from the image when it is needed,
// never copied into our source). Pure: takes a word reader (rd(guest address) -> the big-endian word), so a host unit runs it over a
// planted instruction run.
// The model is q stacktables' (tools\q\qstacktables.py), cut to what a straight table builder uses:
// - registers hold a constant (li / lis / addi / ori on one), a stack address (addi rD,r1,N; addi on one), the entry r3 (the object;
//   mr / `rotlwi rD,rS,0` copy it) or a word loaded through it (lwz rD,K(obj): the object's word K, read by the caller when it uses the
//   table, as the game reads it when it builds the table);
// - stw / std store into the frame through r1 or a stack address (the last store of a word wins: the walk is in program order);
// - a call forgets r0 / r3..r12, except the prologue's `mflr r12` + `bl` (the register save helper, which sets none);
// - a forward conditional branch saves its state for its target; a target takes the states that reach it (a register they disagree on
//   is forgotten); `b` ends the path (an epilogue: the next instruction is reached only by a branch, or not at all);
// - ANY other instruction, a backward branch, a store through r1 after r1 moved, too many branch targets, or a word of the window that
//   no store wrote or whose last store held an unknown register fails the decode: the caller then serves nothing (fail closed).
#pragma once

#include <cstdint>

namespace wwe2k14::ppc_stack_run {

// One decoded word: a constant, or (field != 0) the object's word at +field, read when the word is used.
struct Word {
  int32_t v = 0;
  uint16_t field = 0;
  bool set = false;
};

namespace detail {
enum Kind : uint8_t { kUnknown = 0, kConst, kObj, kField, kSp };
struct Val {
  Kind k = kUnknown;
  int32_t v = 0;
  bool operator==(const Val& o) const { return k == o.k && v == o.v; }
};
struct State {
  Val r[32];
  bool sp_moved = false;  // r1 changed after the frame push (an epilogue): a store through r1 is no longer the frame
  bool live = false;      // the walk reaches this instruction
};
inline State Merge(const State& a, const State& b) {
  if (!a.live) return b;
  if (!b.live) return a;
  State m = a;
  for (int i = 0; i < 32; ++i)
    if (!(a.r[i] == b.r[i])) m.r[i] = Val{};
  m.sp_moved = a.sp_moved || b.sp_moved;
  return m;
}
inline int32_t S16(uint32_t w) { return int32_t(int16_t(uint16_t(w & 0xFFFFu))); }
inline int32_t Add(int32_t a, int32_t b) { return int32_t(uint32_t(a) + uint32_t(b)); }
constexpr uint32_t kMflrR12 = 0x7D8802A6u;
constexpr int kTargets = 16;
}  // namespace detail

// Walks [from, to) with r3 = the object at entry and fills out[i] = the word at sp + lo + 4 i (i < n). False = not decoded (above).
template <class Rd>
bool Decode(const Rd& rd, uint32_t from, uint32_t to, int32_t lo, int n, Word* out) {
  using namespace detail;
  if (n <= 0 || to <= from || ((to - from) & 3u) || (to - from) / 4u > 8192u) return false;
  for (int i = 0; i < n; ++i) out[i] = Word{};
  uint32_t tgt[kTargets];
  State saved[kTargets];
  int nt = 0;
  State s;
  s.live = true;
  s.r[3] = Val{kObj, 0};
  const auto save = [&](uint32_t t, const State& st) {
    if (t >= to) return true;  // out of the window (an early return): nothing to carry
    for (int i = 0; i < nt; ++i)
      if (tgt[i] == t) return saved[i] = Merge(saved[i], st), true;
    if (nt == kTargets) return false;
    tgt[nt] = t, saved[nt] = st, ++nt;
    return true;
  };
  const auto put = [&](int32_t off, const Val& v) {
    if (off < lo || ((off - lo) & 3)) return;
    const int i = (off - lo) / 4;
    if (i >= n) return;
    out[i] = v.k == kConst ? Word{v.v, 0, true}
             : v.k == kField && v.v > 0 && v.v < 0x10000 ? Word{0, uint16_t(v.v), true}
                                                         : Word{};
  };
  uint32_t prev = 0;
  for (uint32_t pc = from; pc < to; pc += 4) {
    for (int i = 0; i < nt; ++i)
      if (tgt[i] == pc) s = Merge(s, saved[i]);
    if (!s.live) {
      prev = 0;
      continue;  // not reached along the forward walk
    }
    const uint32_t w = rd(pc), op = w >> 26, d = (w >> 21) & 31u, a = (w >> 16) & 31u, b = (w >> 11) & 31u;
    switch (op) {
      case 14:    // addi (li when rA = 0)
      case 15: {  // addis (lis)
        const int32_t imm = op == 14 ? S16(w) : int32_t((w & 0xFFFFu) << 16);
        if (d == 1) {
          if (a != 1) return false;
          s.sp_moved = true;  // the epilogue's addi r1,r1,N
          break;
        }
        Val v{};
        if (a == 0) v = Val{kConst, imm};
        else if (a == 1 && op == 14 && !s.sp_moved) v = Val{kSp, imm};
        else if (s.r[a].k == kConst) v = Val{kConst, Add(s.r[a].v, imm)};
        else if (s.r[a].k == kSp && op == 14) v = Val{kSp, Add(s.r[a].v, imm)};
        s.r[d] = v;
        break;
      }
      case 24: {  // ori rA,rS,uimm (nop = ori r0,r0,0)
        if (a == 1) return false;
        const Val src = s.r[d];
        s.r[a] = (w & 0xFFFFu) == 0 ? src : src.k == kConst ? Val{kConst, int32_t(uint32_t(src.v) | (w & 0xFFFFu))} : Val{};
        break;
      }
      case 21: {  // rlwinm: `rotlwi rA,rS,0` copies; any other shape leaves rA unknown
        if (a == 1) return false;
        const bool copy = b == 0 && ((w >> 6) & 31u) == 0 && ((w >> 1) & 31u) == 31 && !(w & 1u);
        s.r[a] = copy ? s.r[d] : Val{};
        break;
      }
      case 31: {
        const uint32_t xo = (w >> 1) & 1023u;
        if (xo == 444 && d == b && !(w & 1u)) {  // mr rA,rS (or rA,rS,rS)
          if (a == 1) return false;
          s.r[a] = s.r[d];
          break;
        }
        if (xo == 339 && d != 1) {  // mfspr (mflr)
          s.r[d] = Val{};
          break;
        }
        return false;
      }
      case 32: {  // lwz rD,K(rA)
        if (d == 1) return false;
        const Val base = a ? s.r[a] : Val{};
        s.r[d] = base.k == kObj ? Val{kField, Add(base.v, S16(w))} : Val{};
        break;
      }
      case 36:    // stw rS,K(rA)
      case 62: {  // std rS,K(rA) (DS form, XO 0)
        if (op == 62 && (w & 3u)) return false;
        int32_t base = 0;
        if (a == 1) {
          if (s.sp_moved) return false;
        } else if (a && s.r[a].k == kSp) {
          base = s.r[a].v;
        } else {
          break;  // a store through another pointer: not the frame
        }
        const int32_t off = Add(base, op == 36 ? S16(w) : S16(w & ~3u));
        const Val& v = s.r[d];
        if (op == 36) {
          put(off, v);
        } else if (v.k == kConst) {  // a 64-bit constant (li sign-extends): the high word, then the low
          put(off, Val{kConst, v.v < 0 ? -1 : 0}), put(Add(off, 4), v);
        } else {
          put(off, Val{}), put(Add(off, 4), Val{});
        }
        break;
      }
      case 37:  // stwu r1,-N(r1): the frame push (a stack-relative model: nothing moves)
        if (d != 1 || a != 1 || s.sp_moved) return false;
        break;
      case 10:  // cmplwi
      case 11:  // cmpwi: no register written
        break;
      case 16: {  // bc
        if (w & 3u) return false;  // absolute / link forms
        const uint32_t t = pc + uint32_t(S16(w & ~3u));
        if (t <= pc || !save(t, s)) return false;
        if ((d & 0x14u) == 0x14u) s.live = false;  // branch always
        break;
      }
      case 18: {  // b / bl
        if (w & 2u) return false;
        if (w & 1u) {
          if (prev != kMflrR12) {
            s.r[0] = Val{};
            for (int r = 3; r <= 12; ++r) s.r[r] = Val{};
          }
          break;
        }
        int32_t li = int32_t(w & 0x03FFFFFCu);
        if (li & 0x02000000) li -= 0x04000000;
        const uint32_t t = pc + uint32_t(li);
        if (t <= pc || !save(t, s)) return false;
        s.live = false;
        break;
      }
      default:
        return false;
    }
    prev = w;
  }
  for (int i = 0; i < n; ++i)
    if (!out[i].set) return false;
  return true;
}

}  // namespace wwe2k14::ppc_stack_run
