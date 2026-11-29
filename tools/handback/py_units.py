r"""S111 FLOWWALK: the Python units of check.py's `units` row (tools\handback\check_units.py runs them beside the C++ units).

A Python unit is a selftest script with a fixed input list: the row runs it (`py -I SCRIPT`, from the repo root, no arguments: the planted part only, never
a --real pass over the game index) when the diff touches one of its inputs; a non-zero exit is a FAIL. CONSRB risk 6 / the FLOWPASS review: the flow pass is
a fifth register fold in tools\q and drifts unless its units stay in the units row.
"""
import os
import subprocess
import sys

T_RUN = 300

# name -> (script, inputs): the script and every module its planted part imports from tools\q that the unit pins
UNITS = {
    'qflow_pass_selftest': ('tools/q/qflow_pass_selftest.py', ('tools/q/qflow_pass.py', 'tools/q/qcomputed.py', 'tools/q/qflow_db.py', 'tools/q/qflow_agree.py',
                                                              'tools/q/qx7.py')),
    'qflow_selftest': ('tools/q/qflow_selftest.py', ('tools/q/qflow.py', 'tools/q/qflow_targets.py', 'tools/q/qflow_pass.py', 'tools/q/qcomputed.py',
                                                     'tools/q/qflow_db.py', 'tools/q/qflow_pass_selftest.py', 'tools/q/qx7.py', 'tools/q/qflow_class.py',
                                                     'tools/q/qflow_class_cases.py')),
    # S111 FLOWCLASS (the FLOWWALK review's hygiene item): --selftest runs the lint's own run() twice on planted passes, and run() reads the flow index of
    # this stamp (qflow_db.db_path), the 200-function sample (qflow_agree.sample over qx7's code index and listing reader): those modules are inputs too
    'qflow_census_lint': ('tools/q/qflow_census_lint.py', ('tools/q/qflow_pass.py', 'tools/q/qcomputed.py', 'tools/q/qflow_db.py', 'tools/q/qx7.py',
                                                           'tools/q/qflow_agree.py')),
}
ARGS = {'qflow_census_lint': ['--selftest']}


def discover(root, unit_cls):
    """-> [unit_cls] of the Python units whose script exists under root (u.py = True; inputs = the script + its input list)"""
    out = []
    for name, (script, inputs) in sorted(UNITS.items()):
        if not os.path.isfile(os.path.join(root, script.replace('/', os.sep))):
            continue
        u = unit_cls(name, script, script, None, [script], None)
        u.py = True
        u.inputs = {script} | set(inputs)
        out.append(u)
    return out


def run(root, u):
    """(ok, reason, log tail) of one Python unit"""
    try:
        r = subprocess.run([sys.executable, '-I', os.path.join(root, u.ps1.replace('/', os.sep))] + ARGS.get(u.name, []), capture_output=True,
                           timeout=T_RUN, cwd=root)
    except subprocess.TimeoutExpired:
        return False, 'run timed out after %d s' % T_RUN, ''
    out = (r.stdout + r.stderr).decode('utf-8', 'replace')
    tail = '\n'.join([x for x in out.splitlines() if x.strip()][-6:])
    if r.returncode != 0:
        return False, 'exit %d' % r.returncode, tail
    return True, 'exit 0', tail
