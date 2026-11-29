// S111 CENSUS: the function-entry memory census, pure part (std only; the unit tools\census\census_unit.cpp runs THIS code, the hook is src\census_host.h).
//
//   --wwe2k14_census=SPEC[;SPEC...]        (coverage build; also live: `cvar wwe2k14_census ...`)
//   SPEC  = 0xADDR[/N][@F0-F1]:ITEM[,ITEM...]
//           /N      log the first N hits (default 20)          @F0-F1  only hits whose guest frame is in F0..F1 (either side may be left out)
//   ITEM  = [label=]KIND(args)
//           u8(ADDR[,n[,step]]) u16(..) u32(..) f32(..)    n values read at ADDR, ADDR+step, ... (step defaults to the size; n up to 4096)
//           val(EXPR)                                      the value of EXPR
//           count255(ADDR,LEN) countnz(ADDR,LEN)           bytes of [ADDR, ADDR+LEN) equal to 255 / not zero
//           countalpha255(ADDR,LEN)                        the first byte of each 4 (byte 0 of a texel / palette entry) equal to 255
//   EXPR  = + - * over: rN (guest register at entry, r0..r31), a number (0x.. hex, else decimal), a label of an EARLIER item of the same SPEC
//           (its first value), (EXPR), and [EXPR] = the big-endian u32 word at address EXPR.   So `[[r5+4]+14]` = the word at ([r5+4])+14,
//           and `u16([r5+8],8)` = 8 halfwords at the address held in [r5+8].  Offsets are DECIMAL unless 0x.
// One log line per hit: `[wwe2k14][census] 0xADDR #n from 0xLR (frame F, thread T) label=value ...`. A read that cannot be done is `label=bad ptr 0xADDR`
// (Mem::Read says no: the host checks every page in the guest page table and copies under a fault guard, census_host.h HostMem); a length over 64 MiB or a
// label not yet set is `bad len` / `unset NAME`.
// What one call of an armed function does is OnHit below (pure, so the unit runs it): before the window it only waits, in the window it logs until the budget
// is spent, past the window end the spec is done unlogged; the call that ends a spec is handed back to the rest of the slow path (trace, coverage).
#pragma once
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace wwe2k14::census {

// Guest memory as the census sees it: the bytes in guest (big-endian) order; false = any byte of the range is not readable.
struct Mem {
  virtual ~Mem() = default;
  virtual bool Read(uint32_t addr, uint8_t* out, uint32_t n) const = 0;
};

constexpr uint64_t kMaxLen = 64ull << 20;
constexpr uint32_t kMaxCount = 4096;

struct Node {
  enum K { Num, Reg, Name, Load, Add, Sub, Mul } k = Num;
  uint64_t n = 0;  // Num value / Reg number
  int a = -1, b = -1;
  std::string name;
};
struct Expr {
  std::vector<Node> nodes;
  int root = -1;
};

struct Item {
  enum Kind { U8, U16, U32, F32, Val, Count255, CountNz, CountA255 } kind = Val;
  std::string label;
  Expr addr, len;  // Val keeps its expression in addr
  uint32_t count = 1, step = 0;
};

struct Spec {
  uint32_t addr = 0;
  int limit = 20;
  uint64_t f0 = 0, f1 = ~0ull;
  std::vector<Item> items;
  int hits = 0;
  bool done = false;
  uint32_t cov_epoch = 0;  // host: the coverage epoch this spec's function was last recorded in (OnHit)
  std::string text;
};

// What the slow path does with one call of an armed function (OnHit).
struct Entry {
  bool keep = true;     // the spec still wants calls: the function's word stays kTraced and the census takes this call (no trace, no coverage line)
  bool log = false;     // run the items, one line, hit number `hit`
  bool record = false;  // kept, and the coverage window has not recorded the function in this epoch yet: record it once
  bool passed = false;  // the frame is past the window end with budget left: the spec is done, unlogged
  int hit = 0;
};

// Called under the host's lock for each call of the spec's function. keep == false = the spec is spent (or its window is over): the host stores nothing
// and hands this call to the rest of the slow path, which records it in coverage / traces it and puts the function back on its fast path.
inline Entry OnHit(Spec& sp, uint64_t frame, uint32_t epoch) {
  Entry e;
  if (frame > sp.f1) {
    sp.done = true;
    e.keep = false;
    e.passed = true;
    return e;
  }
  if (frame >= sp.f0) {
    e.log = true;
    e.hit = ++sp.hits;
    if (e.hit >= sp.limit) {
      sp.done = true;
      e.keep = false;
    }
  }
  if (e.keep && sp.cov_epoch != epoch) {
    e.record = true;
    sp.cov_epoch = epoch;
  }
  return e;
}

struct Env {
  uint64_t gpr[32] = {};
  const Mem* mem = nullptr;
  std::vector<std::pair<std::string, uint64_t>> names;
  std::string fail;
};

namespace detail {

inline bool IsIdStart(char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_'; }
inline bool IsDigit(char c) { return c >= '0' && c <= '9'; }
inline bool IsIdChar(char c) { return IsIdStart(c) || IsDigit(c); }

// "r5" -> 5; -1 when not a register name (r0..r31).
inline int RegNumber(const std::string& s) {
  if (s.size() < 2 || s.size() > 3 || (s[0] != 'r' && s[0] != 'R')) return -1;
  int v = 0;
  for (size_t i = 1; i < s.size(); ++i) {
    if (!IsDigit(s[i])) return -1;
    v = v * 10 + (s[i] - '0');
  }
  return v <= 31 ? v : -1;
}

inline bool ParseNumber(const std::string& s, uint64_t& v) {
  if (s.empty()) return false;
  int base = 10;
  size_t i = 0;
  if (s.size() > 2 && s[0] == '0' && (s[1] == 'x' || s[1] == 'X')) {
    base = 16;
    i = 2;
  }
  v = 0;
  for (; i < s.size(); ++i) {
    const char c = s[i];
    const int d = IsDigit(c) ? c - '0' : (c >= 'a' && c <= 'f') ? c - 'a' + 10 : (c >= 'A' && c <= 'F') ? c - 'A' + 10 : 99;
    if (d >= base) return false;
    v = v * base + uint64_t(d);
    if (v > 0xFFFFFFFFFFull) return false;
  }
  return true;
}

struct ExprParser {
  const std::string& s;
  size_t i = 0;
  Expr& e;
  std::string err;
  int Push(Node n) {
    e.nodes.push_back(std::move(n));
    return int(e.nodes.size()) - 1;
  }
  int Unary() {
    if (i >= s.size()) {
      err = "expression ends early";
      return -1;
    }
    const char c = s[i];
    if (c == '[') {
      ++i;
      const int in = Sum();
      if (in < 0) return -1;
      if (i >= s.size() || s[i] != ']') {
        err = "missing ]";
        return -1;
      }
      ++i;
      Node n;
      n.k = Node::Load;
      n.a = in;
      return Push(n);
    }
    if (c == '(') {
      ++i;
      const int in = Sum();
      if (in < 0) return -1;
      if (i >= s.size() || s[i] != ')') {
        err = "missing )";
        return -1;
      }
      ++i;
      return in;
    }
    size_t j = i;
    if (IsDigit(c)) {
      while (j < s.size() && IsIdChar(s[j])) ++j;
      Node n;
      if (!ParseNumber(s.substr(i, j - i), n.n)) {
        err = "bad number '" + s.substr(i, j - i) + "'";
        return -1;
      }
      i = j;
      return Push(n);
    }
    if (IsIdStart(c)) {
      while (j < s.size() && IsIdChar(s[j])) ++j;
      const std::string w = s.substr(i, j - i);
      i = j;
      Node n;
      if (const int r = RegNumber(w); r >= 0) {
        n.k = Node::Reg;
        n.n = uint64_t(r);
      } else if (w.size() > 1 && (w[0] == 'r' || w[0] == 'R') && w.find_first_not_of("0123456789", 1) == std::string::npos) {
        err = "no register '" + w + "' (r0..r31)";
        return -1;
      } else {
        n.k = Node::Name;
        n.name = w;
      }
      return Push(n);
    }
    err = std::string("unexpected '") + c + "'";
    return -1;
  }
  int Prod() {
    int l = Unary();
    while (l >= 0 && i < s.size() && s[i] == '*') {
      ++i;
      const int r = Unary();
      if (r < 0) return -1;
      Node n;
      n.k = Node::Mul;
      n.a = l;
      n.b = r;
      l = Push(n);
    }
    return l;
  }
  int Sum() {
    int l = Prod();
    while (l >= 0 && i < s.size() && (s[i] == '+' || s[i] == '-')) {
      const char op = s[i++];
      const int r = Prod();
      if (r < 0) return -1;
      Node n;
      n.k = op == '+' ? Node::Add : Node::Sub;
      n.a = l;
      n.b = r;
      l = Push(n);
    }
    return l;
  }
};

inline bool ParseExpr(const std::string& s, Expr& out, std::string& err) {
  out = Expr{};
  ExprParser p{s, 0, out, {}};
  const int root = p.Sum();
  if (root >= 0 && p.i != s.size()) p.err = std::string("unexpected '") + s[p.i] + "'";
  if (root < 0 || !p.err.empty()) {
    err = p.err.empty() ? "bad expression" : p.err;
    return false;
  }
  out.root = root;
  return true;
}

// Splits at top-level commas (not inside () or []).
inline std::vector<std::string> SplitTop(const std::string& s, char sep) {
  std::vector<std::string> out;
  int depth = 0;
  std::string cur;
  for (char c : s) {
    if (c == '(' || c == '[') ++depth;
    if (c == ')' || c == ']') --depth;
    if (c == sep && depth == 0) {
      out.push_back(cur);
      cur.clear();
    } else {
      cur += c;
    }
  }
  out.push_back(cur);
  return out;
}

inline bool EvalNode(const Expr& e, int idx, Env& env, uint64_t& out) {
  const Node& n = e.nodes[size_t(idx)];
  uint64_t a = 0, b = 0;
  switch (n.k) {
    case Node::Num:
      out = n.n;
      return true;
    case Node::Reg:
      out = env.gpr[n.n & 31];
      return true;
    case Node::Name:
      for (const auto& kv : env.names) {
        if (kv.first == n.name) {
          out = kv.second;
          return true;
        }
      }
      env.fail = "unset " + n.name;
      return false;
    case Node::Load: {
      if (!EvalNode(e, n.a, env, a)) return false;
      const uint32_t addr = uint32_t(a);
      uint8_t w[4];
      if (!env.mem || addr < 0x1000 || !env.mem->Read(addr, w, 4)) {
        char buf[32];
        std::snprintf(buf, sizeof(buf), "bad ptr 0x%08X", addr);
        env.fail = buf;
        return false;
      }
      out = (uint32_t(w[0]) << 24) | (uint32_t(w[1]) << 16) | (uint32_t(w[2]) << 8) | w[3];
      return true;
    }
    case Node::Add:
    case Node::Sub:
    case Node::Mul:
      if (!EvalNode(e, n.a, env, a) || !EvalNode(e, n.b, env, b)) return false;
      out = n.k == Node::Add ? a + b : n.k == Node::Sub ? a - b : a * b;
      return true;
  }
  return false;
}

inline bool Eval(const Expr& e, Env& env, uint64_t& out) { return EvalNode(e, e.root, env, out); }

inline std::string Hex(uint64_t v, int digits) {
  char b[32];
  std::snprintf(b, sizeof(b), "0x%0*llX", digits, (unsigned long long)v);
  return b;
}

}  // namespace detail

// "0xADDR[/N][@F0-F1]:item,item" -> a spec; false + err.
inline bool ParseSpec(const std::string& raw, Spec& sp, std::string& err) {
  using namespace detail;
  std::string s;
  for (char c : raw) {
    if (c != ' ' && c != '\t' && c != '\r' && c != '\n') s += c;
  }
  sp = Spec{};
  sp.text = s;
  const size_t colon = s.find(':');
  if (colon == std::string::npos) {
    err = "no ':' between the header and the items";
    return false;
  }
  const std::string head = s.substr(0, colon), body = s.substr(colon + 1);
  size_t i = 0;
  while (i < head.size() && head[i] != '/' && head[i] != '@') ++i;
  uint64_t a = 0;
  if (!ParseNumber(head.substr(0, i).rfind("0x", 0) == 0 || head.substr(0, i).rfind("0X", 0) == 0 ? head.substr(0, i) : "0x" + head.substr(0, i), a) || a == 0 ||
      a > 0xFFFFFFFFull) {
    err = "bad function address '" + head.substr(0, i) + "'";
    return false;
  }
  sp.addr = uint32_t(a);
  while (i < head.size()) {
    if (head[i] == '/') {
      size_t j = i + 1;
      while (j < head.size() && IsDigit(head[j])) ++j;
      uint64_t n = 0;
      if (j == i + 1 || !ParseNumber(head.substr(i + 1, j - i - 1), n) || n == 0 || n > 1000000) {
        err = "bad hit limit after '/'";
        return false;
      }
      sp.limit = int(n);
      i = j;
    } else if (head[i] == '@') {
      size_t j = i + 1;
      while (j < head.size() && head[j] != '/' && head[j] != '@') ++j;
      const std::string w = head.substr(i + 1, j - i - 1);
      const size_t dash = w.find('-');
      if (dash == std::string::npos) {
        err = "frame window needs F0-F1 after '@'";
        return false;
      }
      uint64_t v = 0;
      if (dash > 0) {
        if (!ParseNumber(w.substr(0, dash), v)) {
          err = "bad frame start";
          return false;
        }
        sp.f0 = v;
      }
      if (dash + 1 < w.size()) {
        if (!ParseNumber(w.substr(dash + 1), v)) {
          err = "bad frame end";
          return false;
        }
        sp.f1 = v;
      }
      i = j;
    } else {
      err = std::string("unexpected '") + head[i] + "' in the header";
      return false;
    }
  }
  if (body.empty()) {
    err = "no items";
    return false;
  }
  for (const std::string& it : SplitTop(body, ',')) {
    Item item;
    const size_t open = it.find('(');
    if (open == std::string::npos || it.back() != ')') {
      err = "item '" + it + "' is not KIND(args)";
      return false;
    }
    std::string pre = it.substr(0, open);
    const size_t eq = pre.find('=');
    std::string kind = pre;
    if (eq != std::string::npos) {
      item.label = pre.substr(0, eq);
      kind = pre.substr(eq + 1);
      bool ok = !item.label.empty() && IsIdStart(item.label[0]) && RegNumber(item.label) < 0;
      for (char c : item.label) ok = ok && IsIdChar(c);
      if (!ok) {
        err = "bad label '" + item.label + "'";
        return false;
      }
    }
    struct K {
      const char* n;
      Item::Kind k;
      int args;
    };
    static const K kinds[] = {{"u8", Item::U8, 1},     {"u16", Item::U16, 1},       {"u32", Item::U32, 1},
                              {"f32", Item::F32, 1},   {"val", Item::Val, 0},       {"count255", Item::Count255, 2},
                              {"countnz", Item::CountNz, 2}, {"countalpha255", Item::CountA255, 2}};
    const K* kp = nullptr;
    for (const K& k : kinds) {
      if (kind == k.n) kp = &k;
    }
    if (!kp) {
      err = "unknown kind '" + kind + "'";
      return false;
    }
    item.kind = kp->k;
    const std::vector<std::string> args = SplitTop(it.substr(open + 1, it.size() - open - 2), ',');
    std::string e2;
    if (kp->args == 0) {
      if (args.size() != 1 || !ParseExpr(args[0], item.addr, e2)) {
        err = "val(): " + (e2.empty() ? std::string("one expression") : e2);
        return false;
      }
    } else if (kp->args == 2) {
      if (args.size() != 2 || !ParseExpr(args[0], item.addr, e2) || !ParseExpr(args[1], item.len, e2)) {
        err = kind + "(ADDR,LEN): " + (e2.empty() ? std::string("two arguments") : e2);
        return false;
      }
    } else {
      uint64_t c = 1, st = 0;
      if (args.empty() || args.size() > 3 || !ParseExpr(args[0], item.addr, e2) ||
          (args.size() > 1 && (!ParseNumber(args[1], c) || c == 0 || c > kMaxCount)) ||
          (args.size() > 2 && (!ParseNumber(args[2], st) || st == 0 || st > 0x10000))) {
        err = kind + "(ADDR[,n[,step]]): " + (e2.empty() ? "n 1.." + std::to_string(kMaxCount) + ", step 1..65536 (constants)" : e2);
        return false;
      }
      item.count = uint32_t(c);
      item.step = uint32_t(st);
    }
    if (item.label.empty()) item.label = kind + std::to_string(sp.items.size());
    sp.items.push_back(std::move(item));
  }
  return true;
}

// ';'-separated specs: the good ones, and one error text for the rest ("" = all read).
inline std::vector<Spec> ParseAll(const std::string& value, std::string& err) {
  std::vector<Spec> out;
  for (const std::string& part : detail::SplitTop(value, ';')) {
    bool blank = true;
    for (char c : part) blank = blank && (c == ' ' || c == '\t');
    if (blank) continue;
    Spec sp;
    std::string e;
    if (ParseSpec(part, sp, e)) {
      out.push_back(std::move(sp));
    } else {
      err += "[" + part + ": " + e + "] ";
    }
  }
  return out;
}

inline bool InWindow(const Spec& sp, uint64_t frame) { return frame >= sp.f0 && frame <= sp.f1; }

// The values of one hit, "label=value ..." (a failed item says why and the next item still runs).
inline std::string Run(const Spec& sp, Env& env) {
  using namespace detail;
  env.names.clear();
  std::string out;
  for (const Item& it : sp.items) {
    if (!out.empty()) out += ' ';
    out += it.label + '=';
    env.fail.clear();
    uint64_t base = 0, len = 0;
    if (!Eval(it.addr, env, base)) {
      out += env.fail;
      continue;
    }
    if (it.kind == Item::Val) {
      out += Hex(base, 1);
      env.names.emplace_back(it.label, base);
      continue;
    }
    if (it.kind == Item::Count255 || it.kind == Item::CountNz || it.kind == Item::CountA255) {
      if (!Eval(it.len, env, len)) {
        out += env.fail;
        continue;
      }
      if (len > kMaxLen) {
        out += "bad len " + Hex(len, 1);
        continue;
      }
      uint64_t cnt = 0, at = 0;
      bool ok = true;
      uint8_t buf[4096];  // a guest thread's host stack: keep it small (a 64 MiB length reads in 4 KiB pieces)
      while (at < len) {
        const uint32_t n = uint32_t(len - at < sizeof(buf) ? len - at : sizeof(buf));
        if (!env.mem || uint32_t(base) < 0x1000 || !env.mem->Read(uint32_t(base) + uint32_t(at), buf, n)) {
          out += "bad ptr " + Hex(uint32_t(base) + uint32_t(at), 8);
          ok = false;
          break;
        }
        for (uint32_t k = 0; k < n; ++k) {
          const uint8_t b = buf[k];
          if (it.kind == Item::CountNz) cnt += b != 0;
          else if (it.kind == Item::Count255) cnt += b == 255;
          else cnt += ((at + k) % 4 == 0) && b == 255;
        }
        at += n;
      }
      if (!ok) continue;
      out += std::to_string(cnt) + "/" + std::to_string(len);
      env.names.emplace_back(it.label, cnt);
      continue;
    }
    const uint32_t size = it.kind == Item::U8 ? 1 : it.kind == Item::U16 ? 2 : 4;
    const uint32_t step = it.step ? it.step : size;
    std::string vals;
    bool ok = true;
    uint64_t first = 0;
    for (uint32_t k = 0; k < it.count && ok; ++k) {
      const uint32_t a = uint32_t(base) + k * step;
      uint8_t b[4] = {};
      if (a < 0x1000 || !env.mem || !env.mem->Read(a, b, size)) {
        out += "bad ptr " + Hex(a, 8);
        ok = false;
        break;
      }
      uint32_t v = 0;
      for (uint32_t q = 0; q < size; ++q) v = (v << 8) | b[q];
      if (k == 0) first = v;
      if (!vals.empty()) vals += ' ';
      if (it.kind == Item::F32) {
        float f;
        std::memcpy(&f, &v, 4);
        char fb[32];
        std::snprintf(fb, sizeof(fb), "%g", double(f));
        vals += fb;
      } else {
        vals += Hex(v, int(size) * 2);
      }
    }
    if (!ok) continue;
    out += it.count > 1 ? "[" + vals + "]" : vals;
    env.names.emplace_back(it.label, first);
  }
  return out;
}

}  // namespace wwe2k14::census
