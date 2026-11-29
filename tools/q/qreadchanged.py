r"""qreadchanged (S112 lane PILOTGATE; Jarrod, 2026-11-29: "A pass is paid for once"): which role sheets are worth reading AGAIN.

A role sheet is the readings of a unit (which change whenever a reading is stored) plus index FACTS (functions, strings, callers, text ids, classes, `constructed by
name`, D3D). Re-reading a sheet whose facts did not change only pays the reader again for the same answer. So:

  facts_hash(sheet)   sha1 of the sheet without its question / format lines, its `# unit` line (the stored system comes from the readings), the numbered `== readings` block,
                      the `== not seen by any reading` section (derived from what the readings cite) and the ` cited by ..` tail of each function line. Every other byte is a fact.
  recorded(c)         {unit: [(issued_at, hash)]} from role_issued (the hash column is written by qreadrole.record)
  is_unchanged(...)   a unit with a current role reading is unchanged when the hash recorded for the sheet its newest role reading answered equals the hash now;
                      a unit never issued with a hash counts as CHANGED once
  qreadrole `--changed` re-picks only the changed ones; `--redo` stays (all) but prints `full redo: N units, M of them unchanged (use --changed)`.
"""
import hashlib
import re

CPT = 3.6
CALLER_PURPOSE = re.compile(r'^(  unit \d+ \[[^\]]*\]) "[^"]*":')      # a callers line carries the CALLER unit's stored purpose: a reading, not a fact of this unit
CITED = re.compile(r' cited by (?:none|\d+(?:,\d+)*)')


def facts_hash(text):
    """-> 16 hex chars: the hash of the sheet's FACT sections (see the module docstring)"""
    keep, skip = [], None
    for i, ln in enumerate(text.split('\n')):
        if i < 2:
            continue
        if ln.startswith('# unit '):
            continue
        if ln.startswith('== audit correction'):       # S112 AUDITFEED: part of the facts, but only its note ids (an answered note must not change the hash again)
            import qreadaudit
            keep.append(qreadaudit.hash_header(ln))
            skip = True
            continue
        if ln.startswith('== '):
            skip = ln.startswith('== readings') or ln.startswith('== not seen by any reading')
        if skip:
            continue
        keep.append(CALLER_PURPOSE.sub(r'\1:', CITED.sub('', ln)))
    return hashlib.sha1('\n'.join(keep).encode('utf-8')).hexdigest()[:16]


def recorded(c):
    """{unit: [(issued_at, facts_hash or None)]} of the role sheets recorded; {} when the table or the column is not there yet"""
    import sqlite3
    try:
        out = {}
        for u, at, h in c.execute("select unit_id, issued_at, facts_hash from role_issued where kind='role'"):
            out.setdefault(u, []).append((at, h))
        return out
    except sqlite3.OperationalError:
        return {}


def role_when(rows):
    """the time of the newest role reading of the unit (qreadbest.is_role, unrefuted), or None"""
    import qreadbest
    ws = [r.get('when_') or '' for r in rows if qreadbest.is_role(r) and qreadbest.tier(r) >= 0]
    return max(ws) if ws else None


def is_unchanged(now_hash, issued, when):
    """True when the sheet issued last before the role reading (issued_at <= when) carries a hash equal to now_hash; no such sheet or no hash: changed"""
    if when is None:
        return False
    before = sorted((at, h) for at, h in issued or [] if at <= when)
    return bool(before) and before[-1][1] is not None and before[-1][1] == now_hash


def tokens_avoided(n_unchanged, mean_bytes):
    return int(n_unchanged * mean_bytes / CPT)


SLACK_S = 2        # a row's time is taken after its sheet is written and cut to whole seconds


def backfill(c, rehash=False):
    """EXACT, not assumed: every role_issued row without a hash gets the facts_hash of the sheet FILE it issued (OUTDIR/UNIT.txt). A row whose file is gone, or newer than the row's
    issued_at (rewritten since: it is another sheet), stays unhashed (counts as changed). c = a writable connection with the facts_hash column. -> (hashed, missing, rewritten)"""
    import os
    import time
    got = miss = rew = 0
    for rid, u, at, outdir in c.execute("select rowid, unit_id, issued_at, outdir from role_issued where kind='role'%s" % ('' if rehash else ' and facts_hash is null')).fetchall():
        p = os.path.join(outdir or '', '%d.txt' % u)
        if not os.path.isfile(p):
            miss += 1
            continue
        try:
            t = time.mktime(time.strptime(at, '%Y-%m-%d %H:%M:%S'))
        except ValueError:
            rew += 1
            continue
        if os.path.getmtime(p) > t + SLACK_S:
            rew += 1
            continue
        with open(p, encoding='utf-8', errors='replace', newline='') as f:
            txt = f.read().replace('\r\n', '\n')
        c.execute('update role_issued set facts_hash=? where rowid=?', (facts_hash(txt), rid))
        got += 1
    c.commit()
    return got, miss, rew
