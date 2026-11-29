r"""Self-test of qfeedensure (S111 STRUCTWIDE2): the keyed feed table is rebuilt when missing or stale, never when fresh. 0 game runs.
PLANTED TWIN: a builder that writes one g: row and counts its calls. Table missing -> one rebuild, the join's feed reads (qfieldjoin.feed_reads) come back the same;
present with its stamp -> no rebuild; a src file changed (size) -> rebuild; the stamp file removed -> rebuild; a failing builder -> no stamp, no crash."""
import os
import shutil
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import qfeedensure as E   # noqa: E402
import qfieldjoin as J    # noqa: E402

FAILS = []


def check(name, cond, detail=''):
    if not cond:
        FAILS.append(name)
        print('FAIL %s %s' % (name, str(detail)[:500]))
    else:
        print('ok   %s' % name)


HEAD = 'file\tline\tfunc\tkind\tkey\toff\n'
ROW = 'src/a.cpp\t3\tFn\tfield\tg:83000010\t8\n'


def main():
    d = tempfile.mkdtemp(prefix='feedens')
    try:
        os.makedirs(os.path.join(d, 'src'))
        a = os.path.join(d, 'src', 'a.cpp')
        with open(a, 'w') as f:
            f.write('int x;\n')
        calls = []

        def builder(root, tsv):
            calls.append(tsv)
            with open(tsv, 'w', encoding='utf-8', newline='') as f:
                f.write(HEAD + ROW)
            return True, ''

        def failing(root, tsv):
            return False, ['no field index']
        msgs = []
        kw = dict(builder=builder, files=[a], log=msgs.append)
        tsv = os.path.join(d, 'out', 'feed', 'feed_keyed.tsv')
        p, secs = E.ensure(d, **kw)
        check('missing table: rebuilt once, says so in one line, reads back the same feed rows', p == tsv and len(calls) == 1 and secs is not None and len(msgs) == 1
              and J.feed_reads(tsv) == {('src/a.cpp', 'Fn'): {'g:83000010': {8}}}, (calls, msgs))
        p, secs = E.ensure(d, **kw)
        check('fresh table with its stamp: no rebuild, no message', len(calls) == 1 and secs is None and len(msgs) == 1, (calls, msgs))
        with open(a, 'w') as f:
            f.write('int xx;\n')
        E.ensure(d, **kw)
        check('a src file changed: rebuilt', len(calls) == 2, calls)
        os.remove(tsv + E.STAMP_SUFFIX)
        E.ensure(d, **kw)
        check('no stamp beside the table: rebuilt', len(calls) == 3, calls)
        os.remove(tsv)
        os.remove(tsv + E.STAMP_SUFFIX)
        p, secs = E.ensure(d, builder=failing, files=[a], log=msgs.append)
        check('a builder that cannot run: no stamp written, the reason said, no crash', secs is None and not os.path.exists(tsv + E.STAMP_SUFFIX) and 'could not be rebuilt' in msgs[-1], msgs)
    finally:
        shutil.rmtree(d, ignore_errors=True)
    print('FAIL %d' % len(FAILS) if FAILS else 'qfeedensure selftest: all ok')
    return 1 if FAILS else 0


if __name__ == '__main__':
    sys.exit(main())
