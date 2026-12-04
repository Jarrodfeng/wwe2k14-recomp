"""S112 ATTCORE: builds + runs the host unit of src/importer/attire_card.h (tools/importer/attire_card_unit.cpp) and its planted twins. No game runs.

    py -I tools/importer/attire_card_selftest.py     compiles attire_card_unit.cpp with clang++ against src/importer/attire_card.h and attire_save.h
                                                     (+ src/seat_card.h, src/importer/attire_set.h, pack_io.h) and runs it (every check must PASS), then
                                                     against COPIES of each of the two headers that each carry one planted fault and requires the unit to
                                                     FAIL on each.

Exit 0 = the unit passes on the shipped header and fails on every planted twin.
"""
import os
import shutil
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.append(os.path.join(REPO, 'tools', 'harness'))
import plant_runner as pr   # noqa: E402  (the shared bounded pool of the planted builds)

HEADER = os.path.join(REPO, 'src', 'importer', 'attire_card.h')
SAVE_HEADER = os.path.join(REPO, 'src', 'importer', 'attire_save.h')
UNIT = os.path.join(HERE, 'attire_card_unit.cpp')
INCLUDES = [os.path.join(REPO, 'src', 'importer'), os.path.join(REPO, 'src')]

PLANTS = [
    # the game names one digit per attire: never more than ten
    ('count_not_clamped_to_ten', r'int\(std::min<size_t>\(std::max<size_t>\(list\.size\(\), 1\), size_t\(kMaxAttires\)\)\)', 'int(std::max<size_t>(list.size(), 1))'),
    # row 0's ring is the card's `source`, never a line
    ('row0_ring_written', r'for \(size_t k = 1; k < n; \+\+k\)\r?\n    extra\.emplace_back\(kRingKey', 'for (size_t k = 0; k < n; ++k)\n    extra.emplace_back(kRingKey'),
    # writing again must replace the old attire lines
    ('old_lines_kept_on_write', r'if \(kv\.first != kRingKey && kv\.first != kEntranceKey && kv\.first != kNameKey\) kept\.push_back\(kv\);', 'kept.push_back(kv);'),
    # S112 ATTIRENAME: ... and the old name lines
    ('old_name_lines_kept', r'if \(kv\.first != kRingKey && kv\.first != kEntranceKey && kv\.first != kNameKey\) kept\.push_back\(kv\);',
     'if (kv.first != kRingKey && kv.first != kEntranceKey) kept.push_back(kv);'),
    # a row's name is written
    ('name_line_not_written', r'!nm\.empty\(\) && nm != DefaultName\(int\(k\)\)\) extra\.emplace_back\(kNameKey', '!nm.empty() && false) extra.emplace_back(kNameKey'),
    # a name is cut at the cap
    ('name_not_capped', r'if \(o\.size\(\) > kMaxNameChars\) o\.resize', 'if (false) o.resize'),
    # a name holds printable ASCII only
    ('name_not_ascii', r'if \(ch >= 0x20 && ch < 0x7F\) o \+= char\(ch\);', 'o += char(ch);'),
    # a rename is not a change of his file
    ('names_make_his_file', r'if \(kv\.first == kRingKey \|\| kv\.first == kEntranceKey\) v\.push_back\(kv\);',
     'if (kv.first == kRingKey || kv.first == kEntranceKey || kv.first == kNameKey) v.push_back(kv);'),
    # each seat has its own ten label ids
    ('seat_label_stride', r'kSeatLabelBase \+ uint32_t\(seat\) \* 10u \+ uint32_t\(k\)', 'kSeatLabelBase + uint32_t(seat) + uint32_t(k)'),
    # a gap ends the rows
    ('gap_does_not_end_rows', r'for \(int k = 1; k < kMaxAttires && !ring\[k\]\.empty\(\); \+\+k\)', 'for (int k = 1; k < kMaxAttires; ++k)'),
    # a row with no ring stops the writer
    ('empty_ring_row_written', r'if \(list\[k\]\.ring\.empty\(\) \|\| !detail::OneLine\(list\[k\]\.ring\)\) n = k;', 'if (false) n = k;'),
    # the table's count word
    ('table_count_missing', r'  PutBe\(&t\[kCosCountAt\], 1\);', ''),
    # every slot open
    ('slots_locked', r'PutBe\(&r\[12 \+ 8 \* size_t\(s\)\], 0xFFFFFFFFu\);', 'PutBe(&r[12 + 8 * size_t(s)], 0u);'),
    # guest memory is big-endian
    ('record_little_endian', r'p\[0\] = uint8_t\(v >> 24\), p\[1\] = uint8_t\(v >> 16\), p\[2\] = uint8_t\(v >> 8\), p\[3\] = uint8_t\(v\);',
     'p[3] = uint8_t(v >> 24), p[2] = uint8_t(v >> 16), p[1] = uint8_t(v >> 8), p[0] = uint8_t(v);'),
    # slot 0 keeps the game's "Original Attire"
    ('slot0_label_ours', r's == 0 \? kOriginalAttireText : SeatLabelId\(id, s\)', 'SeatLabelId(id, s)'),
    # the record's count is at least 1 (a record of 0 slots would offer no attire at all)
    ('record_count_floor_zero', r'  count = std::clamp\(count, 1, int\(kCosSlots\)\);', '  count = std::clamp(count, 0, int(kCosSlots));'),
    # only slots 1..9 are our labels
    ('label_slot0_answered', r'return k >= 1;  // \(slot 0 is the game', 'return k >= 0;  // (slot 0 is the game'),
]

SAVE_PLANTS = [
    # an added row is removed when undone (a removed row's model leaves his file)
    ('added_row_kept', r'      drop\.insert\(i\);', '      (void)i;'),
    # a replaced model comes back (his own entrance after a separate one is removed)
    ('replaced_not_restored', r"e\.blob\.assign\(x\.blob\.begin\(\) \+ 13, x\.blob\.begin\(\) \+ 13 \+ ptrdiff_t\(word\)\), e\.alias = -1;", 'e.alias = -1;'),
    # a replaced alias row points where it pointed
    ('alias_not_restored', r'e\.blob\.clear\(\), e\.alias = int\(word\);', 'e.blob.clear();'),
    # the first write of a name in one build is the one recorded
    ('later_write_recorded', r'    if \(!detail_save::Saved\(save, name\)\) \{', '    {'),
    # the alias rows after a removed row are re-pointed
    ('alias_not_remapped', r'      e\.alias = to\[size_t\(e\.alias\)\];', '      (void)0;'),
    # the save directory never reaches his model
    ('save_dir_kept', r'  p\.dirs\.erase\(sv\);', '  (void)0;'),
]


def run_test(exe, tag):
    import subprocess
    try:
        r = subprocess.run([exe], capture_output=True, text=True, timeout=60)
    except subprocess.TimeoutExpired:
        return 1, 'FAIL timeout\nFAIL attire_card_unit: timeout\n'
    return r.returncode, r.stdout


def main():
    tmp = tempfile.mkdtemp(prefix='attire_card_unit_')
    problems = []
    try:
        for n, (header, plants) in enumerate(((HEADER, PLANTS), (SAVE_HEADER, SAVE_PLANTS))):
            sub = os.path.join(tmp, str(n))   # (each header's variants in their own folder: the shipped build's tag is the same)
            os.makedirs(sub)
            sh, outs = pr.run_unit_plants([UNIT], INCLUDES, ['-std=c++17', '-Wall'], header, [], plants, run_test, 'attire_card_unit.exe', sub,
                                          pr.parse_jobs(sys.argv[1:]))
            if sh.out and n == 0:
                sys.stdout.write(sh.out)
            lines, probs = pr.judge(sh, outs, 'attire_card_unit')
            print('-- %s' % os.path.basename(header))
            for line in lines:
                print(line)
            problems += probs
    finally:
        shutil.rmtree(tmp, ignore_errors=True)
    for p in problems:
        print('PROBLEM: ' + p)
    print('attire_card_selftest: %s (%d plants)' % ('OK' if not problems else '%d problem(s)' % len(problems), len(PLANTS) + len(SAVE_PLANTS)))
    return 1 if problems else 0


if __name__ == '__main__':
    sys.exit(main())
