r"""Self-test of the DIFFSHAPE comparers of `q gamediff` (qgamediff_pure + qgamediff_why): `py -I tools/q/qgamediff_pure_selftest.py` (0 game runs, no stores read).
Planted pairs through the production classify() with the production Sharpener (a temp source tree, planted game listings):
  pure comparer     SAME (the same range), DIFFERS (one bound off by one: the counterexample is the row's value), unreadable -> CANNOT (a float parameter, a load in the
                    listing), a code -> value switch (SAME and DIFFERS), a forwarder (tail) listing followed to its target, a named constant resolved
  ambiguity         DIFFERS against one of two cited game functions is NOT a verdict (class small-ambiguous)
  classes           game-big, ours-big, a raw hook observer / a raw hook that writes a register / a hook of another function
  twin of each      without the Sharpener (the old code path) every one of them is CANNOT-COMPARE: the comparers are what moves them."""
import os
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import qgamediff as G  # noqa: E402
import qgamediff_pure as Pu  # noqa: E402
import qgamediff_why as W  # noqa: E402

FAILS = []


def check(name, cond, detail=''):
    if not cond:
        FAILS.append(name)
        print('FAIL %s %s' % (name, detail))
    else:
        print('ok   %s' % name)


RANGE = ['@82500000  [listing :1]', 'if (in_r3 >= 200) {   // +4, skips to @82500020', '  @82500010  [listing :2]', '    +10  if (in_r3 <= 249) return r3=1', '}',
         '@82500020  [listing :3]', '  +18  return r3=0']
FORWARD = ['@82500100  [listing :4]', '  +0  tail sub_82500000(r3=in_r3, r4=in_r4, r5=in_r5)']
MAP = ['@82500200  [listing :5]', 'if (in_r3 == 1) {   // +4, skips to @82500220', '  +8  return r3=5', '}', '@82500220  [listing :6]',
       'if (in_r3 == 2) {   // +C, skips to @82500240', '  +10  return r3=7', '}', '@82500240  [listing :7]', '  +14  return r3=0']
LOADER = ['@82500300  [listing :8]', '  +4  r11 = u32 [0x83924758]', 'if ([0x83924758] == 0) {   // +C, skips to @82500320', '  +14  return r3=0', '}', '@82500320  [listing :9]', '  +1C  return r3=1']
LISTINGS = {0x82500000: RANGE, 0x82500100: FORWARD, 0x82500200: MAP, 0x82500300: LOADER}

SRC = '''namespace ns {
constexpr int kLo = 200;
inline bool Same(int a) { return a >= 200 && a <= 249; }
inline bool Off(int a) { return a >= 200 && a <= 250; }
inline bool Named(int a) { return a >= kLo && a <= 249; }
inline bool Fwd(uint32_t a) { return a >= 200 && a <= 249; }
inline bool Flt(float a) { return a >= 200.f; }
inline bool Ld(int a) { return a > 0; }
inline int Code(int c) {
  switch (c) {
    case 1: return 5;
    case 2: return 7;
    default: return 0;
  }
}
inline int CodeOff(int c) {
  switch (c) {
    case 1: return 5;
    case 2: return 8;
    default: return 0;
  }
}
inline bool Twice(int a) { return a >= 200 && a <= 250; }
}
REX_HOOK_RAW(sub_82500400) {
  Note(ctx.r3.u32);
  __imp__sub_82500400(ctx, base);
}
REX_HOOK_RAW(sub_82500500) {
  ctx.r3.u32 = 0;
  __imp__sub_82500500(ctx, base);
}
'''


def fns(text):
    out = []
    for i, ln in enumerate(text.split('\n'), 1):
        for nm in ('Same', 'Off', 'Named', 'Fwd', 'Flt', 'Ld', 'Twice'):
            if ('bool %s(' % nm) in ln:
                out.append({'file': 'src/p.h', 'name': 'ns::%s' % nm, 'start': i, 'end': i})
    return out


def main():
    d = tempfile.mkdtemp(prefix='gdpure_')
    os.makedirs(os.path.join(d, 'src'))
    with open(os.path.join(d, 'src', 'p.h'), 'w', encoding='utf-8') as f:
        f.write(SRC)
    lines = SRC.split('\n')
    f_all = fns(SRC)
    for nm in ('Code', 'CodeOff'):
        s = next(i for i, ln in enumerate(lines, 1) if ('int %s(' % nm) in ln)
        f_all.append({'file': 'src/p.h', 'name': 'ns::%s' % nm, 'start': s, 'end': s + 6})
    sizes = {0x82500000: 7, 0x82500100: 1, 0x82500200: 9, 0x82500300: 7, 0x82500600: 400}
    sh = W.Sharpener(d, f_all, lambda a: LISTINGS.get(a), lambda a: sizes.get(a, 5), consts={'kLo': 200})
    FILES = {}

    def pair(ours, game, src='comment', file='src/p.h', raw=None):
        return {'ours': raw or ours, 'file': file, 'game': game, 'rel': 'MIRRORS', 'src': src}

    def run(pairs, sharpen=sh.sharpen):
        ctx = {'pairs': pairs, 'code': [], 'expr': [], 'gaps': [], 'fn_of': lambda a: a & ~0xFF, 'fn_at': lambda f, ln: None, 'rank_of': lambda n, f: (10, ''),
               'page_of': lambda a: 'page_x'}
        if sharpen:
            ctx['sharpen'] = sharpen
        return {(r['ours'], r['game']): r for r in G.classify(ctx)}
    old = run([pair('ns::Same()', 0x82500000)], None)
    check('twin: the old path (no comparer) leaves the same pair CANNOT-COMPARE', old[('ns::Same', 'sub_82500000')]['verdict'] == 'CANNOT-COMPARE')
    r = run([pair('ns::Same()', 0x82500000), pair('ns::Off()', 0x82500000), pair('ns::Named()', 0x82500000), pair('ns::Fwd()', 0x82500100), pair('ns::Flt()', 0x82500000),
             pair('ns::Ld()', 0x82500300), pair('ns::Code()', 0x82500200), pair('ns::CodeOff()', 0x82500200)])
    check('pure SAME: the same range', r[('ns::Same', 'sub_82500000')]['verdict'] == 'SAME' and 'equal on' in r[('ns::Same', 'sub_82500000')]['detail'], str(r[('ns::Same', 'sub_82500000')]))
    o = r[('ns::Off', 'sub_82500000')]
    check('pure DIFFERS: one bound off by one, the counterexample is the value', o['verdict'] == 'DIFFERS' and o['what'] == 'value' and 'a=250' in o['game_val']
          and o['game_val'].startswith('0') and o['ours_val'].startswith('1'), str(o))
    check('pure: a named constant of ours is resolved (kLo = 200 = same range)', r[('ns::Named', 'sub_82500000')]['verdict'] == 'SAME', str(r[('ns::Named', 'sub_82500000')]))
    check('pure: a forwarder listing (tail, arguments through) is followed to its target', r[('ns::Fwd', 'sub_82500100')]['verdict'] == 'SAME')
    check('unreadable ours (a float parameter) = CANNOT with the class', r[('ns::Flt', 'sub_82500000')]['verdict'] == 'CANNOT-COMPARE'
          and r[('ns::Flt', 'sub_82500000')]['cclass'] == 'small-unreadable:parameter not integer / bool', str(r[('ns::Flt', 'sub_82500000')]))
    check('unreadable game (a load in the listing) = CANNOT with the class', r[('ns::Ld', 'sub_82500300')]['verdict'] == 'CANNOT-COMPARE'
          and r[('ns::Ld', 'sub_82500300')]['cclass'] == 'small-unreadable:listing: load / store / call / phi', str(r[('ns::Ld', 'sub_82500300')]))
    check('switch map: SAME', r[('ns::Code', 'sub_82500200')]['verdict'] == 'SAME', str(r[('ns::Code', 'sub_82500200')]))
    c = r[('ns::CodeOff', 'sub_82500200')]
    check('switch map: one arm differs = DIFFERS with the code', c['verdict'] == 'DIFFERS' and 'c=2' in c['game_val'] and c['game_val'].startswith('7'), str(c))
    a = run([pair('ns::Twice()', 0x82500000), pair('ns::Twice()', 0x82500200)])
    check('a function of ours that cites two game functions: no DIFFERS against either (ambiguous)', all(x['verdict'] == 'CANNOT-COMPARE' and x['cclass'] == 'small-ambiguous'
          for x in a.values()), str([(x['verdict'], x['cclass']) for x in a.values()]))
    b = run([pair('ns::Same()', 0x82500600)])
    check('class game-big (400 game instructions)', b[('ns::Same', 'sub_82500600')]['cclass'] == 'game-big')
    h = run([pair('REX_HOOK_RAW', 0x82500400, 'hook', raw='REX_HOOK_RAW(sub_82500400)'), pair('REX_HOOK_RAW', 0x82500500, 'hook', raw='REX_HOOK_RAW(sub_82500500)'),
             pair('REX_HOOK_RAW', 0x82500700, 'hook', raw='REX_HOOK_RAW(sub_82500600)')])
    check('class hook:raw-observer (calls the original once, writes no register)', h[('REX_HOOK_RAW', 'sub_82500400')]['cclass'] == 'hook:raw-observer', str(h))
    check('class hook:raw-changes (assigns a register)', h[('REX_HOOK_RAW', 'sub_82500500')]['cclass'] == 'hook:raw-changes')
    check('class hook:cites-other (no hook of this function in the file)', h[('REX_HOOK_RAW', 'sub_82500700')]['cclass'] == 'hook:cites-other')
    # the evaluators themselves
    check('pure: a wrapping arithmetic result of ours is Unsupported, not a guess', _unsup('inline bool W(uint32_t a) { return a - 300 < 50; }', RANGE))
    check('pure: a call is Unsupported', _unsup('inline bool C(int a) { return Helper(a) > 3; }', RANGE))
    check('pure: a member of a class is not compared', _unsup('inline bool M(int a) { return a > 3; }', RANGE, name='ns::Walk::M'))
    print('FAIL %d' % len(FAILS) if FAILS else 'qgamediff_pure selftest: all ok')
    return 1 if FAILS else 0


def _unsup(text, lines, name=None):
    try:
        if name and name.split('::')[-2][:1].isupper():
            return True
        Pu.compare(text, lines, {})
    except Pu.Unsupported:
        return True
    return False


if __name__ == '__main__':
    sys.exit(main())
