// fp_probe.hooks.cpp: the strong definitions of fp_probe.h (hooks, mid-asm and JNI functions), moved here by tools\compile\hook_units.py.
// Hooks of fp_probe.h are written here, not in the header; after the move this file is ordinary source (edit it by hand).
#include "fp_probe.h"

//@ hook_units: mark replaces=1 wrap=0 lines=61
// sub_82666310 at 0x8266637C (after `bl 0x82c327c8`): r3 / r4 = the two objects (slot_i[+176], slot_j[+176]),
// r30 = i * 9, r31 = j, f1 = the distance about to be stored at 0x837683D8 + (r30 + r31) * 4. Log only.
void wwe2k14_fp_probe_dist(PPCRegister& r3, PPCRegister& r4, PPCRegister& r30, PPCRegister& r31, PPCRegister& f1,
                           PPCFPSCRRegister& fpscr) {
  if (!REXCVAR_GET(wwe2k14_fp_probe)) return;
  using namespace wwe2k14::fpprobe;
  const uint32_t mx = _mm_getcsr();
  const uint32_t cached = fpscr.csr;
  const uint32_t a = r3.u32, b = r4.u32;
  const uint32_t ax = GuestU32(a), az = GuestU32(a + 8), bx = GuestU32(b), bz = GuestU32(b + 8);
  const uint32_t result = AsBits(float(f1.f64));
  const uint32_t recomp_cur = Distance(ax, az, bx, bz);
  _mm_setcsr(mx & ~(kRoundBits | kFlushBits));
  const uint32_t recomp_canon = Distance(ax, az, bx, bz);
  _mm_setcsr(mx);
  char flags[8];
  int nf = 0;
  const bool fa = recomp_cur != result, fc = recomp_canon != result,
             fs = (mx & (kRoundBits | kFlushBits)) != (cached & (kRoundBits | kFlushBits)),
             fn = (mx & (kRoundBits | kFlushBits)) != 0;
  if (fa) flags[nf++] = 'A';
  if (fc) flags[nf++] = 'C';
  if (fs) flags[nf++] = 'S';
  if (fn) flags[nf++] = 'N';
  if (!nf) flags[nf++] = '-';
  flags[nf] = 0;
  const uint32_t gtid = rex::system::XThread::IsInThread() ? rex::system::XThread::GetCurrentThread()->thread_id() : 0;
#ifdef _WIN32
  const uint32_t htid = GetCurrentThreadId();
#else
  const uint32_t htid = 0;
#endif
  const uint64_t frame = wwe2k14::g_guest_frame.load(std::memory_order_relaxed);
  const uint32_t i = r30.u32 / 9, j = r31.u32;
  Probe& p = Instance();
  std::lock_guard<std::mutex> lock(p.mutex);
  if (!p.opened) p.OpenLocked();
  ++p.calls;
  p.flag_a += fa;
  p.flag_c += fc;
  p.flag_s += fs;
  p.flag_n += fn;
  if (p.file) {
    std::fprintf(p.file, "%llu\t%u\t%u\t%u\t%u\t%08X\t%08X\t%08X\t%08X\t%08X\t%08X\t%08X\t%08X\t%08X\t%08X\t%08X\t%s\n",
                 (unsigned long long)frame, htid, gtid, i, j, a, b, ax, az, bx, bz, result, recomp_cur, recomp_canon,
                 mx, cached, flags);
    if ((p.calls & 63) == 0) std::fflush(p.file);
  }
  if (flags[0] != '-' && p.anomaly_lines < kMaxAnomalyLines) {
    ++p.anomaly_lines;
    REXLOG_WARN("[wwe2k14][fpprobe] flags {} frame={} host thread {} guest thread {} pair {}-{} inputs {:08X} {:08X} "
                "{:08X} {:08X} result {:08X} recompute current {:08X} canonical {:08X} mxcsr {:08X} cached {:08X}",
                flags, frame, htid, gtid, i, j, ax, az, bx, bz, result, recomp_cur, recomp_canon, mx, cached);
  }
  if (p.calls % kSummaryCalls == 0) {
    REXLOG_INFO("[wwe2k14][fpprobe] {} calls (frame={}): A {} C {} S {} N {}", p.calls, frame, p.flag_a, p.flag_c,
                p.flag_s, p.flag_n);
    if (p.file) std::fflush(p.file);
  }
}


//@ hook_units: after=da39a3ee5e6b#39 replaces=0 wrap=0 lines=21
// sub_82250050 at 0x82250080 (its `bl 0x82c2dcd8` returned; r3 = the new block). Releases the boot thread when the
// placed request returns. Never changes a register.
void wwe2k14_alloc_place_ret(PPCRegister& r3) {
  if (REXCVAR_GET(wwe2k14_det_boot_alloc_place) < 0) return;
  using namespace wwe2k14::fpprobe;
  if (!t_place_inflight) return;
  t_place_inflight = false;
  g_place_state.store(4, std::memory_order_release);
  REXLOG_INFO("[wwe2k14][detplace] racing request placed: block 0x{:08X} on guest thread {} at frame {}", r3.u32,
              GuestThreadId(), wwe2k14::g_guest_frame.load(std::memory_order_relaxed));
}

// sub_82C2DCD8 at 0x82C2DCDC / sub_82C2F5A8 at 0x82C2F5AC: r3 = size, r4 = second argument, r12 = caller's return
// address (mflr r12 just ran). Never changes a register; with --wwe2k14_det_boot_alloc it may delay one request.
void wwe2k14_alloc_trace_a(PPCRegister& r3, PPCRegister& r4, PPCRegister& r12) {
  wwe2k14::fpprobe::AllocHook(1, r3.u32, r4.u32, r12.u32);
}
void wwe2k14_alloc_trace_b(PPCRegister& r3, PPCRegister& r4, PPCRegister& r12) {
  wwe2k14::fpprobe::AllocHook(2, r3.u32, r4.u32, r12.u32);
}


//@ hook_units: after=da39a3ee5e6b#52 replaces=0 wrap=0 lines=116
// sub_82BD30E8 at 0x82BD31C8 (bone loop start): r3 = parent table, r27 = second argument, r28 = bone count,
// r31 = this. Log only.
void wwe2k14_skel_in(PPCRegister& r3, PPCRegister& r27, PPCRegister& r28, PPCRegister& r31, PPCFPSCRRegister& fpscr) {
  wwe2k14::wrestlers::OnSkelIn(r31.u32, r28.u32);  // S101 lane29: the live scene's wrestler class (src/scene_live/wrestler_hook.h); read only
  if (!REXCVAR_GET(wwe2k14_skel_probe)) return;
  using namespace wwe2k14::fpprobe;
  SkelCall& c = t_skel;
  c.active = true;
  c.mid = c.off = false;
  c.frame = wwe2k14::g_guest_frame.load(std::memory_order_relaxed);
  c.mx_in = _mm_getcsr();
  c.csr_in = fpscr.csr;
  c.self = r31.u32;
  c.count = int32_t(r28.u32) < 0 ? 0 : std::min<uint32_t>(r28.u32, kSkelMaxBones);
  c.flag27 = r27.u32;
  c.parents = r3.u32;
  std::string w;
  c.local = SkelCopy(c.self + 180, 4, w) ? BeWord(w, 0) : 0;
  c.out = SkelCopy(c.self + 192, 4, w) ? BeWord(w, 0) : 0;
  c.ok_root = SkelCopy(c.self + 96, 64, c.root);
  c.ok_par = SkelCopy(c.parents, c.count * 80, c.par);
  c.ok_loc = SkelCopy(c.local, c.count * 64, c.loc);
  c.h_root = c.ok_root ? Fnv(c.root) : 0;
  std::string idx;
  idx.reserve(c.count * 4);
  for (uint32_t k = 0; c.ok_par && k < c.count; ++k) idx.append(c.par, 48 + 80 * k, 4);
  c.h_par = c.ok_par ? Fnv(idx) : 0;
  c.h_loc_in = c.ok_loc ? Fnv(c.loc) : 0;
}

// 0x82BD339C (bone loop done). Log only.
void wwe2k14_skel_mid(PPCRegister& r31) {
  if (!REXCVAR_GET(wwe2k14_skel_probe)) return;
  using namespace wwe2k14::fpprobe;
  SkelCall& c = t_skel;
  if (!c.active || c.self != r31.u32) return;
  c.mid = true;
  c.mx_mid = _mm_getcsr();
  std::string tmp;
  c.h_loc_mid = SkelCopy(c.local, c.count * 64, tmp) ? Fnv(tmp) : 0;
  if (c.h_loc_mid != 0 && c.ok_loc && c.h_loc_mid != c.h_loc_in && tmp.size() == c.loc.size()) {
    // Another thread wrote the local matrices while this call read them: log which words changed (first lines).
    static std::atomic<uint32_t> lines{0};
    if (lines.fetch_add(1) < 60) {
      std::string what;
      uint32_t words = 0;
      for (size_t off = 0; off + 4 <= tmp.size(); off += 4) {
        if (std::memcmp(tmp.data() + off, c.loc.data() + off, 4) == 0) continue;
        if (++words <= 6) {
          char b[96];
          std::snprintf(b, sizeof(b), " bone %zu +%zu %08X->%08X", off / 64, off % 64, BeWord(c.loc, off),
                        BeWord(tmp, off));
          what += b;
        }
      }
      REXLOG_INFO("[wwe2k14][skelprobe] local matrices of {:08X} changed during the call at frame {} (guest thread "
                  "{}): {} words:{}",
                  c.self, c.frame, GuestThreadId(), words, what);
    }
  }
  c.h_out_mid = SkelCopy(c.out, c.count * 64, tmp) ? Fnv(tmp) : 0;
}

// 0x82BD344C (after the second `bl 0x82c32bc0`): the offset vector at r1+80. Log only.
void wwe2k14_skel_off(PPCRegister& r1) {
  if (!REXCVAR_GET(wwe2k14_skel_probe)) return;
  using namespace wwe2k14::fpprobe;
  SkelCall& c = t_skel;
  if (!c.active) return;
  c.off = true;
  std::string v;
  SkelCopy(r1.u32 + 80, 16, v);
  for (int k = 0; k < 4; ++k) c.offset[k] = BeWord(v, 4 * k);
}

// 0x82BD35A4 (exit; also reached by the early returns, which never passed the loop-start hook). Log only.
void wwe2k14_skel_exit(PPCRegister& r31, PPCFPSCRRegister& fpscr) {
  wwe2k14::wrestlers::OnSkelExit(r31.u32, wwe2k14::g_guest_frame.load(std::memory_order_relaxed));// S101 lane29: before the probe's own early return; read only
  if (!REXCVAR_GET(wwe2k14_skel_probe)) return;
  using namespace wwe2k14::fpprobe;
  SkelCall& c = t_skel;
  if (!c.active || c.self != r31.u32) return;
  c.active = false;
  c.mx_exit = _mm_getcsr();
  c.csr_exit = fpscr.csr;
  std::string outb;
  const bool ok_out = SkelCopy(c.out, c.count * 64, outb);
  c.h_out_exit = ok_out ? Fnv(outb) : 0;
  const uint32_t gtid = GuestThreadId();
  SkelLog& s = Skel();
  std::lock_guard<std::mutex> lock(s.mutex);
  if (!s.opened) SkelOpenLocked(s);
  ++s.rows;
  if (s.tsv) {
    std::fprintf(s.tsv,
                 "S\t%llu\t%u\t%08X\t%u\t%u\t%08X\t%08X\t%08X\t%016llX\t%016llX\t%016llX\t%016llX\t%016llX\t%08X\t"
                 "%08X\t%08X\t%08X\t%016llX\t%08X\t%08X\t%08X\t%08X\t%08X\n",
                 (unsigned long long)c.frame, gtid, c.self, c.count, c.flag27, c.parents, c.local, c.out,
                 (unsigned long long)c.h_root, (unsigned long long)c.h_par, (unsigned long long)c.h_loc_in,
                 c.mid ? (unsigned long long)c.h_loc_mid : 0ull, c.mid ? (unsigned long long)c.h_out_mid : 0ull,
                 c.off ? c.offset[0] : 0u, c.off ? c.offset[1] : 0u, c.off ? c.offset[2] : 0u,
                 c.off ? c.offset[3] : 0u, (unsigned long long)c.h_out_exit, c.mx_in, c.mid ? c.mx_mid : 0u,
                 c.mx_exit, c.csr_in, c.csr_exit);
    if ((s.rows & 63) == 0) std::fflush(s.tsv);
  }
  if (s.bin && SkelDumpFrame(c.frame)) {
    std::string offb(16, '\0');
    for (int k = 0; k < 4; ++k) {
      const uint32_t be = _byteswap_ulong(c.offset[k]);
      std::memcpy(offb.data() + 4 * k, &be, 4);
    }
    SkelWriteRecordLocked(s, 1, c.frame, gtid, c.self, c.count, {&c.root, &c.par, &c.loc, &outb, &offb});
    std::fflush(s.bin);
  }
}


//@ hook_units: after=c2b7df6201fd#23 replaces=0 wrap=0 lines=61
void wwe2k14_model_entry(PPCRegister& r3, PPCRegister& r5, PPCRegister& r13) {
  wwe2k14::light_index_hook::OnModelHook(r3.u32, r13.u32, wwe2k14::g_guest_frame.load(std::memory_order_relaxed));   // S103 A3 (F2 4): the per-node install table, behind its OWN flag (not only when the light states are registered)
  if (rdr_scene::live::lights::LightStatesRegistered()) wwe2k14::lights::ModelEntryHook(r3.u32, r13.u32, wwe2k14::g_guest_frame.load(std::memory_order_relaxed));  // S101 lane 109: R at the model call (read only; registered only with --wwe2k14_scene_records)
  if (rdr_scene::live::arenaworld::ArenaWorldsRegistered()) wwe2k14::arenaworld::ModelEntryHook(r3.u32, r5.u32, wwe2k14::g_guest_frame.load(std::memory_order_relaxed));  // lane 130: the object's evaluated world (read only)
  if (rdr_scene::live::ringrows::RingRowsRegistered()) wwe2k14::ringrows::ModelEntryHook(r3.u32, r5.u32, wwe2k14::g_guest_frame.load(std::memory_order_relaxed));  // lane 194: the ring's node rows at the call (read only)
  WrestlerModelEntryRead(r3.u32, r5.u32, r13.u32, wwe2k14::g_guest_frame.load(std::memory_order_relaxed));
}

// S103 BLF (config\event_props_hooks.toml; docs\research\s103\BELT.md Adversary 1 / 4 / 5): the event prop models of CWeaponEventSD::MakeWeapon sub_8272D710 (the entrance's belt, mic, cap, held items, stage props), recorded so the
// stream-free build's raw hook on sub_82C04DF0 (draw_origin.h) can name them. Read only; bodies in scene_live\weapon_rows_glue.h.
// 0x8272E030 (right after `bl 0x82bd4160`): r3 = the new model (0 = the allocation failed), r29 = k, the entry loop counter; the prop id is the u32 at [r1 + 2348]. Runs up to 10 times per prop.
void wwe2k14_event_prop_made(PPCRegister& r1, PPCRegister& r3, PPCRegister& r29) {
  wwe2k14::weaponrows::EventModelMade(r1.u32, r3.u32, r29.u32);
}
// 0x8272D678 (CWeapon derived destructor sub_8272D670, after __savegprlr): r3 = the CWeapon (vtable 0x82029628 checked by the table), its models still alive.
void wwe2k14_event_prop_freed(PPCRegister& r3) {
  wwe2k14::weaponrows::EventWeaponFreed(r3.u32);
}

// S108 THB (docs\research\s108\THB_threads_gear.md section 2 / 6): the recolour block of a SAVED Threads set on an entrance prop. sub_833A1758(r3 = the task's recolour object, r4 = a 96-byte block) copies the block into the object; its only
// caller is the recolour task of a participant with a set (0x83391EF8). The block: u32 +0 = the entry-0 model of the made prop, +4 = the prop id, colour i = the words +16 + 16 i / +20 + 16 i / +24 + 16 i (R, G, B, each <= 255).
// Read only, then the original runs unchanged. A block that fails a check (the model is no event prop, the id differs, a colour above 255) is counted and ignored (prop_colour.h ReadBlock), never trusted.
// No toml line, no regeneration: the REX_HOOK_RAW pattern of model_release_hook.h (a strong definition replaces the weak alias of the recompiled function for every caller).
REX_EXTERN(__imp__sub_833A1758);
REX_HOOK_RAW(sub_833A1758) {
  namespace wr = rdr_scene::live::weaponrows;
  rdr_scene::live::propcolour::OnRecolourBlock(
      [](uint32_t a, uint32_t& v) { return wwe2k14::wrestlers::ReadWord(a, v); },
      [](uint32_t model, int32_t& id) { wr::EventProps::Entry e; if (!wr::Rows().tracker.events.Find(model, e)) return false; return id = e.id, true; }, ctx.r4.u32);
  rdr_scene::live::prop_read_note::NoteFromRecolourCall([](uint32_t a, uint32_t& v) { return wwe2k14::wrestlers::ReadWord(a, v); }, ctx.r3.u32);   // S111 FOLLOWUPS3: this task's CWeapon was built from its recoloured (SOBJ) read
  __imp__sub_833A1758(ctx, base);
}

// S111 STOCKBELT + BELTMASKNAME (docs\research\s111\BELTMASKNAME.md): the R5 composer's block of a CREATED title on a STOCK belt. sub_83327660(r3 = the composer object, r4 = the 96-byte block: +0 model, +4 id,
// +8 mode, colour k = words +16 + 16 k / +20 / +24) copies it into the object and arms the recolour; its 3 callers are mode 0 (the entrance belt, sub_83324840), 1 (the match weapon belt, sub_8258DC70), 2 (the ladder
// belt, sub_82576B98). Every mode is latched per model (belt_colour.h OnBeltBlock: the model checked against its owner = r3 minus the composer's place in it) and drawn with the cc_mask row and the mask its block
// names. Read only, then the original runs.
REX_EXTERN(__imp__sub_83327660);
REX_HOOK_RAW(sub_83327660) {
  namespace wr = rdr_scene::live::weaponrows;
  rdr_scene::live::beltcolour::OnBeltBlock(
      [](uint32_t a, uint32_t& v) { return wwe2k14::wrestlers::ReadWord(a, v); },
      [](uint32_t model, int32_t& id) { wr::EventProps::Entry e; if (!wr::Rows().tracker.events.Find(model, e)) return false; return id = e.id, true; }, ctx.r3.u32, ctx.r4.u32);
  __imp__sub_83327660(ctx, base);
}

// S111 BELTMASKNAME: the weapon manager's slot free sub_82590ED8 (r3 = the manager; it frees every slot's main and secondary models; 9 callers, among them the weapon data load sub_825910D8 +44, which then
// re-makes the slots and sends R5 mode 1's block at +C8): the match weapon belts' latches go with their models. Then the original runs unchanged.
REX_EXTERN(__imp__sub_82590ED8);
REX_HOOK_RAW(sub_82590ED8) {
  rdr_scene::live::beltcolour::DropOnSlotFree();
  __imp__sub_82590ED8(ctx, base);
}

// S111 BELTMASKNAME: the stage holder's member make sub_825771E8 (r3 = [0x837631C4], its one caller sub_825778F8 +74; it makes every member model [H+76+4k] and, for a ladder rig (type 4), sends R5 mode 2's
// block for member 1 at +F4): the ladder belts' latches go first (a member at a reused address must not keep the last rig's colours). Then the original runs unchanged.
REX_EXTERN(__imp__sub_825771E8);
REX_HOOK_RAW(sub_825771E8) {
  rdr_scene::live::beltcolour::DropOnMemberMake();
  __imp__sub_825771E8(ctx, base);
}

//@ hook_units: after=da39a3ee5e6b#55 replaces=0 wrap=0 lines=79
// S101 lane43: sub_82720658 (the char model reader) at 0x827207F0, just before it clears reader+100 / +96: r31 = the reader. Read only.
void wwe2k14_model_link(PPCRegister& r31) {
  {   // S110 SEATREL (MODELKEEP.md part 3): the descriptor the game just built takes the note of the read that built it (every player: not gated on the scene)
    const auto rw = [](uint32_t a, uint32_t& v) { return wwe2k14::wrestlers::ReadWord(a, v); };
    uint32_t desc = 0, key = 0, mgr = 0, arr = 0;
    if (rw(r31.u32 + 96, desc) && desc >= 0x10000 && rw(desc + 28, key) && rw(0x837635A4u, mgr) && mgr >= 0x10000 && rw(mgr + 8, arr) && arr >= 0x10000 && desc >= arr) {
      const uint32_t i = (desc - arr) / 192;
      uint32_t source = r31.u32;   // a character reads its own file; an entrance model (descriptors 9..11) is handed the bytes the entrance pre-reader read (claim 12)
      if (i >= 9 && i < 12) {
        uint32_t ctx = 0, pre = 0, pre68 = 0, mine68 = 0;
        if (rw(0x83924738u, ctx) && ctx >= 0x10000 && rw(ctx + 312 + 4 * (i - 9), pre) && pre >= 0x10000 && rw(pre + 68, pre68) && rw(r31.u32 + 68, mine68) && pre68 == mine68)
          source = pre;
        else {   // review S110 SEATREL F4: the hand-over test failed, so the building reader's own note (an earlier read of the same key, if any) names the file: say so, once per run
          static std::atomic<bool> logged{false};
          if (!logged.exchange(true))
            REXLOG_WARN("[wwe2k14][pac_answer] descriptor {} (entrance slot {}) key {}: pre-reader 0x{:08X} +68 0x{:08X} != the builder's +68 0x{:08X}: noted from the builder 0x{:08X}'s own read (first only)",
                        desc, i, key, pre, pre68, mine68, r31.u32);
        }
      }
      rdr_scene::live::model_file_note::NoteBuild(desc, key, source);
      {   // S111 LEVELSBYTE: the request byte +6 the texture reader built this model with ([r31+100] is still the request: the game's clear of it is the next store)
        uint32_t chosen = 0;
        uint8_t byte = 0;
        if (!rw(desc + 92, chosen)) chosen = 0;
        if (rdr_scene::live::build_levels_note::RequestByte(rw, r31.u32, byte)) rdr_scene::live::build_levels_note::NoteBuild(desc, key, chosen, byte);
        else rdr_scene::live::build_levels_note::Forget(desc);
      }
    }
  }
  // Gated on registration only, NOT on a sink being attached: models are built at match load, before a capture starts, and this is rare (a handful of
  // calls per load), so it costs nothing; the link must already be known when the first record is written.
  if (!rdr_scene::live::WrestlersRegistered()) return;
  wwe2k14::wrestlers::ModelLinkRead(rdr_scene::live::Wrestlers(), r31.u32,
                                    [](uint32_t a, uint32_t& v) { return wwe2k14::wrestlers::ReadWord(a, v); },
                                    [](const char* line) { REXLOG_INFO("{}", line); },   // S103 CMB: the [attire_compose] census line
                                    REXCVAR_GET(wwe2k14_rdr_attire_compose));
}

// S103 ARM / ARM2: sub_83418580 at its entry (the attire build's split setup, once per mask step): r3 = the composite, r4 = the step. Runs on the game thread, reads guest memory (the only host read of it),
// and latches the colours the game is about to paint with (attire_build.h: P+44 = the colour set, [P+16] + 132 set + 1320 the 48 bytes; HNN's open question, run wwe2k14_046: the link read comes before the game set them).
// The record side only reads the latch. Stream-free build, switch wwe2k14_rdr_attire_compose (the stream build's S100 pack hook supplies the atlas there); the use side is gated by wwe2k14_rdr_attire_remap (namedfail::HoleRule).
void wwe2k14_attire_build_step(PPCRegister& r3, PPCRegister& r4) {
  if (!REXCVAR_GET(wwe2k14_rdr_attire_compose)) return;
  const auto rw = [](uint32_t a, uint32_t& v) { return wwe2k14::wrestlers::ReadWord(a, v); };
  std::string line;
  if (attire_compose::BuildStepLine(rw, r3.u32, r4.u32, line)) REXLOG_INFO("{}", line);
  if (attire_build::Latch::Instance().OnBuildStep(rw, r3.u32, r4.u32, line) == attire_build::Step::kCaptured) {
    REXLOG_INFO("{}", line);
    REXLOG_INFO("{}", attire_build::CensusLine());
  }
}

// sub_82BD3620 at 0x82BD362C (after its prologue, before `lfs f0,0(r4)`): r3 = this, r4 = the delta vector. Log only.
void wwe2k14_skel_shift(PPCRegister& r3, PPCRegister& r4) {
  wwe2k14::wrestlers::OnSkelShift(r3.u32, r4.u32);  // S101 lane29: the delta the game adds to +192 / +200 after the update; read only
  if (!REXCVAR_GET(wwe2k14_skel_probe)) return;
  using namespace wwe2k14::fpprobe;
  const uint64_t frame = wwe2k14::g_guest_frame.load(std::memory_order_relaxed);
  std::string delta, old;
  SkelCopy(r4.u32, 16, delta);
  SkelCopy(r3.u32 + 80, 16, old);
  const uint32_t gtid = GuestThreadId();
  SkelLog& s = Skel();
  std::lock_guard<std::mutex> lock(s.mutex);
  if (!s.opened) SkelOpenLocked(s);
  if (s.tsv) {
    // Same columns as an S row: the old this+80..+88 in parents / local / out, the delta in off_x..off_w.
    std::fprintf(s.tsv,
                 "D\t%llu\t%u\t%08X\t0\t0\t%08X\t%08X\t%08X\t0\t0\t0\t0\t0\t%08X\t%08X\t%08X\t%08X\t0\t%08X\t0\t0\t0\t"
                 "0\n",
                 (unsigned long long)frame, gtid, r3.u32, BeWord(old, 0), BeWord(old, 4), BeWord(old, 8),
                 BeWord(delta, 0), BeWord(delta, 4), BeWord(delta, 8), BeWord(delta, 12), _mm_getcsr());
  }
  if (s.bin && SkelDumpFrame(frame)) {
    SkelWriteRecordLocked(s, 2, frame, gtid, r3.u32, 0, {&delta, &old});
    std::fflush(s.bin);
  }
}


//@ hook_units: after=da39a3ee5e6b#57 replaces=0 wrap=0 lines=48
// sub_823FABB8 at 0x823FACB8 (after `bl 0x823b7b90` returned): r30 = owner (character) object. Never changes a
// register or guest memory; with the setting on it may wait.
void wwe2k14_det_sync_motion(PPCRegister& r30) {
  if (!REXCVAR_GET(wwe2k14_det_inline_motion)) return;
  using namespace wwe2k14::fpprobe;
  const uint32_t worker = GuestU32(0x836F3A98);
  const uint32_t slot = GuestU32(r30.u32 + 1220);
  if (worker == 0 || slot >= 9) return;
  const uint32_t pending = worker + 100 + 4 * slot;
  const auto start = std::chrono::steady_clock::now();
  uint64_t spins = 0;
  bool timed_out = false;
  while (GuestU32(pending) == 0) {
    if (std::chrono::steady_clock::now() - start > std::chrono::milliseconds(kSyncMotionWaitMs)) {
      timed_out = true;
      break;
    }
    ++spins;
#ifdef _WIN32
    Sleep(0);
#endif
  }
  const uint64_t n = g_sync_waits.fetch_add(1) + 1;
  if (spins != 0) {
    const uint64_t us = static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::microseconds>(
                                                  std::chrono::steady_clock::now() - start)
                                                  .count());
    g_sync_spins.fetch_add(spins);
    g_sync_waited.fetch_add(1);
    g_sync_wait_us.fetch_add(us);
    uint64_t prev = g_sync_max_us.load(std::memory_order_relaxed);
    while (us > prev && !g_sync_max_us.compare_exchange_weak(prev, us)) {
    }
  }
  const uint64_t frame = wwe2k14::g_guest_frame.load(std::memory_order_relaxed);
  if (timed_out && g_sync_timeouts.fetch_add(1) < 4) {
    REXLOG_WARN("[wwe2k14][detmotion] worker did not finish slot {} within {} ms (frame {})", slot,
                kSyncMotionWaitMs, frame);
  }
  uint64_t next = g_sync_next_log_frame.load(std::memory_order_relaxed);
  if ((n == 1 || frame >= next) &&
      g_sync_next_log_frame.compare_exchange_strong(next, frame + kSyncMotionLogFrames)) {
    REXLOG_INFO("[wwe2k14][detmotion] frame {}: {} posts seen ({} had to wait; worker 0x{:08X}, this slot {}); "
                "{} spins, wait total {} us, longest {} us, {} timeouts",
                frame, n, g_sync_waited.load(), worker, slot, g_sync_spins.load(), g_sync_wait_us.load(),
                g_sync_max_us.load(), g_sync_timeouts.load());
  }
}
