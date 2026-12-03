"""S112 GUESTKEEP: builds + runs the host unit tools/seats/guest_keep_unit.cpp and its planted twins. No game runs.

    py -I tools/seats/guest_keep_selftest.py   compiles guest_keep_unit.cpp with clang++ against src/guest_keep_core.h, src/seat_bind_core.h and
                                               src/slot_handover_core.h (every check must PASS), then once per plant against copies of those headers in
                                               which ONE carries a planted fault, and requires the unit to FAIL on each, by a printed FAIL line and its own
                                               summary (a crash is a problem, not a caught fault). The unit writes nothing.

Every variant's folder holds a copy of all four headers that include one another by quotes (seats_core.h includes seat_bind_core.h, slot_handover_core.h
includes both), so a planted copy is the one every include sees. Exit 0 = the unit passes on the shipped headers and fails on every planted twin.
The plant patterns use \\r?\\n (a checkout may have CRLF files).
"""
import os
import re
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.append(os.path.join(REPO, 'tools', 'harness'))
import plant_runner as pr   # S110 PLANTFAST: the shared bounded pool of the planted builds

SRC = os.path.join(REPO, 'src')
KEEP, BIND, HAND, SEATS = 'guest_keep_core.h', 'seat_bind_core.h', 'slot_handover_core.h', 'seats_core.h'
COPIED = [KEEP, BIND, HAND, SEATS, 'seat_refs_core.h', 'state_keys_core.h']   # written into every variant's folder (the planted one replaced); (S112 STATEKEYS) slot_handover_core.h includes state_keys_core.h -> seat_refs_core.h -> seats_core.h

PLANTS = [
    # ---- rule 2a: the places that name a seat (guest_keep_core.h)
    ('title_holder_offset_wrong', r'Be32\(r \+ kHolders \+ 4 \* k\) == id', 'Be32(r + kHolders + 4 + 4 * k) == id', KEEP),
    ('title_universe_set_ignored', r'if \(Be32\(r \+ kUniHolders \+ 4 \* k\) == id\) return', 'if (false) return', KEEP),
    ('title_last_record_skipped', r'for \(uint32_t t = 0; t < kTitleCount; \+\+t\) \{', 'for (uint32_t t = 0; t + 1 < kTitleCount; ++t) {', KEEP),
    ('team_count_ignored', r'const uint32_t n = r\[kTeamCountByte\] < kTeamMaxMembers \? r\[kTeamCountByte\] : kTeamMaxMembers;', 'const uint32_t n = kTeamMaxMembers;', KEEP),
    ('team_second_set_ignored', r'for \(uint32_t i = 0; i < kTeamsPerSet \* kTeamSets; \+\+i\) \{', 'for (uint32_t i = 0; i < kTeamsPerSet; ++i) {', KEEP),
    ('rivalry_unused_counted', r'      if \(r\[kRivalUsed\] == 0\) continue;(\r?\n)', r'\1', KEEP),
    ('rivalry_last_id_skipped', r'for \(uint32_t j = 0; j < kRivalIds; \+\+j\)', 'for (uint32_t j = 0; j + 1 < kRivalIds; ++j)', KEEP),
    ('story_empty_slot_counted', r'      if \(Be16\(r\) == 0\) continue;(\r?\n)', r'\1', KEEP),
    ('story_step_two', r'kStoryIds \+ kStoryIdStep \* j', 'kStoryIds + 2 * j', KEEP),
    ('plan_kind_ignored', r'const uint32_t n = r\[kPlanKind\] == 0 \? 2 : r\[kPlanKind\] == 1 \? 4 : 0;', 'const uint32_t n = 4;', KEEP),
    ('card_played_counted', r'      if \(r\[kMatchStatus\] == us::kStatusResult\) continue;[^\r\n]*(\r?\n)', r'\1', KEEP),
    ('card_count_ignored', r'n = r\[kMatchPeople\] < cap \? r\[kMatchPeople\] : cap;', 'n = cap;', KEEP),
    ('card_rumble_as_ordinary', r'const bool rumble = RumbleType\(r\[kMatchType\]\), bare', 'const bool rumble = false, bare', KEEP),
    ('card_bare_kind_ignored', r'bare = !rumble && BareKind\(r\);', 'bare = false;', KEEP),
    ('card_bare_kind_any_bit', r'return \(m\[kMatchKindByte\] & 7\) == 4;', 'return (m[kMatchKindByte] & 4) != 0;', KEEP),
    ('seat_range_unchecked', r'  if \(seat < 100 \|\| seat > 499\) return \{\};(\r?\n)', r'\1', KEEP),
    ('kept_every_guest', r'    if \(w\.empty\(\)\) continue;(\r?\n)', r'\1', KEEP),
    ('pending_universe_counted', r'const std::string w = Why\(b, seat, !\(pending && pending->count\(seat\)\)\);', 'const std::string w = Why(b, seat);', KEEP),
    # ---- rule 2b: the pager never unbinds a kept guest; the pages are cut from the rest (seat_bind_core.h)
    ('kept_seat_bindable', r'    v\.erase\(std::remove_if\(v\.begin\(\), v\.end\(\), \[&\]\(int s\) \{ return kept\.count\(s\) != 0; \}\), v\.end\(\)\);[^\r\n]*(\r?\n)', r'\1', BIND),
    ('kept_guest_paged', r'if \(!IsKept\(e\.key\)\) v\.push_back\(e\);', 'v.push_back(e);', BIND),
    ('kept_guest_unbound_as_stale', r'    for \(const auto& kv : kept\) target\.erase\(kv\.first\);[^\r\n]*(\r?\n)', r'\1', BIND),
    ('pagecount_whole_library', r'const size_t p = Bindable\(\)\.size\(\), l = Paged\(\)\.size\(\);', 'const size_t p = Bindable().size(), l = library.size();', BIND),
    ('page_cut_from_whole_library', r'i < paged\.size\(\) && i < \(size_t\(k\) \+ 1\) \* seats\.size\(\); \+\+i\) page\.push_back\(paged\[i\]\.key\);',
     'i < library.size() && i < (size_t(k) + 1) * seats.size(); ++i) page.push_back(library[i].key);', BIND),
    ('pageof_whole_library', r'if \(paged\[i\]\.key == key\) r\.page = int\(i / p\);', 'if (i < library.size() && library[i].key == key) r.page = int(i / p);', BIND),
    # ---- rule 1: the save's guest is restored at the load (slot_handover_core.h)
    ('restore_never', r'if \(k && owner && RestoresGuest\(\*owner, r, s, \*k, restored\)\) \{', 'if (false) {', HAND),
    ('restore_any_word', r'    if \(w == "guest"\) return true;', '    if (!w.empty()) return true;', HAND),
    ('restore_card_gone', r'  if \(!lib\) return false;(\r?\n)', r'\1', HAND),
    ('restore_off_frame', r'\|\| !r\.frame\.Find\(seat\)\) return false;', ') return false;', HAND),
    ('restore_over_resident', r'st::StateOf\(r, uint32_t\(seat\)\) != st::SeatState::kEmpty \|\| ', '', HAND),
    ('restore_twice', r'  return done\.insert\(key\)\.second;', '  return done.insert(key).second || true;', HAND),
    # ---- the restore window: a restored seat answers valid in the roster check until he is seated (slot_handover_core.h RestoreWindow)
    ('window_answer_dropped', r'return check_depth > 0 && r4 == 1 && seats\.count\(seat\) != 0;', 'return false;', HAND),
    ('window_outside_check', r'return check_depth > 0 && r4 == 1 && seats\.count', 'return r4 == 1 && seats.count', HAND),
    ('window_any_ask', r'return check_depth > 0 && r4 == 1 && seats\.count', 'return check_depth > 0 && seats.count', HAND),
    ('window_never_closed', r'void Close\(int seat\) \{ seats\.erase\(seat\); \}', 'void Close(int seat) { (void)seat; }', HAND),
    ('window_kept_across_loads', r'    seats\.clear\(\);(\r?\n)', r'\1', HAND),
]


def find_clang():
    for c in (shutil.which('clang++'), r'C:\Program Files\LLVM\bin\clang++.exe', '/usr/bin/clang++'):
        if c and os.path.isfile(c):
            return c
    raise RuntimeError('no clang++ found (tools\\env.ps1 puts the project\'s LLVM on PATH)')


def build(texts, tmp, tag):
    """texts = {file name: text} of the four headers (one of them planted, or none): all written into tmp\\tag, compiled with -I tmp\\tag first."""
    inc = os.path.join(tmp, tag)
    os.makedirs(inc, exist_ok=True)
    for name, text in texts.items():
        with open(os.path.join(inc, name), 'w', encoding='utf-8', newline='') as f:
            f.write(text)
    exe = os.path.join(inc, 'guest_keep_unit.exe')
    r = subprocess.run([find_clang(), '-std=c++20', '-Wall', '-D_CRT_SECURE_NO_WARNINGS', '-I', inc, '-I', SRC, os.path.join(HERE, 'guest_keep_unit.cpp'), '-o', exe],
                       capture_output=True, text=True, timeout=300)
    if r.returncode != 0 or not os.path.isfile(exe):
        raise RuntimeError('guest_keep_unit did not compile (%s): %s' % (tag, (r.stdout + r.stderr)[-800:]))
    return exe, (r.stdout + r.stderr)


def run_test(exe, tag=None):
    try:
        r = subprocess.run([exe], capture_output=True, text=True, timeout=60)
    except subprocess.TimeoutExpired:
        return 1, 'FAIL timeout\n'
    return r.returncode, r.stdout


def main():
    problems = []
    tmp = tempfile.mkdtemp(prefix='guest_keep_unit_')
    try:
        texts = {name: open(os.path.join(SRC, name), encoding='utf-8', newline='').read() for name in COPIED}
        variants = []
        for name, pat, rep, fname in PLANTS:
            new, n = re.subn(pat, rep, texts[fname], count=1)
            planted = dict(texts)
            planted[fname] = new
            variants.append((name, n, planted))
        sh, outs = pr.run_variants(texts, variants, lambda t, tag: build(t, tmp, tag), lambda art, tag: run_test(art[0], tag), pr.parse_jobs(sys.argv[1:]), None)
        if sh.error:
            raise RuntimeError(sh.error)
        if 'warning' in sh.art[1]:
            problems.append('the unit compiles with warnings: ' + sh.art[1][-400:])
        sys.stdout.write(sh.out)
        if sh.rc != 0 or 'PASS guest_keep_unit' not in sh.out:
            problems.append('the unit FAILS on the shipped headers (or ended without its summary line)')
        for o in outs:
            if o.matches != 1:
                problems.append('plant %s: the pattern matched %d times (the header changed under the plant)' % (o.name, o.matches))
                continue
            if o.error:
                problems.append('plant %s: %s' % (o.name, o.error))
                continue
            failed = [l for l in o.out.splitlines() if l.startswith('FAIL ')]
            if o.rc == 0:
                problems.append('plant %s: the unit still PASSES' % o.name)
            elif not failed or 'FAIL guest_keep_unit' not in o.out:
                problems.append('plant %s: the unit ended with code %d without a FAIL line and its summary (a crash, not a caught fault)' % (o.name, o.rc))
            print('plant %-36s unit %s (%d failing checks)%s' % (o.name, 'FAILS' if o.rc else 'PASSES', len(failed), ': ' + failed[0][6:80].strip() if failed else ''))
    finally:
        shutil.rmtree(tmp, ignore_errors=True)
    for p in problems:
        print('PROBLEM: ' + p)
    print('guest_keep_selftest: %s (%d plants)' % ('OK' if not problems else '%d problem(s)' % len(problems), len(PLANTS)))
    return 1 if problems else 0


if __name__ == '__main__':
    sys.exit(main())
