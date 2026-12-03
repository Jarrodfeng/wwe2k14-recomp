"""S112 STATEKEYS: builds + runs the host unit of src/state_keys_core.h (tools/seats/state_keys_unit.cpp) and its planted twins. No game runs.

    py -I tools/seats/state_keys_selftest.py   compiles state_keys_unit.cpp with clang++ against src/state_keys_core.h and runs it (every check must
                                               PASS, no warning), then against COPIES of the header that each carry one planted fault and requires
                                               the unit to FAIL on each.

Exit 0 = the unit passes on the shipped header and fails on every planted twin.
"""
import os
import re
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
HEADER = os.path.join(REPO, 'src', 'state_keys_core.h')
NAME = 'state_keys_core.h'

PLANTS = [
    ('gone_man_keeps_his_seat', r'want = it == seat_of\.end\(\) \? sr::kNoChar : it->second;', 'want = it == seat_of.end() ? id : it->second;'),
    ('nobody_kept', r'\} else if \(\(\*refs\)\[k\]\.kind == RefKind::kNobody\) \{(\r?\n) +want = sr::kNoChar;', r'} else if ((*refs)[k].kind == RefKind::kNobody) {\1      ;'),
    ('v1_frame_seat_kept', r'if \(id != sr::kNoChar && FrameSeat\(r, id\)\) want = sr::kNoChar;', ';'),
    ('packed_by_seat', r'if \(o != owners\.end\(\) && seat_card::ValidKey\(o->second\)\)', 'if (false)'),
    ('hide_not_only_attires', r' && st::Be32\(rec \+ kAttireWord\) != 0 && st::Be32\(rec \+ kBasedOn\) == uint32_t\(seat\);', ' && st::Be32(rec + kBasedOn) == uint32_t(seat);'),
    ('relink_ignores_print', r' \|\| CawPrint\(rec\) != l\.print\) return false;', ') return false;'),
    ('relink_steals_based_attire', r'  if \(on != sr::kNoChar\) return false;(\r?\n)', ''),  # (review) an attire based on another seat is not his
    ('relink_misses_still_based', r'  if \(on == uint32_t\(seat\)\) return true;(\r?\n)', ''),  # (review) a restored guest's attire is his, not 'left parked'
    ('print_covers_parked_word', r'    if \(i >= kBasedOn && i < kBasedOn \+ 4\) continue;(\r?\n)', ''),
    ('refs_kind_unchecked', r'if \(e\[0\] > uint8_t\(RefKind::kNobody\)\)', 'if (false)'),
    ('base_twice_accepted', r'if \(!seen\.insert\(l\.slot\)\.second\) \{ err = "state: BASE', 'if (false) { err = "state: BASE'),
    # (S112 STATEKEYS2) the away table
    ('waiting_not_kept', r'if \(it == seat_of\.end\(\)\) n\.waiting\[int\(k\)\] = \(\*refs\)\[k\]\.key;', ';'),
    ('forget_not_remembered', r'if \(!holder\.empty\(\) && seat_card::ValidKey\(gone\)\) away\[holder\]\[int\(k\)\] = gone;', ';'),
    ('forget_any_holder', r'if \(!holder\.empty\(\) && seat_card::ValidKey\(gone\)\)', 'if (seat_card::ValidKey(gone))'),
    ('holder_frame_seat_by_id', r'if \(!FrameSeat\(r, id\)\) return IdHolder\(id\);', 'return IdHolder(id);'),
    ('holder_leading_zero', r'return v <= st::kLastId && IdHolder\(v\) == h;', 'return v <= st::kLastId;'),
    ('merge_over_filled_slot', r' \|\| st::Be16\(row \+ RefOff\(size_t\(k\)\)\) != sr::kNoChar\) continue;', ') continue;'),
    ('away_lays_over_player', r'if \(now == sr::kNoChar\) st::PutBe16', 'if (true) st::PutBe16'),
    ('away_slot_twice', r'if \(!a\[w\[0\]\]\.emplace\(w\[1\]\[0\] - \'0\', w\[2\]\)\.second\) \{', 'if (false) {'),
    # (S112 STATEKEYS2 review) the created attires MOVE with him: the slot left as the game's empty slot, written back only into a free slot
    ('vacate_only_hides', r'  std::memset\(rec, 0, sr::kCawStride\);', '  rec[kCawUsed] = 0;'),  # the landed design: Create a Superstar's NEW search takes it
    ('vacate_anyones_record', r'if \(rec\[kCawUsed\] == 0 \|\| !SameCaw\(rec, m\.rec\.data\(\)\)\) return false;', 'if (rec[kCawUsed] == 0) return false;'),
    ('same_caw_skips_stamp', r'    if \(i >= kBasedOn && i < kBasedOn \+ 4\) continue;(\r?\n)    if \(rec\[i\] != mine\[i\]\) return false;',
     r'    if (i >= kBasedOn && i < kBasedOn + 4) continue;\1    if (i >= kCawStamp && i < kCawStamp + 4) continue;\1    if (rec[i] != mine[i]) return false;'),
    ('restore_over_taken', r'    if \(!SameCaw\(rec, m\.rec\.data\(\)\)\) return Back::kTaken;(\r?\n)', ''),
    ('restore_keeps_old_base', r'  st::PutBe32\(rec \+ kBasedOn, uint32_t\(seat\)\);(\r?\n)  return Back::kWritten;', r'  return Back::kWritten;'),
    ('restore_keeps_frame_refs', r'  LayRefs\(rec, nullptr, r, \{\}\);(\r?\n)', ''),
    ('carry_drops_waiting', r'    if \(!listed\) now\.push_back\(m\);', '    ;'),
    ('carry_keeps_back', r'    if \(there\(m\)\) continue;', '    ;'),
    ('caws_twice_accepted', r'if \(!seen\.insert\(\{m\.slot, m\.Stamp\(\)\}\)\.second\) \{ err', 'if (false) { err'),
    ('caws_not_attire_accepted', r'if \(m\.rec\[kCawUsed\] == 0 \|\| st::Be32\(m\.rec\.data\(\) \+ kAttireWord\) == 0\) \{ err', 'if (false) { err'),
    ('caws_count_unchecked', r'if \(moves\.size\(\) > kMaxCaws\) \{', 'if (false) {'),
    # (S112 STATEKEYS3) another free slot, the returned rule, the counts
    ('where_back_not_empty_slot', r'if \(r && EmptyCaw\(r\) && file_free\(i\)\)', 'if (r && r[kCawUsed] == 0 && file_free(i))'),
    ('where_back_over_package', r'if \(r && EmptyCaw\(r\) && file_free\(i\)\)', 'if (r && EmptyCaw(r))'),
    ('where_back_never_moves', r'return \{i, Back::kMoved\};', 'return {};'),
    ('where_back_no_search', r'    if \(i != int\(m\.slot\) && holds\(i\)\) return \{i, Back::kThere\};', '    if (false) return {i, Back::kThere};'),
    ('where_back_over_taken_own', r'if \(own && own\[kCawUsed\] == 0 && !claimed', 'if (own && !claimed'),
    ('where_back_ignores_claimed', r'    if \(claimed\.count\(i\)\) continue;', '    ;'),
    ('returned_empty_dropped', r'  return !landed_file_there;', '  return true;'),
    ('returned_edit_kept', r'  if \(landed_rec\[kCawUsed\] != 0\) return landed_file_there;(\r?\n)', ''),
    ('returned_used_without_package', r'if \(landed_rec\[kCawUsed\] != 0\) return landed_file_there;', 'if (landed_rec[kCawUsed] != 0) return true;'),  # (review)
    ('stats_kept', r'    st::PutBe32\(p \+ 4 \* k, 0\);', '    ;'),
    ('stats_over_minus_one', r'if \(w == 0 \|\| w == 0xFFFFFFFFu\) continue;', 'if (w == 0) continue;'),
    ('stats_wrong_index', r'2u \* uint32_t\(id\) \+ kStatsFirst', 'uint32_t(id) + kStatsFirst'),
]


def find_clang():
    for c in (shutil.which('clang++'), r'C:\Program Files\LLVM\bin\clang++.exe', '/usr/bin/clang++'):
        if c and os.path.isfile(c):
            return c
    raise RuntimeError('no clang++ found (tools\\env.ps1 puts the project\'s LLVM on PATH)')


def build(text, tmp, tag):
    inc = os.path.join(tmp, tag)
    os.makedirs(inc, exist_ok=True)
    with open(os.path.join(inc, NAME), 'w', encoding='utf-8', newline='') as f:
        f.write(text)
    exe = os.path.join(inc, 'state_keys_unit.exe')
    r = subprocess.run([find_clang(), '-std=c++20', '-Wall', '-I', inc, '-I', os.path.join(REPO, 'src'), os.path.join(HERE, 'state_keys_unit.cpp'), '-o', exe],
                       capture_output=True, text=True, timeout=300)
    if r.returncode != 0 or not os.path.isfile(exe):
        raise RuntimeError('state_keys_unit did not compile (%s): %s' % (tag, (r.stdout + r.stderr)[-800:]))
    return exe, r.stdout + r.stderr


def run(exe):
    r = subprocess.run([exe], capture_output=True, text=True, timeout=60)
    return r.returncode, r.stdout


def main():
    text = open(HEADER, encoding='utf-8', newline='').read()
    problems = []
    tmp = tempfile.mkdtemp(prefix='state_keys_unit_')
    try:
        exe, warn = build(text, tmp, 'shipped')
        if 'warning' in warn:
            problems.append('the unit compiles with warnings: ' + warn[-300:])
        rc, out = run(exe)
        print(out.strip())
        if rc != 0:
            problems.append('the unit fails on the shipped header')
        for name, pat, rep in PLANTS:
            new, n = re.subn(pat, rep, text, count=1)
            if n != 1:
                problems.append('plant %s: its pattern is not in the header' % name)
                continue
            pexe, _ = build(new, tmp, name)
            prc, pout = run(pexe)
            if prc == 0:
                problems.append('plant %s: the unit still passes' % name)
            elif 'FAIL ' not in pout:
                problems.append('plant %s: the unit ended with code %d without a FAIL line (a crash, not a caught fault)' % (name, prc))
            else:
                print('plant %s: caught (%s)' % (name, pout.strip().splitlines()[-1] if pout.strip() else 'exit %d' % prc))
    finally:
        shutil.rmtree(tmp, ignore_errors=True)
    for p in problems:
        print('PROBLEM ' + p)
    print('state_keys_selftest: %s' % ('OK' if not problems else '%d problem(s)' % len(problems)))
    return 1 if problems else 0


if __name__ == '__main__':
    sys.exit(main())
