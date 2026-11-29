"""qfeedconst selftest (S111 CONSTNS): two constants of one bare name in two namespaces (the `kMgrGlobal` twin: weapon rows 0x837635B4 vs the
crowd manager 0x836F4DC0) resolve by their scope, never by first-file-wins; a conflicting bare name used outside both is unresolved."""
import os
import sys
import tempfile

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import qfeed          # noqa: E402
import qfeedconst     # noqa: E402
import qfeedkey       # noqa: E402

FAILS = []


def check(name, ok, detail=''):
    print('%s  %s%s' % ('ok  ' if ok else 'FAIL', name, '' if ok else '  [' + str(detail) + ']'))
    if not ok:
        FAILS.append(name)


WEAPONS = 'namespace weapons {\nconstexpr uint32_t kMgrGlobal = 0x837635B4;\nconstexpr uint32_t kSame = 0x83000010;\n}\n'
CROWD = ('namespace crowd {\nnamespace mgr {\nconstexpr uint32_t kMgrGlobal = 0x836F4DC0;\nconstexpr uint32_t kSame = 0x83000010;\n'
         'constexpr uint32_t kDerived = kMgrGlobal + 8;\n}\n}\n')
USE_IN = ('namespace crowd {\nnamespace mgr {\nvoid f() {\n  auto m = mem.u32(kMgrGlobal);\n}\n}\n}\n')
USE_OUT = ('namespace other {\nvoid g() {\n  namespace cm = crowd::mgr;\n  auto e = mem.u32(cm::kMgrGlobal);\n'
           '  auto a = mem.u32(kMgrGlobal);\n  auto b = mem.u32(mgr::kMgrGlobal);\n'
           '  auto c = mem.u32(kSame);\n  auto d = mem.u32(weapons::kMgrGlobal);\n}\n}\n')


def src(path, text):
    with open(path, 'w', encoding='utf-8', newline='\n') as fh:
        fh.write(text)
    return path


def source_of(consts, path, line_needle):
    with open(path, encoding='utf-8') as fh:
        orig = fh.read().splitlines()
    code = qfeed.strip_code(orig)
    j = next(i for i, ln in enumerate(code) if line_needle in ln)
    rel = os.path.relpath(path, qfeed.ROOT).replace('\\', '/')
    expr = code[j][code[j].index('u32(') + 4:].rsplit(')', 1)[0]
    return qfeedkey.load_source(expr, qfeedconst.ByLine(consts, rel, code), expr, j)


def main():
    with tempfile.TemporaryDirectory() as d:
        files = [src(os.path.join(d, 'weapon_rows.h'), WEAPONS), src(os.path.join(d, 'crowd_mgr_reader.h'), CROWD)]
        use_in, use_out = src(os.path.join(d, 'in.cpp'), USE_IN), src(os.path.join(d, 'out.cpp'), USE_OUT)
        consts = qfeed.load_consts(files + [use_in, use_out])
        check('qualified: mgr::kMgrGlobal is the crowd manager', source_of(consts, use_out, 'mgr::kMgrGlobal')[:2] == ('global', 0x836F4DC0),
              source_of(consts, use_out, 'mgr::kMgrGlobal'))
        check('qualified: weapons::kMgrGlobal is the weapon rows word', source_of(consts, use_out, 'weapons::kMgrGlobal')[:2] == ('global', 0x837635B4),
              source_of(consts, use_out, 'weapons::kMgrGlobal'))
        check('unqualified inside namespace crowd::mgr is the crowd manager', source_of(consts, use_in, 'kMgrGlobal')[:2] == ('global', 0x836F4DC0),
              source_of(consts, use_in, 'kMgrGlobal'))
        check('a conflicting bare name used outside both namespaces is unresolved', source_of(consts, use_out, '(kMgrGlobal)')[0] != 'global',
              source_of(consts, use_out, '(kMgrGlobal)'))
        check('a namespace alias (namespace cm = crowd::mgr) is followed', source_of(consts, use_out, 'cm::kMgrGlobal')[:2] == ('global', 0x836F4DC0),
              source_of(consts, use_out, 'cm::kMgrGlobal'))
        check('the conflicting bare name is not in the table', 'kMgrGlobal' not in consts and 'kMgrGlobal' in getattr(consts, 'dropped', []), consts.get('kMgrGlobal'))
        check('a bare name every definition agrees on stays usable', consts.get('kSame') == 0x83000010 and source_of(consts, use_out, 'kSame')[:2] == ('global', 0x83000010),
              source_of(consts, use_out, 'kSame'))
        check('a constant built from a same-scope constant is its qualified value', consts.get('crowd::mgr::kDerived') == 0x836F4DC8,
              consts.get('crowd::mgr::kDerived'))
    print('FAILED: %s' % ', '.join(FAILS) if FAILS else 'all ok')
    return 1 if FAILS else 0


if __name__ == '__main__':
    sys.exit(main())
