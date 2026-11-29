r"""S111 BOOTPROMPT: the DLC precondition of a run (docs\research\s111\FOREIGNSAVE.md). A save that records DLC packs (the saved mask, `q save dlc`) booted
by a run that offers the game none of them gets the game's own box 50235 at boot ("This save data can't be used due to missing or damaged downloadable
content"), which waits for A. Warned BEFORE launch, with the flag to add; never an abort.

  py -I tools\bench\dlc_precondition.py --data NAME|PATH [--flags "FINAL FLAGS"] [--route R]    print the warning (or nothing)
  py -I tools\bench\dlc_precondition.py --selftest                                              planted masks / flag sets / folders + twins

Rules (all [C] from FOREIGNSAVE except the folder-name mapping):
  * the saved mask: bit N = pack N (the game's DLC gate takes ids 1-5; 6 is the Superstar Importer's, which the lint does not judge: it comes from the mods folder);
  * the run offers a pack only with --wwe2k14_dlc=true (src\dlc.h Install): the packs of the DLC folder (--wwe2k14_dlc_dir, default game_data\dlc next to the
    main checkout) plus --wwe2k14_dlc_extra_dir, minus --wwe2k14_dlc_off=IDS;
  * the pack ids are read from the folder NAMES only ("DLC Pack N" = id N + 1: run 7321's log, pack 2 'DLC Pack 1' .. pack 5 'DLC Pack 4') [L]: a folder whose
    name has no number is counted as unknown and the warning says so. The game reads the id from the package itself; this lint never opens a package.
  * the game's check: it refuses (box 50235) when a saved pack bit is missing from the offered set; extra offered packs are fine (IMP_ADV row 5)."""
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(HERE, '..', 'save'))
import save_read as _S  # noqa: E402  (MAIN: the main checkout, whose game_data holds the packs)

GATE_IDS = (1, 2, 3, 4, 5)
BOX = 50235
NAME_RX = re.compile(r'pack\s*(\d+)', re.I)


def truthy(v):
    return str(v).strip().strip('"').lower() in ('1', 'true', 'on', 'yes')


def saved_packs(mask):
    return [i for i in GATE_IDS if mask & (1 << i)]


def folder_ids(folder):
    """(ids by name, names that gave no id) of the pack folders directly in FOLDER (names only)."""
    ids, unknown = [], []
    try:
        names = sorted(n for n in os.listdir(folder) if os.path.isdir(os.path.join(folder, n)))
    except OSError:
        return ids, unknown
    for n in names:
        m = NAME_RX.search(n)
        if m and 1 <= int(m.group(1)) + 1 <= 5:
            ids.append(int(m.group(1)) + 1)
        else:
            unknown.append(n)
    return ids, unknown


def offered(flags, main=None):
    """(set of pack ids the run offers, unknown folder names) from the final flags {name: value} (--wwe2k14_dlc ...)."""
    if not truthy(flags.get('wwe2k14_dlc', 'false')):
        return set(), []
    main = main or _S.MAIN
    d = (flags.get('wwe2k14_dlc_dir') or '').strip('"') or os.path.join(main, 'game_data', 'dlc')
    ids, unknown = folder_ids(d)
    x = (flags.get('wwe2k14_dlc_extra_dir') or '').strip('"')
    if x:
        i2, u2 = folder_ids(x)
        ids, unknown = ids + i2, unknown + u2
    off = {int(t) for t in re.findall(r'\d+', flags.get('wwe2k14_dlc_off', '') or '')}
    return {i for i in ids if i not in off}, unknown


def span(ids):
    ids = sorted(ids)
    out, i = [], 0
    while i < len(ids):
        j = i
        while j + 1 < len(ids) and ids[j + 1] == ids[j] + 1:
            j += 1
        out.append(str(ids[i]) if i == j else f'{ids[i]}-{ids[j]}')
        i = j + 1
    return ', '.join(out)


def route_answers_box(route, root, box=BOX, _seen=None):
    """True when the route's lines, `include`s followed, hold `answer_box BOX` (the boot's table: nav\\boot_boxes.txt)."""
    _seen = _seen if _seen is not None else set()
    route = os.path.abspath(route)
    if route in _seen or not os.path.isfile(route):
        return False
    _seen.add(route)
    for ln in open(route, encoding='utf-8', errors='replace'):
        t = ln.split('#', 1)[0].strip()
        m = re.match(r'^answer_box\s+(\d+)\b', t)
        if m and int(m.group(1)) == box:
            return True
        m = re.match(r'^include\s+(\S+)', t)
        if m:
            n = m.group(1)
            for base in (os.path.dirname(route), os.path.join(root, 'tools', 'input_scripts', 'nav'), os.path.join(root, 'tools', 'input_scripts')):
                for cand in (n, n + '.txt'):
                    p = os.path.join(base, cand)
                    if os.path.isfile(p):
                        if route_answers_box(p, root, box, _seen):
                            return True
                        break
    return False


def warn(mask, flags, route=None, root=None, main=None):
    """The warning line (str) when the saved mask needs packs the run does not offer, else None."""
    need = saved_packs(mask)
    if not need:
        return None
    have, unknown = offered(flags, main)
    missing = [i for i in need if i not in have]
    if not missing:
        return None
    s = f'this save needs packs {span(need)}, the run does not offer {"them" if missing == need else "pack(s) " + span(missing)}: box {BOX} at boot'
    if unknown:
        s += f' ({len(unknown)} DLC folder name(s) carry no pack number and were not counted: {", ".join(unknown[:3])})'
    if route and root and route_answers_box(route, root):
        s += '; the route\'s boot answers it (nav\\boot_boxes.txt) and the game then loads the save without the missing packs'
    else:
        s += '; the route does not answer it, so the boot waits at the box'
    if not truthy(flags.get('wwe2k14_dlc', 'false')):
        s += '. Add --wwe2k14_dlc=true to offer the packs in game_data\\dlc'
    else:
        s += '. The run offers ' + (span(have) if have else 'no packs') + ': check --wwe2k14_dlc_dir / --wwe2k14_dlc_off'
    return s


def _selftest():
    import tempfile
    fails = []

    def check(name, cond, got=''):
        if not cond:
            fails.append(f'{name}: {got}')

    with tempfile.TemporaryDirectory() as td:
        main = os.path.join(td, 'main')
        for i in (1, 2, 3, 4):
            os.makedirs(os.path.join(main, 'game_data', 'dlc', f'DLC Pack {i}'))
        os.makedirs(os.path.join(main, 'game_data', 'dlc', 'notes'))
        on = {'wwe2k14_dlc': 'true'}
        # the tester's save (0x3C) against no DLC: the warning, with the flag to add
        w = warn(0x3C, {}, main=main)
        check('0x3C no dlc warns', w and 'packs 2-5' in w and 'box 50235' in w and '--wwe2k14_dlc=true' in w, w)
        # twin: the flag on, packs 2-5 offered by their folder names (the 'notes' folder is unknown, said so)
        w2 = warn(0x3C, on, main=main)
        check('0x3C with dlc: only the unknown-folder note is left to the offered set', w2 is None, w2)
        # no packs saved: never warns
        check('mask 0 never warns', warn(0, {}, main=main) is None)
        check('mask 0x40 (importer pack only) not judged', warn(0x40, {}, main=main) is None)
        # a pack switched off
        w3 = warn(0x3C, {'wwe2k14_dlc': 'true', 'wwe2k14_dlc_off': '3,5'}, main=main)
        check('off 3,5 warns about 3, 5', w3 and 'pack(s) 3, 5' in w3, w3)
        # the dlc folder flag points at an empty folder
        os.makedirs(os.path.join(td, 'empty'))
        w4 = warn(0x3C, {'wwe2k14_dlc': 'true', 'wwe2k14_dlc_dir': os.path.join(td, 'empty')}, main=main)
        check('empty dlc dir warns, offers no packs', w4 and 'offers no packs' in w4, w4)
        # an unnumbered folder is said to be unknown
        os.makedirs(os.path.join(main, 'x', 'game_data', 'dlc', 'Mystery'))
        w5 = warn(0x3C, on, main=os.path.join(main, 'x'))
        check('unnumbered folder named', w5 and 'no pack number' in w5 and 'Mystery' in w5, w5)
        # the route half: a route that includes the boot table says the boot answers it; one that does not says it waits
        nav = os.path.join(main, 'tools', 'input_scripts', 'nav')
        os.makedirs(nav)
        open(os.path.join(nav, 'boot_boxes.txt'), 'w').write('answer_box 50235 A missing DLC\n')
        open(os.path.join(nav, 'boot_to_menu.txt'), 'w').write('include boot_boxes\nwait_file X\n')
        r1 = os.path.join(main, 'tools', 'input_scripts', 'a.txt')
        r2 = os.path.join(main, 'tools', 'input_scripts', 'b.txt')
        open(r1, 'w').write('include boot_to_menu\n')
        open(r2, 'w').write('wait_frames 5\n')
        check('route a answers', route_answers_box(r1, main))
        check('route b does not', not route_answers_box(r2, main))
        wa, wb = warn(0x3C, {}, route=r1, root=main, main=main), warn(0x3C, {}, route=r2, root=main, main=main)
        check('warning of a says answered', wa and 'boot answers it' in wa, wa)
        check('warning of b says waits', wb and 'waits at the box' in wb, wb)
        # the real mirrors, when present (the main checkout's out\bench): the tester's save needs 2-5, the frozen one nothing
        for nm, want in (('userdata_tester_roh', 0x3C), ('userdata_frozen', 0)):
            p = os.path.join(_S.MAIN, 'out', 'bench', nm)
            if os.path.isdir(p):
                try:
                    got = _S.Save(p).dlc_mask()['mask']
                except SystemExit as e:
                    got = f'unreadable ({e.code})'
                check(f'mirror {nm} mask', got == want, hex(got) if isinstance(got, int) else got)
        # route_lint wiring: lint_route warns on the planted save, never on a lint without a save
        import route_lint
        open(os.path.join(td, 'r.txt'), 'w').write('# intent: owner on\n# harness: flags --wwe2k14_rdr_owner=on\nwait_frames 5\n')
        errs, warns, _f, _h = route_lint.lint_route(os.path.join(td, 'r.txt'), route_lint.ROOT, save={'dlc': 0x3C, 'blood': 0, 'caption': 0, 'unlock': 0, 'unlock_total': 193, 'hash': '0'})
        check('lint_route warns with a save', any('box 50235' in x for x in warns), warns)
        errs, warns, _f, _h = route_lint.lint_route(os.path.join(td, 'r.txt'), route_lint.ROOT)
        check('lint_route silent without a save', not any('box 50235' in x for x in warns), warns)
        errs, warns, _f, _h = route_lint.lint_route(os.path.join(td, 'r.txt'), route_lint.ROOT, save={'dlc': 0, 'blood': 0, 'caption': 0, 'unlock': 0, 'unlock_total': 193, 'hash': '0'})
        check('lint_route silent on a mask-0 save', not any('box 50235' in x for x in warns), warns)
    for f in fails:
        print('FAIL ' + f)
    print('dlc_precondition selftest: ' + ('FAIL (%d)' % len(fails) if fails else 'all pass'))
    return not fails


def main():
    a = sys.argv[1:]
    if '--selftest' in a:
        sys.exit(0 if _selftest() else 1)

    def opt(n):
        return a[a.index(n) + 1] if n in a else None
    data = opt('--data')
    if not data:
        print(__doc__)
        sys.exit(2)
    sv = _S.Save(data)
    flags = {}
    for m in re.finditer(r'(?<![\w-])--([A-Za-z][\w.]*)(?:=(\S*))?', opt('--flags') or ''):
        flags[m.group(1)] = m.group(2) if m.group(2) is not None else 'true'
    w = warn(sv.dlc_mask()['mask'], flags, route=opt('--route'), root=os.path.normpath(os.path.join(HERE, '..', '..')))
    print(w or 'dlc precondition: ok')


if __name__ == '__main__':
    main()
