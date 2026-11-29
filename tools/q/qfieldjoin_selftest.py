r"""Self-test of the field join (S111 FIELDJOIN; qfieldjoin.py, q ours for kind `fields`, q gamediff class UNREAD, q brief section `gamediff`). 0 game runs.
PLANTED TWINS: a game unit reading fields {a, b, c} of one struct root; our function reading {a, b} (linked, c is UNREAD), reading {a, b, c} (linked, no UNREAD),
reading only {a} (not linked), reading {a, b} of ANOTHER root (not linked); a function that touches 2 of 40 fields of a busy struct (not linked: the half rule).
Then the same through the real consumers: qoursfor.collect (kind fields), qgamediff.classify (UNREAD rows and lead lines), qbrief_gamediff.select / qbrief.plan.
REAL (skipped without the local stores): post_from_record::Build is linked to the unit holding sub_82C1D280 and S+200 is UNREAD."""
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import qbrief          # noqa: E402
import qbrief_gamediff as BG   # noqa: E402
import qfieldjoin as J   # noqa: E402
import qgamediff as G    # noqa: E402
import qoursfor          # noqa: E402

FAILS = []


def check(name, cond, detail=''):
    if not cond:
        FAILS.append(name)
        print('FAIL %s %s' % (name, str(detail)[:600]))
    else:
        print('ok   %s' % name)


R = 'g:83000000'
U1, U2 = 0x82100000, 0x82100100
game = {U1: {R: {10, 20}}, U2: {R: {30}, 'g:83000004': set(range(0, 160, 4))}}
ours = {('src/p.cpp', 'ns::AB'): {R: {10, 20}},
        ('src/p.cpp', 'ns::ABC'): {R: {10, 20, 30}},
        ('src/p.cpp', 'ns::OnlyA'): {R: {10}},
        ('src/p.cpp', 'ns::OtherRoot'): {'g:83000008': {10, 20}},
        ('src/p.cpp', 'ns::Busy'): {'g:83000004': {0, 4}}}
game[U2][R] = {10, 20, 30}
J_ = J.Join(game, ours, {(R, 30): {U2}, (R, 10): {U1, U2}, (R, 20): {U1, U2}}, {U1: 1, U2: 2})


def names(links):
    return sorted(l['func'] for l in links)


def main():
    two = J_.links([U2])
    check('twin: {a,b} of {a,b,c} and {a,b,c} are linked; one shared field, another root and 2 of 40 are not', names(two) == ['ns::ABC', 'ns::AB'][::-1] or names(two) == ['ns::AB', 'ns::ABC'], names(two))
    check('twin: a unit reading only {a,b} links ns::AB and ns::ABC (2 shared), not ns::OnlyA', names(J_.links([U1])) == ['ns::AB', 'ns::ABC'], names(J_.links([U1])))
    un = J_.unread('src/p.cpp', 'ns::AB', [U2])
    check('UNREAD: ours {a,b} vs game {a,b,c} lists c with its reader', [(u['off'], u['readers']) for u in un] == [(30, [U2])], un)
    check('UNREAD twin: ours {a,b,c} has no UNREAD', J_.unread('src/p.cpp', 'ns::ABC', [U2]) == [])
    check('UNREAD twin: a function that is not linked has no UNREAD', J_.unread('src/p.cpp', 'ns::OnlyA', [U2]) == [])
    check('const_reads: kName, kName + N, kName + 4 * i, all_finite(kName, n); comments are not read', J.const_reads(
        'Float(r, kA); Word(r, kB + 8); Float(r, kC + 4 * i); all_finite(kD, 2); // kE', {'kA': 0, 'kB': 100, 'kC': 200, 'kD': 300, 'kE': 400}) ==
        {0, 108, 200, 204, 208, 212, 300, 304})
    check('parse_enum reads the named block only', J.parse_enum('constexpr int kX = 1; enum Off : unsigned { kA = 0, kB = 0x10,  // c\n kC = 8 };', 'Off') == {'kA': 0, 'kB': 16, 'kC': 8})
    # q ours for: kind fields
    sites = qoursfor.fields_sites([U2], J_)
    check('qoursfor.fields_sites: [L] sites, one per linked function, nothing for the others', sorted(s['func'] for s in sites) == ['ns::AB', 'ns::ABC']
          and all(s['kind'] == 'fields' and '[L]' in s['note'] for s in sites), sites)
    check('qoursfor: kind fields exists and is the weakest', 'fields' in qoursfor.KINDS and qoursfor.KINDS[-1] == 'fields')
    tg = {'label': 'planted', 'uid': None, 'members': [U2], 'lo': U2, 'hi': U2}
    got = qoursfor.collect('.', tg, lambda a: a, lambda: {}, lambda r, m: [], ('fields',), fields_fn=lambda members: qoursfor.fields_sites(members, J_))
    check('qoursfor.collect: fields_fn feeds the kind', len(got) == 2 and got[0]['kind'] == 'fields', got)
    # q gamediff: UNREAD
    ctx = dict(pairs=[], code=[], expr=[], gaps=[], fn_of=lambda a: a, fn_at=lambda f, ln: None, rank_of=lambda n, f: (1, 'Post') if n == 'ns::AB' else (10, ''),
               page_of=lambda a: 'post_x',
               unread=[{'ours': 'ns::AB', 'file': 'src/p.cpp', 'game': U2, 'unit': 2, 'root': R, 'shared': 2, 'n_unit': 3,
                        'fields': [{'off': 30, 'readers': [U2]}], 'gname': 'planted_star_pass'}])
    rows = G.classify(ctx)
    ur = [r for r in rows if r['verdict'] == 'UNREAD']
    check('gamediff: an UNREAD row for the pair, with rank, page and the field', len(ur) == 1 and ur[0]['rank'] == 1 and ur[0]['page'] == 'post_x' and ur[0]['n_lead'] == 1, ur)
    ls = G.lead_lines(rows)
    check('gamediff: the lead line is `Lead (not probed): UNREAD ...` and names the field, the reader and the function of ours', len(ls) == 1 and ls[0].startswith('Lead (not probed): UNREAD')
          and '+30' in ls[0] and 'ns::AB' in ls[0] and 'sub_82100100' in ls[0], ls)
    check('gamediff: UNREAD is a class', 'UNREAD' in G.CLASSES)
    # q brief section
    check('brief helper: the row whose words / unit match comes out, the others do not', BG.select(rows_for(ls), ['star', 'glare'], [], 5) != [] and BG.select(rows_for(ls), ['crowd'], [], 5) == [])
    two = G.lead_lines(G.classify(dict(ctx, unread=[dict(ctx['unread'][0], fields=[{'off': 8, 'readers': [U2]}, {'off': 30, 'readers': [U1]}])])))
    gr = BG.group(two)
    check('brief helper: the field leads of one pair are one line naming every field', len(two) == 2 and len(gr) == 1 and '+8 (read by' in gr[0] and '+30 (read by' in gr[0], gr)
    planted_table()
    real()
    print('FAIL %d' % len(FAILS) if FAILS else 'qfieldjoin selftest: all ok')
    return 1 if FAILS else 0


PLANT_H = '''#pragma once
namespace plant {
inline constexpr unsigned kGuestPointer = 0x83123450u;
enum Off : unsigned { kAlpha = 0, kBeta = 8, kGamma = 16, kDelta = 40, kEps = 64 };
}
'''
PLANT_TWO = '''#pragma once
namespace plant2 {
inline constexpr unsigned kGlobalOne = 0x83000010u, kGlobalTwo = 0x83000020u;
enum Two : unsigned { kTwoA = 0, kTwoB = 8, kTwoC = 16, kTwoD = 64 };
}
'''
PLANT_NOGAME = '''#pragma once
namespace plant3 {
inline constexpr unsigned kNoGamePtr = 0x83999990u;
enum Three : unsigned { kThrA = 0, kThrB = 8, kThrC = 16, kThrD = 64 };
}
'''
PLANT_CPP = '''#include "pl.h"
#include "pl2.h"
#include "pl3.h"
int Reader(const unsigned* r) {
  return r[plant::kAlpha / 4] + r[plant::kBeta / 4] + r[plant::kGamma / 4];
}
int Unresolved(const unsigned* r) {
  return r[plant2::kTwoA / 4] + r[plant2::kTwoB / 4] + r[plant2::kTwoC / 4];
}
int NoGame(const unsigned* r) {
  return r[plant3::kThrA / 4] + r[plant3::kThrB / 4] + r[plant3::kThrC / 4];
}
'''


def planted_table():
    """STRUCTWIDE twin: a planted header with an offset enum on a base that resolves to a g: root (sole global in scope), read by a planted function: its fields join;
    an enum whose scope holds two globals is listed unresolved (not joined); a resolved root the game never reads is listed (not joined)"""
    import qfieldstructs as SS
    import shutil
    import tempfile
    d = tempfile.mkdtemp(prefix='fjplant')
    try:
        os.makedirs(os.path.join(d, 'src'))
        for n, t in (('pl.h', PLANT_H), ('pl2.h', PLANT_TWO), ('pl3.h', PLANT_NOGAME), ('pl.cpp', PLANT_CPP)):
            with open(os.path.join(d, 'src', n), 'w', encoding='utf-8', newline='\n') as f:
                f.write(t)
        game_off = {'g:83123450': {0, 8, 16, 40, 64}, 'g:83000010': {0, 8}}
        rows, unres, _info = SS.build(d, os.path.join(d, 'no_feed.tsv'), game_off, None)
        roots = {(r['name'], r['root']) for r in rows}
        check('planted table: the enum on a sole-global base resolves to its g: root with every member',
              {n for n, r in roots if r == 'g:83123450'} == {'kAlpha', 'kBeta', 'kGamma', 'kDelta', 'kEps'}, sorted(roots))
        check('planted table: two globals in scope = listed unresolved, not in the table', any(u['group'] == 'Two' and 'globals in scope' in u['reason'] for u in unres)
              and not any(n.startswith('kTwo') for n, _r in roots), unres)
        check('planted table: a resolved root the game never reads is listed unresolved', any(u['group'] == 'Three' and 'no game reads' in u['reason'] for u in unres)
              and not any(n.startswith('kThr') for n, _r in roots), unres)
        fns = [('src/pl.cpp', 'Reader', 4, 6), ('src/pl.cpp', 'Unresolved', 7, 9), ('src/pl.cpp', 'NoGame', 10, 12)]
        out = J.const_fields(d, fns, rows)
        check('planted table: the function reading the named offsets reads (root, 0 / 8 / 16); the unresolved and the no-game readers read nothing',
              out == {('src/pl.cpp', 'Reader'): {'g:83123450': {0, 8, 16}}}, out)
    finally:
        shutil.rmtree(d, ignore_errors=True)


def rows_for(leads):
    return [{'verdict': 'UNREAD', 'lead': x, 'page': 'post_x', 'ours': 'ns::AB', 'file': 'src/p.cpp', 'game': 'sub_82100000', 'unit': 2, 'rank': 1, 'detail': 'planted_star_pass reads glare',
             'game_val': '', 'ours_val': ''} for x in leads]


def real():
    import qnames
    if not os.path.exists(qnames.INDEX_DB):
        print('skip real: no index')
        return
    try:
        j = J.real_join()
    except Exception as e:     # noqa: BLE001
        print('skip real: %s' % e)
        return
    import qunits
    uid = dict(qunits.open_units().execute('select func, unit_id from units')).get(0x82C1D280)
    ms = j.by_unit.get(uid, [])
    check('real: post_from_record::Build is linked to the unit holding sub_82C1D280', any(l['func'].endswith('post_from_record::Build') for l in j.links(ms)), uid)
    un = j.unread('src/renderer_scene/post_from_record.cpp', 'rdr_scene::post_from_record::Build', ms)
    check('real: S+200 is UNREAD for Build, read by sub_82C1D280', any(u['off'] == 200 and 0x82C1D280 in u['readers'] for u in un), un)
    build_reads = j.ours.get(('src/renderer_scene/post_from_record.cpp', 'rdr_scene::post_from_record::Build'), {})
    check('real: Build reads 56 fields of g:8392DD88, unchanged by the generated table', len(build_reads.get('g:8392DD88', ())) == 56, {r: len(s) for r, s in build_reads.items()})


if __name__ == '__main__':
    sys.exit(main())
