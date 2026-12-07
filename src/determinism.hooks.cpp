// determinism.hooks.cpp: the strong definitions of determinism.h (hooks, mid-asm and JNI functions), moved here by tools\compile\hook_units.py.
// Hooks of determinism.h are written here, not in the header; after the move this file is ordinary source (edit it by hand).
#include "determinism.h"

//@ hook_units: mark replaces=1 wrap=0 lines=81
// sub_827E1C30 at 0x827E1C44 (first load after the local-time call): r1 = the frame holding the SYSTEMTIME at +96.
void wwe2k14_seed_boot_time(PPCRegister& r1) {
  using namespace wwe2k14::determinism;
  const int64_t value = REXCVAR_GET(wwe2k14_fixed_seed);
  if (value < 0) {
    // Off. Runs once per boot, so the range check costs nothing; -1 (the default) stays silent.
    if (value != -1) {
      REXLOG_WARN("[wwe2k14][seed] --wwe2k14_fixed_seed={} is negative: setting off (use -1 for off, "
                  "0..4294967295 for a seed)", value);
    }
    return;
  }
  if (value > 0xFFFFFFFFll) {
    REXLOG_WARN("[wwe2k14][seed] --wwe2k14_fixed_seed={} is above 4294967295: using its low 32 bits, {}", value,
                Seed());
  }
  const uint32_t n = Seed();
  const uint32_t base = r1.u32 + 104;  // hour +104, minute +106, second +108, milliseconds +110
  const uint16_t old_h = GuestU16(base), old_m = GuestU16(base + 2), old_s = GuestU16(base + 4),
                 old_ms = GuestU16(base + 6);
  const uint16_t ms = static_cast<uint16_t>(n % 1000), s = static_cast<uint16_t>((n / 1000) % 60),
                 m = static_cast<uint16_t>((n / 60000) % 60), h = static_cast<uint16_t>((n / 3600000) % 24);
  SetGuestU16(base, h);
  SetGuestU16(base + 2, m);
  SetGuestU16(base + 4, s);
  SetGuestU16(base + 6, ms);
  if (!g_boot_logged.exchange(true)) {
    const uint32_t mt2 = ((((static_cast<uint32_t>(h) << 8) | m) << 8 | s) << 8) | ms;  // as 0x827E1C44-68 packs it
    REXLOG_INFO("[wwe2k14][seed] fixed seed {}: boot time of day {:02}:{:02}:{:02}.{:03} -> {:02}:{:02}:{:02}.{:03} "
                "(MT #1 / cursor A seed byte {}, srand {}, MT #2 packed seed 0x{:X}) frame={}",
                n, old_h, old_m, old_s, old_ms, h, m, s, ms, ms & 0xFF, ms, mt2, Frame());
    // Sources this setting does not write; logged so two runs can be compared (addresses: db/rng.json).
    REXLOG_INFO("[wwe2k14][seed] state at boot (not pinned): cursorA=0x{:02X} cursorB=0x{:02X} lcg2=0x{:08X} "
                "lcg3=0x{:08X} lcg4=0x{:08X} lcg5=0x{:08X} audio_lcg=0x{:08X}",
                GuestU8(0x839456D4), GuestU8(0x839456D5), GuestU32(0x836229F8), GuestU32(0x83622AC8),
                GuestU32(0x835E1984), GuestU32(0x835E4CD0), GuestU32(0x8395C860));
  }
}

// sub_82EF8350 (audio worker thread entry) at 0x82EF8368: r3 = time() result, stored to 0x8395C860 at 0x82EF836C.
void wwe2k14_seed_audio_time(PPCRegister& r3) {
  using namespace wwe2k14::determinism;
  if (!Enabled()) return;
  const uint32_t old = r3.u32;
  r3.u64 = Seed();
  if (!g_audio_logged.exchange(true)) {
    REXLOG_INFO("[wwe2k14][seed] audio LCG seed time() {} -> {} frame={}", old, Seed(), Frame());
  }
}

// sub_82C644F8 (script math.randomseed-shaped native) at 0x82C6450C, its srand call: r3 = the script's value.
// Replaced only when it looks clock-derived (see the header comment); deliberate seeds are kept.
void wwe2k14_seed_script_srand(PPCRegister& r3) {
  using namespace wwe2k14::determinism;
  if (!Enabled()) return;
  const uint32_t old = r3.u32;
  const int64_t now = UnixNow();
  const int64_t delta = static_cast<int64_t>(old) - now;
  const bool clock_like = delta >= -kClockWindowSeconds && delta <= kClockWindowSeconds;
  if (clock_like) r3.u64 = Seed();
  const uint32_t call = ++g_script_calls;
  if (call <= kMaxLogLines) {
    if (clock_like) {
      REXLOG_INFO("[wwe2k14][seed] script randomseed #{}: {} is clock-like ({:+} s from now) -> {} frame={}", call,
                  old, delta, Seed(), Frame());
    } else {
      REXLOG_INFO("[wwe2k14][seed] script randomseed #{}: {} kept (not clock-like) frame={}", call, old, Frame());
    }
  }
}

// sub_826D0AB0 ("event 1" reset) at 0x826D0AEC, its MT #1 reseed call: r3 = seed (0 offline). Log only.
void wwe2k14_seed_event1(PPCRegister& r3) {
  using namespace wwe2k14::determinism;
  if (!Enabled()) return;
  const uint32_t call = ++g_event1_calls;
  if (call <= kMaxLogLines) {
    REXLOG_INFO("[wwe2k14][seed] event 1 reseed #{}: MT #1 / cursor A seed {} (not changed) frame={}", call,
                r3.u32, Frame());
  }
}
