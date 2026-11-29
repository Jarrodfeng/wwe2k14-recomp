// census_unit: the offline proof of S111 CENSUS (src\census.h): the SPEC parser and the path evaluator over a fake guest memory.
//   census_unit [--plant NAME]     NAME = wrong_offset | wrong_deref | wrong_len | wrong_register: the SPEC is written with that slip; the same checks must then FAIL (exit 1)
#include <cstdio>
#include <cstring>
#include <map>
#include <string>

#include "../../src/census.h"

using namespace wwe2k14::census;

struct Fake final : Mem {
  uint32_t base = 0x40000000, size = 0x8000;
  std::vector<uint8_t> b = std::vector<uint8_t>(0x8000, 0);
  bool Read(uint32_t a, uint8_t* out, uint32_t n) const override {
    if (a < base || uint64_t(a) + n > uint64_t(base) + size) return false;
    std::memcpy(out, &b[a - base], n);
    return true;
  }
  void P8(uint32_t a, uint8_t v) { b[a - base] = v; }
  void P16(uint32_t a, uint16_t v) { P8(a, uint8_t(v >> 8)); P8(a + 1, uint8_t(v)); }
  void P32(uint32_t a, uint32_t v) { P16(a, uint16_t(v >> 16)); P16(a + 2, uint16_t(v)); }
};

static int fails = 0;
static void Check(bool ok, const char* what, const std::string& got = "") {
  if (!ok) {
    ++fails;
    std::printf("FAIL %s%s%s\n", what, got.empty() ? "" : "  got: ", got.c_str());
  }
}

static std::string Hit(Fake& m, const std::string& spec, const uint32_t r5, std::string* perr = nullptr) {
  Spec sp;
  std::string err;
  if (!ParseSpec(spec, sp, err)) {
    if (perr) *perr = err;
    return "PARSE: " + err;
  }
  Env env;
  env.gpr[5] = r5;
  env.mem = &m;
  return Run(sp, env);
}

static std::string HitRegs(Fake& m, const std::string& spec, std::initializer_list<std::pair<int, uint32_t>> regs) {
  Spec sp;
  std::string err;
  if (!ParseSpec(spec, sp, err)) return "PARSE: " + err;
  Env env;
  for (const auto& [r, v] : regs) env.gpr[r] = v;
  env.mem = &m;
  return Run(sp, env);
}

// S111 CENSUS review: the CAATRUSSLOGO4 census line handed back for the run, settled from the listings (the same text as the hand-back). Raster sub_822B6378 entry from
// sub_822B7AD8 +0x88: r3 = encoder (its +20 = the category view), r5 = view + 76 + 12 i (slot: +4 design header, +8 placed record), r6 = 0. Record: +0..+14 halfwords,
// +30 / +32 u16 = the index plane's w / h (sub_822AF7C8), +40 the 1024-byte palette (inline), +1064 a POINTER to the w x h index plane, +1068..+1080 four recolour words,
// +1088 a pointer to the recolour counts (bytes +2..+5). Design header +14 / +16 = u16 source w / h. The view's +8 = the 48-byte category entry: +4 A wrapper,
// +16 B wrapper; a wrapper's +36 / +40 = the raster's picture w / h, +44 / +48 = the compositor's target w / h. Compositor sub_822B4E40 entry from sub_822B7AD8 +0x110:
// r4 = the target buffer, r5 = the picture (+8 / +12 design w / h, +16 / +20 w / h, +24 the pixel pointer), r6 = the view, r7 = i. Driver sub_822B7AD8: its +24 == 1 and
// the view's byte 0 == i take the copy path (no compositor call for that i).
static const char* kLogoCensus =
    "0x822B7AD8/32:e24=u32(r3+24),v0=u8([r3+20]),cat=val([[r3+20]+4]);"
    "0x822B6378/64:cat=val([[r3+20]+4]),rec=u16([r5+8],8),iw=u16([r5+8]+30),ih=u16([r5+8]+32),dw=u16([r5+4]+14),dh=u16([r5+4]+16),pal=countalpha255([r5+8]+40,1024),"
    "idx=countnz([[r5+8]+1064],iw*ih),rc=u8([[r5+8]+1088]+2,4),col=u32([r5+8]+1068,4),bwh=u32([[[r3+20]+8]+16]+36,4,4),awh=u32([[[r3+20]+8]+4]+36,4,4);"
    "0x822B4E40/64:cat=val([r6+4]),i=val(r7),dwh=u32(r5+8,2,4),w=u32(r5+16),h=u32(r5+20),a=countalpha255([r5+24],w*h*4),nzb=countnz([r5+24],w*h*4),"
    "tw=u32([[r6+8]+16]+44),th=u32([[r6+8]+16]+48),ta=countalpha255(r4,tw*th*4)";

static void LogoCensusCases() {
  Fake m;
  const uint32_t enc = 0x40000080, pic = 0x40000200, view = 0x40000400, entry = 0x40000500, aw = 0x40000600, bw = 0x40000700, hdr = 0x40000800, rec = 0x40001000,
                 idx = 0x40002000, cnt = 0x40002100, target = 0x40003000, pix = 0x40004000;
  const uint32_t slot = view + 76 + 12 * 0;
  m.P32(enc + 20, view);
  m.P32(enc + 24, 0);
  m.P8(view, 0xFF);
  m.P32(view + 4, 16);
  m.P32(view + 8, entry);
  m.P32(entry + 4, aw);
  m.P32(entry + 16, bw);
  for (int q = 0; q < 4; ++q) m.P32(aw + 36 + 4 * q, 4);
  m.P32(bw + 36, 16);
  m.P32(bw + 40, 8);
  m.P32(bw + 44, 16);
  m.P32(bw + 48, 8);
  m.P32(slot + 4, hdr);
  m.P32(slot + 8, rec);
  m.P16(hdr + 14, 6);
  m.P16(hdr + 16, 5);
  const uint16_t hw[8] = {0x0001, 0x0070, 0x0000, 0xFEAD, 0xFFFA, 0x010E, 0x0064, 0x0064};
  for (int i = 0; i < 8; ++i) m.P16(rec + 2 * i, hw[i]);
  m.P16(rec + 30, 6);
  m.P16(rec + 32, 5);
  for (int e = 0; e < 40; ++e) m.P32(rec + 40 + 4 * e, 0xFF000000u | uint32_t(e));
  m.P32(rec + 1064, idx);
  m.P32(rec + 1068, 0xFF112233);
  m.P32(rec + 1072, 0xFF445566);
  m.P32(rec + 1088, cnt);
  m.P8(cnt + 2, 3);
  m.P8(cnt + 3, 1);
  for (int i = 0; i < 17; ++i) m.P8(idx + i, uint8_t(1 + i));  // 17 of the 30 indices non-zero
  m.P8(idx + 30, 9);                                             // past w*h: counted only when the length is wrong
  m.P32(pic + 8, 6);
  m.P32(pic + 12, 5);
  m.P32(pic + 16, 16);
  m.P32(pic + 20, 8);
  m.P32(pic + 24, pix);
  for (int t = 0; t < 9; ++t) m.P8(pix + 4 * t, 255);
  m.P8(pix + 4 * 20 + 1, 7);
  m.P8(pix + 4 * 21 + 3, 9);
  for (int t = 0; t < 3; ++t) m.P8(target + 4 * (100 + t), 255);

  std::string err;
  const std::vector<Spec> specs = ParseAll(kLogoCensus, err);
  Check(err.empty() && specs.size() == 3 && specs[0].addr == 0x822B7AD8u && specs[1].addr == 0x822B6378u && specs[2].addr == 0x822B4E40u && specs[1].limit == 64,
        "the CAATRUSSLOGO4 census line arms three specs", err);
  if (specs.size() != 3) return;
  Env env;
  env.mem = &m;
  env.gpr[3] = enc;
  const std::string d = Run(specs[0], env);
  Check(d == "e24=0x00000000 v0=0xFF cat=0x10", "logo census: the driver's copy-path test inputs", d);
  env.gpr[4] = 0x7FFFFF00;
  env.gpr[5] = slot;
  env.gpr[6] = 0;
  const std::string r = Run(specs[1], env);
  Check(r == "cat=0x10 rec=[0x0001 0x0070 0x0000 0xFEAD 0xFFFA 0x010E 0x0064 0x0064] iw=0x0006 ih=0x0005 dw=0x0006 dh=0x0005 pal=40/1024 idx=17/30 "
             "rc=[0x03 0x01 0x00 0x00] col=[0xFF112233 0xFF445566 0x00000000 0x00000000] bwh=[0x00000010 0x00000008 0x00000010 0x00000008] "
             "awh=[0x00000004 0x00000004 0x00000004 0x00000004]",
        "logo census: the raster's record, index plane through its pointer, halfword design header, wrapper sizes", r);
  env.gpr[4] = target;
  env.gpr[5] = pic;
  env.gpr[6] = view;
  env.gpr[7] = 2;
  const std::string c = Run(specs[2], env);
  Check(c == "cat=0x10 i=0x2 dwh=[0x00000006 0x00000005] w=0x00000010 h=0x00000008 a=9/512 nzb=11/512 tw=0x00000010 th=0x00000008 ta=3/512",
        "logo census: the compositor's picture fields, its alpha-255 texels, the target's alpha-255 texels so far", c);
  // The builder's draft read the index plane AT record +1064 (it is a pointer there) and the design header as words (they are halfwords): on the same memory it
  // gives a non-index count and w << 16 | h.
  const std::string dr = HitRegs(m, "0x822B6378:nz=countnz([r5+8]+1064,1024),hdr14=val([[r5+4]+14])", {{5, slot}});
  Check(dr.find("hdr14=0x60005") != std::string::npos && dr.find("nz=17/") == std::string::npos, "the draft's two slips show on the fixture (why the line changed)", dr);
}

// OnHit: the window waits, logs to the budget, a passed window ends the spec unlogged, coverage is recorded once per epoch while kept, the ending call is handed on.
static void OnHitCases() {
  Spec sp;
  std::string err;
  Check(ParseSpec("0x1/2@10-20:val(1)", sp, err), "OnHit spec parses", err);
  Entry e = OnHit(sp, 5, 7);
  Check(e.keep && !e.log && e.record && !sp.done, "before the window: kept, no line, recorded once in the epoch");
  e = OnHit(sp, 6, 7);
  Check(e.keep && !e.log && !e.record, "before the window, same epoch: not recorded again");
  e = OnHit(sp, 10, 8);
  Check(e.keep && e.log && e.hit == 1 && e.record, "in the window: hit 1, recorded in the new epoch");
  e = OnHit(sp, 11, 8);
  Check(!e.keep && e.log && e.hit == 2 && !e.record && sp.done, "the last hit: logged, not kept, handed on (the slow path records it)");
  Spec w;
  Check(ParseSpec("0x1/5@10-20:val(1)", w, err), "OnHit window spec parses", err);
  OnHit(w, 12, 1);
  e = OnHit(w, 21, 1);
  Check(!e.keep && !e.log && e.passed && w.done && w.hits == 1, "past the window end with budget left: done, unlogged, back to the fast path");
}

int main(int argc, char** argv) {
  std::string plant;
  for (int i = 1; i + 1 < argc; ++i) {
    if (!std::strcmp(argv[i], "--plant")) plant = argv[i + 1];
  }
  Fake m;
  const uint32_t r5 = 0x40000100, hdr = 0x40001000, rec = 0x40002000, buf = 0x40003000;
  m.P32(r5 + 4, hdr);
  m.P32(r5 + 8, rec);
  m.P32(r5 + 16, 8);   // width
  m.P32(r5 + 20, 4);   // height
  m.P32(r5 + 24, buf);
  m.P32(hdr + 14, 0xDEAD0001);  // unaligned on purpose: [[r5+4]+14] must read the word at hdr+14
  for (int i = 0; i < 8; ++i) m.P16(rec + 2 * i, uint16_t(0x10 + i));
  for (int e = 0; e < 100; ++e) m.P8(rec + 40 + 4 * e, 255);   // 100 palette entries with byte 0 == 255
  m.P8(rec + 40 + 4 * 7 + 1, 255);                               // an 255 that is NOT byte 0: count255 sees it, countalpha255 does not
  for (int i = 0; i < 37; ++i) m.P8(rec + 1064 + 3 * i, uint8_t(1 + i));
  for (int t = 0; t < 5; ++t) m.P8(buf + 4 * t, 255);            // 5 texels with alpha (byte 0) 255 in an 8x4 picture
  m.P8(buf + 4 * 9 + 2, 255);
  m.P8(buf + 4 * 31 + 3, 255);                                   // the last texel's last byte: inside w*h*4 only when the length is right

  // the slips a planted twin makes
  const std::string off = plant == "wrong_offset" ? "[r5+12]" : "[r5+8]";
  const std::string deref = plant == "wrong_deref" ? "[r5+4]+14" : "[[r5+4]+14]";
  const std::string len = plant == "wrong_len" ? "w*h*2" : "w*h*4";
  const std::string reg = plant == "wrong_register" ? "r4" : "r5";

  const std::string a = Hit(m, "0x822B6378/3@10-20:hw=u16(" + off + ",8),pal=countalpha255(" + off + "+40,1024),nz=countnz(" + off + "+1064,256),d=val(" + deref + ")", r5);
  Check(a == "hw=[0x0010 0x0011 0x0012 0x0013 0x0014 0x0015 0x0016 0x0017] pal=100/1024 nz=37/256 d=0xDEAD0001", "record halfwords, palette alpha count, index count, design header", a);

  const std::string b = Hit(m, "822B4E40:w=u32(" + reg + "+16),h=u32(" + reg + "+20),a=countalpha255([" + reg + "+24]," + len + "),c=count255([" + reg + "+24]," + len + ")", r5);
  Check(b == "w=0x00000008 h=0x00000004 a=5/128 c=7/128", "dims read from fields, alpha and any-byte 255 counts over w*h*4", b);

  if (plant.empty()) {
    // the spec header
    Spec sp;
    std::string err;
    Check(ParseSpec("0x822B6378/5@100-900:val(1)", sp, err) && sp.addr == 0x822B6378u && sp.limit == 5 && sp.f0 == 100 && sp.f1 == 900, "header: addr / limit / frame window", err);
    Check(ParseSpec("822B4E40:val(1)", sp, err) && sp.addr == 0x822B4E40u && sp.limit == 20 && sp.f0 == 0 && sp.f1 == ~0ull, "header: bare hex address, defaults", err);
    Check(ParseSpec("0x1/3@50-:val(1)", sp, err) && sp.f0 == 50 && sp.f1 == ~0ull && InWindow(sp, 50) && !InWindow(sp, 49), "header: open end of the window", err);
    Check(ParseSpec("0x1@-9:val(1)", sp, err) && sp.f0 == 0 && sp.f1 == 9 && InWindow(sp, 9) && !InWindow(sp, 10), "header: open start of the window", err);
    // errors read, never crash
    for (const char* bad : {"0x822B6378", "0x822B6378:", "0x822B6378:foo(r5)", "0x822B6378:u16([r5+8)", "0x822B6378:u16(r40)", "0x822B6378:u16(r5,0)", "0x822B6378:u16(r5,9999)",
                            "0x0:val(1)", "0x822B6378/0:val(1)", "0x822B6378@5:val(1)", "0x822B6378:r5=val(1)", "0x822B6378:count255(r5)", "0x822B6378:val(1+)"}) {
      Check(!ParseSpec(bad, sp, err) && !err.empty(), (std::string("parse refuses ") + bad).c_str(), err);
    }
    std::string e2;
    const std::vector<Spec> two = ParseAll("0x1:val(1) ; 0x2:nope(1);0x3/2:u8(r5)", e2);
    Check(two.size() == 2 && two[0].addr == 1 && two[1].addr == 3 && two[1].limit == 2 && e2.find("nope") != std::string::npos, "ParseAll: ; separates, a bad spec is reported and the rest arms", e2);
    // bad pointers are text, the next item still runs
    const std::string c = Hit(m, "0x1:p=u32(0x1234),q=val(r5+1),z=u8([r5+9999999]),n=countnz(0x40007FF0,64),l=countnz(r5,0x7FFFFFFF),k=val(missing+1)", r5);
    Check(c == "p=bad ptr 0x00001234 q=0x40000101 z=bad ptr 0x4098977F n=bad ptr 0x40007FF0 l=bad len 0x7FFFFFFF k=unset missing", "bad pointer / length / label never throw", c);
    // strides, f32, a value that used a bad pointer is not bound
    m.P32(rec + 100, 0x3F800000);
    m.P32(rec + 108, 0x40000000);
    const std::string d = Hit(m, "0x1:f=f32(r5+8,1),g=f32([r5+8]+100,2,8),s=u8(r5+4,2,4)", r5);
    Check(d.find(" g=[1 2] s=[0x40 0x40]") != std::string::npos && d.rfind("f=", 0) == 0, "f32 pair at a stride, u8 at a stride", d);
    // register 0 / 31 exist
    Env env;
    env.gpr[31] = 7;
    env.mem = &m;
    Spec s31;
    Check(ParseSpec("0x1:v=val(r31*3-1)", s31, err) && Run(s31, env) == "v=0x14", "registers up to r31, * binds tighter than -", Run(s31, env));
    LogoCensusCases();
    OnHitCases();
  }
  if (fails) std::printf("%d failure(s)\n", fails);
  else std::printf("census_unit: all checks pass\n");
  return fails ? 1 : 0;
}
