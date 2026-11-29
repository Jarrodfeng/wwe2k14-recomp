r"""q ourfields (S111 POSTLINT): which fields of a builder struct one of OUR functions assigns from live data and which from a literal (or never).

    py tools\q\q.py ourfields STRUCT FUNC [--var NAME] [--consts FILE] [--comb FUNC2] [--only STATUS] [--json]

STRUCT = a struct of ours (`PostParams`); FUNC = the function that builds one (`Build`, `post_from_record::Build`). The builder's variable is found by its declaration `STRUCT name` (or
`STRUCT& name`) in the function (--var names it). Every field of STRUCT then gets one status:
    LIVE        some assignment's value traces to live data (a parameter, a read of a record, a call result): `Float(r, kName)` reads of the settings row are marked S+offset
    LITERAL     every assignment is a fixed number (the builder keeps a constant: a capture's number is the usual suspect)
    UNASSIGNED  no assignment in FUNC: the field keeps what the struct's default (or the caller's earlier fill) gave it
--comb FUNC2: a second function whose `c.NAME` members FUNC's values read (post_settings::CombineFrom). --consts FILE: where `kName = N` offsets are defined (default: FUNC's file).
A text analysis (tools\lint\fieldsrc.py), no compiler: a value reached only through a call it cannot see is LIVE. The post lint (tools\lint\post_regs_lint.py) is the same trace with the
game's register -> S-offset table. 0 game runs."""
import argparse
import json
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
sys.path.insert(0, os.path.join(ROOT, 'tools', 'lint'))
import fieldsrc  # noqa: E402

CODE = ('.h', '.hpp', '.cpp', '.cc', '.inc')


class OurFieldsError(Exception):
    pass


def src_files():
    for base, _d, files in os.walk(os.path.join(ROOT, 'src')):
        for f in files:
            if f.endswith(CODE):
                yield os.path.join(base, f)


def read(p):
    with open(p, encoding='utf-8', errors='replace') as f:
        return f.read()


def find_fn(name):
    """(path, text, def regex) of the first src file that defines function `name` (`Scope::name` narrows)."""
    parts = name.split('::')
    pat = r'(?<![\w])' + re.escape(parts[-1]) + r'\s*\('
    for p in sorted(src_files()):
        t = read(p)
        if parts[-1] in t and all(s in t or s in p for s in parts[:-1]) and fieldsrc.body_of(fieldsrc.clean(t), pat) is not None:
            return p, t, pat
    raise OurFieldsError('no definition of %s under src\\' % name)


def find_structs(name):
    """[(path, field names)] of every `struct NAME { ... }` with fields under src\\ (a name defined twice: the caller picks the one the function fills)."""
    out = []
    for p in sorted(src_files()):
        t = read(p)
        if re.search(r'\bstruct\s+' + re.escape(name) + r'\b[^;]*\{', t):
            fl = fieldsrc.struct_fields(t, name)
            if fl:
                out.append((p, fl))
    if not out:
        raise OurFieldsError('no struct %s with fields under src\\' % name)
    return out


def main(argv):
    ap = argparse.ArgumentParser(prog='q ourfields', description=__doc__.split('\n')[0])
    ap.add_argument('struct')
    ap.add_argument('func')
    ap.add_argument('--var')
    ap.add_argument('--consts')
    ap.add_argument('--comb')
    ap.add_argument('--only', choices=('LIVE', 'LITERAL', 'UNASSIGNED'))
    ap.add_argument('--json', action='store_true')
    a = ap.parse_args(argv)
    structs = find_structs(a.struct)
    fp, ftext, pat = find_fn(a.func)
    head = fieldsrc.clean(ftext)
    ctext = read(os.path.join(ROOT, a.consts)) if a.consts else ftext
    consts = {k: int(v) for k, v in fieldsrc.ENUM_K.findall(fieldsrc.clean(ctext))}
    comb_text = comb_pat = None
    if a.comb:
        _cp, comb_text, comb_pat = find_fn(a.comb)
    # the variable: every `STRUCT name` / `STRUCT& name` of the file; the struct: every definition of that name. The pair with the most assigned fields is the builder.
    vars_ = [a.var] if a.var else sorted(set(re.findall(r'\b' + re.escape(a.struct) + r'\s*&?\s*(\w+)\s*[=;{(,)]', head)))
    if not vars_:
        raise OurFieldsError('no variable of type %s in %s (--var NAME)' % (a.struct, a.func))
    best = None
    for var_ in vars_:
        g = fieldsrc.fields(ftext, pat, var_, comb_text=comb_text, comb_pat=comb_pat, consts=consts) or {}
        for sp_, names_ in structs:
            n = len(set(g) & set(names_))
            if best is None or n > best[0]:
                best = (n, var_, g, sp_, names_)
    _n, var, got, sp, names = best
    rows = []
    for n in names:
        sts = got.get(n)
        if not sts:
            rows.append({'field': n, 'status': 'UNASSIGNED', 'rhs': [], 'offs': []})
        else:
            live = any(s['live'] for s in sts)
            offs = sorted(set().union(*[s['offs'] for s in sts]))
            rows.append({'field': n, 'status': 'LIVE' if live else 'LITERAL', 'rhs': sorted({s['rhs'] for s in sts})[:3], 'offs': offs, 's_backed': any(s['s'] for s in sts)})
    extra = sorted(set(got) - set(names))
    sel = [r for r in rows if not a.only or r['status'] == a.only]
    if a.json:
        print(json.dumps({'struct': a.struct, 'struct_file': os.path.relpath(sp, ROOT), 'func': a.func, 'func_file': os.path.relpath(fp, ROOT), 'var': var, 'rows': sel, 'not_in_struct': extra}, indent=1))
        return 0
    print('%s in %s, built by %s (%s) as `%s`' % (a.struct, os.path.relpath(sp, ROOT), a.func, os.path.relpath(fp, ROOT), var))
    for r in sel:
        print('  %-11s %-22s %s%s' % (r['status'], r['field'], '; '.join(r['rhs'])[:90], ('   [S+%s]' % '/'.join(map(str, r['offs']))) if r['offs'] else ''))
    tot = {k: sum(1 for r in rows if r['status'] == k) for k in ('LIVE', 'LITERAL', 'UNASSIGNED')}
    print('totals: %d fields of %s: LIVE %d, LITERAL %d, UNASSIGNED %d%s%s' % (len(rows), a.struct, tot['LIVE'], tot['LITERAL'], tot['UNASSIGNED'],
                                                                        ('; shown %d (%s)' % (len(sel), a.only)) if a.only else '', ('; assigned but not a field: ' + ', '.join(extra)) if extra else ''))
    return 0


if __name__ == '__main__':
    try:
        sys.exit(main(sys.argv[1:]))
    except OurFieldsError as e:
        print('q ourfields: %s' % e, file=sys.stderr)
        sys.exit(2)
