"""S114 ROWNAMES: every mouse rule row names its fields, so a struct field inserted mid-struct can never shift a row (S114: one did, silently).

  py -I tools\\lint\\mouse_rows_named_lint.py [--selftest]

Fails on any positional `Rule` row (src\\mouse_rules\\*.inc) and any positional `Cells{...}` / `Value{...}` / `Strip{...}` /
`Adapter{...}` / `Axis{...}` aggregate in src\\mouse_mixin_page_rules.h or src\\mouse_rules\\*.h (the *_sdk.h hook code and *_hooks.inc rows
are not rule rows). The parser is tools\\menus\\rows_by_name.py's (the field order read from the structs); the same tool rewrites a
positional row: `py -I tools\\menus\\rows_by_name.py`. Planted twins: a positional row, a positional Cells and a positional Adapter must
each be found, and a designated one must not.
"""
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, '..', 'menus'))
import rows_by_name as rb  # noqa: E402

ROW = '{"p", Hook::MixinFill, 0x821B5078, 28, kMixinRow, kNoAxis, 0, true, Cells{48, 1064, 1}, "n"},\n'
NAMED = '{.name = "p", .hook = Hook::MixinFill, .cells = Cells{.layout_off = 48, .first = 1064}},\n'
DECL = 'inline constexpr Adapter kPlant{nullptr, nullptr, &Shown};\n'


def twins(structs):
    out = []

    def count(text, kind):
        found = []
        rb.convert_text(text, kind, structs, 'twin', rb.Stats(), found)
        return len(found)

    if count(ROW, 'inc') < 1:
        out.append('twin: a positional Rule row gave no finding')
    if count(NAMED, 'inc'):
        out.append('twin: a designated Rule row was flagged')
    if count('{.name = "p", .cells = Cells{48, 1064, 1}},\n', 'inc') < 1:
        out.append('twin: a positional Cells inside a designated row gave no finding')
    if count(DECL, 'h') < 1:
        out.append('twin: a positional Adapter declaration gave no finding')
    if count('inline constexpr Adapter kPlant{.shown = &Shown};\nconstexpr Axis kA{.cur = 1};\n', 'h'):
        out.append('twin: a designated declaration was flagged')
    return out


def main():
    structs = rb.load_structs()
    bad = twins(structs)
    files = rb.rule_files()
    if not any(p.suffix == '.inc' for p, _ in files) or not any(p.suffix == '.h' for p, _ in files):
        bad.append('no rule file was read (src\\mouse_rules is outside the scan)')
    if '--selftest' not in sys.argv:
        bad += ['positional, name its fields (py -I tools\\menus\\rows_by_name.py): ' + f for f in rb.find_positional(files)]
    if bad:
        print('mouse_rows_named_lint: FAIL')
        for b in bad:
            print('  ' + b)
        return 1
    print('mouse_rows_named_lint: PASS (%d rule files, every Rule / Cells / Value / Strip / Adapter / Axis aggregate names its fields; 5 planted twins fire)'
          % len(files))
    return 0


if __name__ == '__main__':
    sys.exit(main())
