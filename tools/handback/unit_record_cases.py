r"""S115 FASTTESTS-C: the planted cases of the units row's pass record (tools\handback\unit_record.py), run by `check_units.py --selftest`.

A temp tree with two units that include one header: rec_unit (passes; its build script counts its builds) and brk_unit (its declared run exits 1).
  1. the first check builds and runs both: rec_unit passes and is recorded, brk_unit FAILs; the seconds name rec_unit;
  2. the same check again: rec_unit is answered by its record (not rebuilt: its build count stays 1), brk_unit FAILs again (a failure is never recorded);
  3. the header edited: rec_unit's key moves, it is built and run again;
  4. the full arm: rec_unit built and run although its record matches;
  5. no record is written for brk_unit.
0 game runs; the exes are copies of whoami.exe."""
import os
import tempfile


def run(expect, check, secs_text):
    ok = True

    def want(label, good, extra=''):
        nonlocal ok
        expect(label, good, extra)
        ok &= bool(good)
    sysdir = os.environ.get('SystemRoot', r'C:\Windows') + r'\System32'
    with tempfile.TemporaryDirectory() as d:
        rec = os.path.join(d, 'records')

        def put(rel, text):
            p = os.path.join(d, rel.replace('/', os.sep))
            os.makedirs(os.path.dirname(p), exist_ok=True)
            with open(p, 'w') as f:
                f.write(text)
        put('src/rec.h', '// the header both units include\n')
        for name, decl in (('rec_unit', ''), ('brk_unit', '// check-args: /bogus\n')):
            put('tools/r/%s.cpp' % name, '#include "rec.h"\n' + decl + 'int main() { return 0; }\n')
            put('tools/r/build_%s.ps1' % name, "# planted: %s.exe\n$ErrorActionPreference = \"Stop\"\n$o = Join-Path $PSScriptRoot '..\\..\\out\\tools'\n"
                                               "New-Item -ItemType Directory -Force $o | Out-Null\nCopy-Item '%s\\whoami.exe' (Join-Path $o '%s.exe')\n"
                                               "Add-Content (Join-Path $o '%s.builds') 'x'\n"
                                               "if ($env:CC_PRINT_HEADERS_FILE) { Add-Content $env:CC_PRINT_HEADERS_FILE 'src\\rec.h' }\n"   # the header list clang writes
                                               % (name, sysdir, name, name))

        def builds():
            try:
                with open(os.path.join(d, 'out', 'tools', 'rec_unit.builds')) as f:
                    return len([x for x in f if x.strip()])
            except OSError:
                return 0
        rep = {}
        fails, ran, blocked, _n = check(d, ['src/rec.h'], record=rec, report=rep)
        want('record 1: the first check builds and runs rec_unit (pass) and brk_unit (FAIL)', ran == ['rec_unit'] and any(f.startswith('brk_unit') for f in fails) and builds() == 1,
             str((ran, fails, builds())))
        want('record 1: the seconds name each unit run, build + run', 'rec_unit' in rep.get('secs', {}) and 'brk_unit' in rep['secs'] and 'rec_unit ' in secs_text(rep) and '+' in secs_text(rep),
             secs_text(rep))
        rep = {}
        fails, ran, blocked, _n = check(d, ['src/rec.h'], record=rec, report=rep)
        want('record 2: the same inputs again: rec_unit answered by its record, not rebuilt', rep.get('cached') == ['rec_unit'] and ran == [] and builds() == 1, str((rep, ran, builds())))
        want('record 2: the planted broken unit still FAILs (a failure is never recorded)', any(f.startswith('brk_unit') for f in fails), str(fails))
        put('src/rec.h', '// the header both units include, edited\n')
        rep = {}
        fails, ran, blocked, _n = check(d, ['src/rec.h'], record=rec, report=rep)
        want('record 3: an input edited: rec_unit built and run again', ran == ['rec_unit'] and not rep.get('cached') and builds() == 2, str((rep, ran, builds())))
        rep = {}
        fails, ran, blocked, _n = check(d, [], record=rec, full=True, report=rep)
        want('record 4: the full arm builds and runs rec_unit although its record matches', 'rec_unit' in ran and builds() == 3 and not rep.get('cached'), str((rep, ran, builds())))
        names = os.listdir(rec) if os.path.isdir(rec) else []
        want('record 5: records only for passes (rec_unit), none for brk_unit', any(n.startswith('rec_unit-') for n in names) and not any(n.startswith('brk_unit') for n in names), str(names))
    ok &= run_outside(want, check, sysdir)
    return ok


def run_outside(want, check, sysdir):
    r"""S115 FASTTESTS-C review: what a unit reads OUTSIDE its quoted-include closure must not let a stale record answer.
      6. a header the compiler reaches through an angle include in a -I folder (tools\menus\mouse_layout_unit\stubs' <rex/...> for the mouse units): the
         planted build writes it to CC_PRINT_HEADERS_FILE, as clang does; that header edited -> the unit is built and run again;
      7. a unit whose build writes no header list (the row cannot tell what it read) is never answered from a record;
      8. a check-cmd unit (its driver script, and what the driver runs: circles / plane run fview over the whole renderer) is never answered from a record:
         its driver broken after a pass -> FAIL;
      9. a unit whose declared needs are absent is still BUILT (a broken build FAILs), only its run is skipped."""
    ok = True

    def w(label, good, extra=''):
        nonlocal ok
        want(label, good, extra)
        ok &= bool(good)
    with tempfile.TemporaryDirectory() as d:
        rec = os.path.join(d, 'records')

        def put(rel, text):
            p = os.path.join(d, rel.replace('/', os.sep))
            os.makedirs(os.path.dirname(p), exist_ok=True)
            with open(p, 'w') as f:
                f.write(text)

        def script(name, header_line=None, throw=False):
            body = ("$o = Join-Path $PSScriptRoot '..\\..\\out\\tools'\nNew-Item -ItemType Directory -Force $o | Out-Null\n"
                    "Copy-Item '%s\\whoami.exe' (Join-Path $o '%s.exe')\nAdd-Content (Join-Path $o '%s.builds') 'x'\n" % (sysdir, name, name))
            if header_line:   # the path is written as stem + '.h' so the script itself names no header (a named one is an input of the unit already)
                body += "if ($env:CC_PRINT_HEADERS_FILE) { Add-Content $env:CC_PRINT_HEADERS_FILE ('%s' + '.h') }\n" % header_line
            put('tools/r2/build_%s.ps1' % name, '# planted: %s.exe\n$ErrorActionPreference = "Stop"\n%s' % (name, "throw 'planted build failure'\n" if throw else body))

        def builds(name):
            try:
                with open(os.path.join(d, 'out', 'tools', name + '.builds')) as f:
                    return len([x for x in f if x.strip()])
            except OSError:
                return 0
        put('tools/r2/stubs/rex/ang.h', '// reached only through <rex/ang.h> and -I stubs\n')
        put('tools/r2/ang_unit.cpp', '#include <rex/ang.h>\nint main() { return 0; }\n')
        script('ang_unit', r'tools\\r2\\stubs\\rex\\ang')   # the doubled backslashes clang writes
        put('tools/r2/nohdr_unit.cpp', 'int main() { return 0; }\n')
        script('nohdr_unit')
        put('tools/r2/drv.py', 'import sys\nsys.exit(0)\n')
        put('tools/r2/drv_unit.cpp', '// check-cmd: py -I tools\\r2\\drv.py\nint main() { return 0; }\n')
        script('drv_unit', r'tools\\r2\\stubs\\rex\\ang')
        put('tools/r2/nd_unit.cpp', '// check-needs: {root}\\nope\\missing.dat\nint main() { return 0; }\n')
        script('nd_unit', throw=True)
        paths = ['tools/r2/ang_unit.cpp', 'tools/r2/nohdr_unit.cpp', 'tools/r2/drv_unit.cpp', 'tools/r2/nd_unit.cpp']
        rep = {}
        fails, ran, blocked, _n = check(d, paths, record=rec, report=rep)
        w('outside 1: the first check passes ang / nohdr / drv and FAILs nd_unit\'s broken build although its needs are absent (9)',
          sorted(ran) == ['ang_unit', 'drv_unit', 'nohdr_unit'] and any(f.startswith('nd_unit') and 'build failed' in f for f in fails), str((ran, fails)))
        rep = {}
        fails, ran, blocked, _n = check(d, paths, record=rec, report=rep)
        w('outside 2: ang_unit answered by its record (its header list unchanged)', rep.get('cached') == ['ang_unit'] and builds('ang_unit') == 1, str((rep.get('cached'), builds('ang_unit'))))
        w('outside 2: no header list -> nohdr_unit built again (7)', builds('nohdr_unit') == 2, str(builds('nohdr_unit')))
        w('outside 2: the check-cmd unit drv_unit run again (8)', 'drv_unit' in ran and builds('drv_unit') == 2, str((ran, builds('drv_unit'))))
        put('tools/r2/stubs/rex/ang.h', '// reached only through <rex/ang.h> and -I stubs, EDITED\n')
        put('tools/r2/drv.py', 'import sys\nsys.exit(1)\n')
        rep = {}
        fails, ran, blocked, _n = check(d, paths, record=rec, report=rep)
        w('outside 3: the angle-included header edited -> ang_unit built and run again (6)', 'ang_unit' in ran and builds('ang_unit') == 2 and 'ang_unit' not in rep.get('cached', []),
          str((ran, rep.get('cached'), builds('ang_unit'))))
        w('outside 3: drv_unit\'s driver broken -> FAIL, never a recorded pass (8)', any(f.startswith('drv_unit') for f in fails), str(fails))
    return ok
