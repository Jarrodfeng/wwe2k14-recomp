"""selftest of qsdkx.py (q sdk export|body|text, q ours --sdk): a planted mini SDK tree with twins, then the two real re-finds (skipped when the SDK checkout is absent).
    py -I tools/q/qsdkx_selftest.py
"""
import os
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
import qsdkx  # noqa: E402

TABLE = '''#define XE_EXPORT(module, ordinal, name, type) x
XE_EXPORT(xboxkrnl, 0x00000001, FooQuery,                 kFunction),
XE_EXPORT(xboxkrnl, 0x00000002, FooQueryEx,               kFunction),
XE_EXPORT(xboxkrnl, 0x00000003, Orphan,                   kFunction),
XE_EXPORT(xboxkrnl, 0x00000004, Stubby,                   kFunction),
XE_EXPORT(xboxkrnl, 0x00000005, Wrapper,                  kFunction),
XE_EXPORT(xboxkrnl, 0x00000006, Quitter,                  kFunction),
'''
IMPL = '''namespace rex { namespace kernel { namespace xboxkrnl {

uint32_t MinLen(uint32_t cls) {
  switch (cls) {
    case kAlpha:
    case kBeta:
      return 4;
    case kGamma:
      return 8;
    default:
      return 0;
  }
}

u32 FooQuery_entry(u32 h, u32 cls) {
  if (!MinLen(cls)) return 1;
  switch (cls) {
    case kAlpha: {
      return 0;
    }
    case kBeta: {
      REXKRNL_ERROR("FooQuery(kBeta) "
                    "unimplemented");
      break;
    }
    default: {
      assert_always();
      break;
    }
  }
  return 0;
}

u32 FooQueryEx_entry(u32 h, u32 cls) {
  switch (cls) {
    case kAlpha: return 0;
    default: return 5;
  }
}

u32 Helper(u32 a) {
  REXKRNL_ERROR("Helper unimplemented { brace in a string");
  return a;
}

u32 Wrapper_entry(u32 a) {
  return Helper(a);
}

void Quitter_entry() {
  exit(1);
}

}}}
// FooQuery in a comment only
REX_EXPORT(__imp__FooQuery, rex::kernel::xboxkrnl::FooQuery_entry)
REX_EXPORT(__imp__FooQueryEx,
           rex::kernel::xboxkrnl::FooQueryEx_entry)
REX_EXPORT(__imp__Wrapper, rex::kernel::xboxkrnl::Wrapper_entry)
REX_EXPORT(__imp__Quitter, rex::kernel::xboxkrnl::Quitter_entry)
REX_EXPORT_STUB(__imp__Stubby);
'''


def main():
    fails = []

    def check(name, cond, got=''):
        print(('ok   ' if cond else 'FAIL ') + name + ('' if cond else '\n' + got))
        if not cond:
            fails.append(name)

    with tempfile.TemporaryDirectory() as td:
        os.makedirs(os.path.join(td, 'src', 'kernel', 'xboxkrnl'))
        os.makedirs(os.path.join(td, 'include'))
        with open(os.path.join(td, 'src', 'kernel', 'xboxkrnl', 'export_table.inc'), 'w') as h:
            h.write(TABLE)
        with open(os.path.join(td, 'src', 'kernel', 'xboxkrnl', 'xboxkrnl_foo.cpp'), 'w') as h:
            h.write(IMPL)

        def run(cmd, *arg, **kw):
            return '\n'.join(qsdkx.run(cmd, list(arg), ROOT, td, **kw))

        a = run('export', 'FooQuery')
        check('export: table + registration + implementation lines', 'xboxkrnl ordinal 0x00000001' in a and 'xboxkrnl_foo.cpp:15-32' in a and 'FooQuery_entry' in a, a)
        check('export: the unimplemented case is named with its message', 'kBeta' in a and 'UNIMPLEMENTED' in a and '23: REXKRNL_ERROR("FooQuery(kBeta) " "unimplemented")' in a, a)
        check('export: the default case is unsupported', 'default' in a and 'unsupported' in a, a)
        check('export: the label a helper accepts but the switch lacks', 'accepted by MinLen' in a and 'kGamma' in a, a)
        check('export: a label both have is not listed as missing', 'kBeta, kGamma' not in a and 'NO case in the body: kGamma' in a, a)
        b = run('export', 'FooQueryEx')
        check('twin FooQueryEx: its own answer, none of the first one\'s findings', 'FooQueryEx_entry' in b and 'UNIMPLEMENTED' not in b and 'kBeta' not in b, b)
        check('twin: a multi-line REX_EXPORT is read', 'registration: REX_EXPORT -> rex::kernel::xboxkrnl::FooQueryEx_entry' in b, b)
        c = run('export', 'Orphan')
        check('an export with no registration is NOT REGISTERED', 'NOT REGISTERED' in c, c)
        d = run('export', 'Stubby')
        check('REX_EXPORT_STUB is a STUB', 'STUB' in d and 'implementation:' not in d, d)
        e = run('export', 'Wrapper')
        check('a wrapper is followed to the function it returns', 'delegates to Helper' in e and 'mentions "unimplemented"' in e, e)
        f = run('export', 'Quitter')
        check('exit() is flagged', 'ENDS THE PROCESS' in f, f)
        g = run('export', 'Nope')
        check('an unknown name says so', 'no such export' in g, g)
        h = run('export', 'FooQ')
        check('a partial name lists the exports containing it', 'FooQuery' in h and 'FooQueryEx' in h, h)
        t = run('text', 'FooQuery')
        check('text: whole word (FooQueryEx lines do not match FooQuery)', 'FooQueryEx' not in t, t)
        check('text: comment, string and .inc lines are searched', 'export_table.inc:2' in t and 'in a comment only' in t and 'FooQuery(kBeta)' in t, t)
        t2 = run('text', 'unimplemented', 'FooQuery_entry')
        check('text: several words = any; the enclosing function is named', '[in Helper]' in t2 and '[in FooQuery_entry]' in t2, t2)
        t3 = run('text', 'unimplemented', 'FooQuery_entry', and_=True)
        check('text --and: both on one line', ' 0 lines' in t3.split('\n')[0], t3)
        t4 = run('text', 'kAl.ha', regex=True)
        check('text -E: a regular expression', 'kAlpha' in t4, t4)
        i = run('body', 'FooQueryEx')
        check('body: the source of the implementation', 'case kAlpha: return 0;' in i and 'FooQuery_entry' not in i.split('\n', 1)[1], i)

    real = qsdkx.os.path.join(ROOT, 'thirdparty', 'rexglue-sdk-src')
    try:
        sdk = qsdkx.sdk_root(ROOT)
    except qsdkx.SdkxError:
        sdk = None
    if not sdk:
        print('skip the two real re-finds: the SDK checkout is absent (' + real + ')')
    else:
        r = subprocess.run([sys.executable, '-I', os.path.join(HERE, 'q.py'), 'ours', '--sdk', 'fn', 'NtQueryInformationFile'], capture_output=True, text=True, cwd=ROOT)
        check('real: q ours --sdk fn NtQueryInformationFile names its file and the unimplemented class',
              r.returncode == 0 and 'xboxkrnl_io_info.cpp' in r.stdout and 'XFileXctdCompressionInformation' in r.stdout and 'UNIMPLEMENTED' in r.stdout, r.stdout + r.stderr)
        r = subprocess.run([sys.executable, '-I', os.path.join(HERE, 'q.py'), 'ours', '--sdk', 'text', 'XamShowDirtyDiscErrorUI'], capture_output=True, text=True, cwd=ROOT)
        check('real: q ours --sdk text XamShowDirtyDiscErrorUI finds the stub', r.returncode == 0 and 'xam_ui.cpp' in r.stdout and 'XamShowDirtyDiscErrorUI_entry' in r.stdout, r.stdout + r.stderr)
        r = subprocess.run([sys.executable, '-I', os.path.join(HERE, 'q.py'), 'sdk', 'export', 'XamShowDirtyDiscErrorUI'], capture_output=True, text=True, cwd=ROOT)
        check('real: q sdk export XamShowDirtyDiscErrorUI says it ends the process', r.returncode == 0 and 'ENDS THE PROCESS' in r.stdout, r.stdout + r.stderr)
    print('qsdkx selftest: ' + ('all passed' if not fails else f'{len(fails)} FAILED: ' + ', '.join(fails)))
    return 1 if fails else 0


if __name__ == '__main__':
    sys.exit(main())
