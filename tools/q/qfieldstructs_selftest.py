r"""Self-test of the use evidence of the struct table (S111 STRUCTWIDE2; qfielduse.py, qfieldstructs.build E5). 0 game runs.
PLANTED TWINS (a header with two guest globals in one scope, so the sole-global rule cannot answer):
  * a function that dereferences one global into a local and reads the group's constants off it: resolved to that global;
  * the same via a parameter every caller feeds one global, and via a getter function that returns the loaded global;
  * uses of one group on two different globals (and a parameter whose callers pass different ones): listed unresolved ("uses disagree"), not joined;
  * a use on a base that is a field of another struct (`Read32(p + kField)`): not a g: root, the group stays unresolved;
  * a bare global (`kG + kOff`, the global's own address): not a struct pointer, unresolved."""
import os
import shutil
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import qfieldstructs as SS   # noqa: E402

FAILS = []


def check(name, cond, detail=''):
    if not cond:
        FAILS.append(name)
        print('FAIL %s %s' % (name, str(detail)[:700]))
    else:
        print('ok   %s' % name)


HDR = '''#pragma once
namespace pu {
inline constexpr unsigned kGlobA = 0x83000010u, kGlobB = 0x83000020u;
enum Local : unsigned { kLocA = 0, kLocB = 8, kLocC = 16, kLocD = 64 };
enum ViaParam : unsigned { kParA = 0, kParB = 8, kParC = 16, kParD = 64 };
enum ViaGetter : unsigned { kGetA = 0, kGetB = 8, kGetC = 16, kGetD = 64 };
enum Split : unsigned { kSplA = 0, kSplB = 8, kSplC = 16, kSplD = 64 };
enum Callers : unsigned { kCalA = 0, kCalB = 8, kCalC = 16, kCalD = 64 };
enum Field : unsigned { kFldA = 0, kFldB = 8, kFldC = 16, kFldD = 64 };
enum Bare : unsigned { kBarA = 0, kBarB = 8, kBarC = 16, kBarD = 64 };
}
'''
CPP = '''#include "pu.h"
namespace pu {
int UseLocal() { const unsigned b = Read32(kGlobA); return Read32(b + kLocA) + Read32(b + kLocB) + Read32(b + kLocC); }
int ParamRead(unsigned sm) { return Read32(sm + kParA) + Read32(sm + kParB) + Read32(sm + kParC); }
int ParamCall1() { return ParamRead(Read32(kGlobB)); }
int ParamCall2() { const unsigned x = Read32(kGlobB); return ParamRead(x); }
unsigned Mgr() { return Read32(kGlobA); }
int UseGetter() { const unsigned m = Mgr(); return Read32(m + kGetA) + Read32(m + kGetB) + Read32(m + kGetC); }
int SplitOne() { const unsigned b = Read32(kGlobA); return Read32(b + kSplA) + Read32(b + kSplB); }
int SplitTwo() { const unsigned b = Read32(kGlobB); return Read32(b + kSplC) + Read32(b + kSplD); }
int CallersRead(unsigned sm) { return Read32(sm + kCalA) + Read32(sm + kCalB) + Read32(sm + kCalC); }
int CallersOne() { return CallersRead(Read32(kGlobA)); }
int CallersTwo() { return CallersRead(Read32(kGlobB)); }
int UseField(unsigned p) { const unsigned q = Read32(p + 4); return Read32(q + kFldA) + Read32(q + kFldB) + Read32(q + kFldC); }
int UseBare() { return Read32(kGlobA + kBarA) + Read32(kGlobA + kBarB) + Read32(kGlobA + kBarC); }
}
'''


def main():
    d = tempfile.mkdtemp(prefix='fsplant')
    try:
        os.makedirs(os.path.join(d, 'src'))
        for n, t in (('pu.h', HDR), ('pu.cpp', CPP)):
            with open(os.path.join(d, 'src', n), 'w', encoding='utf-8', newline='\n') as f:
                f.write(t)
        fns = []
        for i, ln in enumerate(CPP.split('\n'), 1):
            if ln.startswith(('int ', 'unsigned ')) and '(' in ln:
                fns.append(('src/pu.cpp', 'pu::' + ln.split('(')[0].split()[-1], i, i))
        game = {'g:83000010': {0, 8, 16, 64}, 'g:83000020': {0, 8, 16, 64}}
        rows, unres, _info = SS.build(d, os.path.join(d, 'no_feed.tsv'), game, fns)
        root_of = {}
        for r in rows:
            root_of.setdefault(r['group'], set()).add(r['root'])
        why = {u['group']: u['reason'] for u in unres}
        check('uses: a local loaded from one global resolves the group to that global', root_of.get('Local') == {'g:83000010'}, (root_of, why))
        check('uses: a parameter every caller feeds the same global resolves to it (direct and through a local)', root_of.get('ViaParam') == {'g:83000020'}, (root_of, why))
        check('uses: a getter that returns the loaded global resolves its callers', root_of.get('ViaGetter') == {'g:83000010'}, (root_of, why))
        check('uses: one group used on two globals is listed unresolved ("uses disagree"), not joined', 'Split' not in root_of and 'uses disagree' in why.get('Split', ''), (root_of, why))
        check('uses: a parameter whose callers pass two globals is listed unresolved', 'Callers' not in root_of and 'uses disagree' in why.get('Callers', ''), (root_of, why))
        check('uses: a base loaded out of another struct (not a g: root) stays unresolved', 'Field' not in root_of and 'Field' in why, (root_of, why))
        check('uses: a bare global (its own address) is not a struct: unresolved', 'Bare' not in root_of and 'Bare' in why, (root_of, why))
        check('uses: the evidence column says so', {r['evidence'].split()[0] for r in rows if r['group'] == 'Local'} == {'uses'}, rows[:2])
    finally:
        shutil.rmtree(d, ignore_errors=True)
    print('FAIL %d' % len(FAILS) if FAILS else 'qfieldstructs selftest: all ok')
    return 1 if FAILS else 0


if __name__ == '__main__':
    sys.exit(main())
