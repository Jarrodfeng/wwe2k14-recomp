r"""qreadcodefirst (S112 lane DEEPSHEET2): the CODE-FIRST deep sheet, the kind `--code-first` makes for `q read pick --unread / --weak / --units / --no-page ... --decomp N`.

    py tools/q/q.py read pick --unread render100 --decomp 3 --code-first --out DIR

Why (Jarrod, 2026-11-29: "I want 100% read as token efficient and quickly as possible"): of 492 render100 deep sheets only 122 readings cited the code. The old
sheet put the unit's earlier stored readings and the db / names / field lines ABOVE the decomp block, so labellers answered from those and skipped the code
(batch 07: "I checked decomp bodies only on 8 of 54"), and the head already showed many offsets the decomp holds, so even a real code reading could fail the
DEEPINFER rule (qreadissued.py: the `because:` must cite a token that is in the sheet's decomp block and not in the rest of the sheet).

Layout of a code-first sheet:
  line 1       the question (QUESTION): what the biggest functions DO, the branch / loop / write that matters, cited by offset / constant in because:
  # unit ..    the build's own first line, the `page:` line (page membership), the `gpu:` line (the D3D calls of the unit)
  deep read    the decomp block of the N biggest functions (qreaddeep.deep_block: header, fields read / written, calls, constants, 40 body lines); under each
               cut line the `q branches` outline of the cut tail (qreadoutline.py, S112 LISTINGTOPUP); S112 SHEETFIX (qsheetmap.py): before each `body:`
               the writes by condition, after the last function the index of EVERY function in clusters and the objects block (who stores each global)
  facts ..     what the decomp does not show: per function the header line (address, size, names), strings, anchors, vtable slots, callers / callees by name,
               indirect / observed lines; the `shape:` and `fld` lines of a function that HAS a decomp block are dropped (the block holds them, so its own
               tokens are the distinctive ones)
Not on the sheet: the unit's stored readings (`read:`, `system:`, `verdict:`, `also read:`), the `game names:` / `db names:` / `shapes:` lines, and the decomp
header's `db:` line with its `labels:` continuation (a stored name WITH its earlier purpose text; the name itself stays on the function's header line). The old reading
stays in the read store; qreadbest keeps the better one when the new one is stored.
qreadissued.split_sheet knows this layout (the block runs from `deep read` to the `facts` line), so deep_issued records the block's token set as before.
"""
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
if HERE not in sys.path:
    sys.path.insert(0, HERE)
import qreadissued  # noqa: E402

QUESTION = (qreadissued.CF_HEAD + ' (unit %d): the CODE is first and no earlier reading is shown; judge the code, not names. Of the biggest functions say what each '
            'DOES: the branch / loop / write that matters, with the offset or constant that shows it. In because: cite those offsets, constants or callee names '
            'from the decomp block (a reading that cites only headers or strings does not count as read).')
HDR = re.compile(r'^[0-9A-F]{8} \d+B \d+i')
HEAD_DROP = ('game names:', 'db names:', 'shapes:', 'read: ', '  system:', '  verdict:', '  also read:', 'CONFLICT ')
FUNC_DROP = (' fld ', ' shape:')


def strip_db(deep_text):
    """the decomp header's `db:` line (a stored name AND its earlier purpose text) with its `labels:` continuation is removed from every function block; the name
    stays on the function's header line below. Lines after `body:` are code and never touched."""
    out, in_head, skip = [], False, False
    for ln in deep_text.split('\n'):
        if ln.startswith('-- sub_'):
            in_head, skip = True, False
        elif ln.startswith('  body:'):
            in_head, skip = False, False
        if in_head and ln.startswith('  db:'):
            skip = True
            continue
        if in_head and skip and ln.startswith('      '):
            continue
        skip = False
        out.append(ln)
    return '\n'.join(out)


def compose(uid, sheet_text, deep_text, blocked, only=None, question=None):
    """the code-first sheet text. sheet_text: qsheet.build(earlier=False) text; deep_text: qreaddeep.deep_block text; blocked: {function address} with a decomp block.
    only (S112 FUNCREAD, qreadparts.py): the facts block lists just these functions (a part sheet of a big unit); question: the first line when it is not QUESTION"""
    head, funcs, cur = [], [], None
    for ln in sheet_text.rstrip('\n').split('\n'):
        if HDR.match(ln):
            cur = {'addr': int(ln[:8], 16), 'lines': [ln]}
            funcs.append(cur)
        elif cur is None:
            head.append(ln)
        else:
            cur['lines'].append(ln)
    tail = []
    if funcs:                                            # the unit footer (`cannot see:`, `DROPPED`) trails the last function: it is not that function's line
        last = funcs[-1]['lines']
        while len(last) > 1 and (last[-1].startswith('cannot see:') or last[-1].startswith('DROPPED ')):
            tail.insert(0, last.pop())
    out = [question or QUESTION % uid]
    out += [h for h in head if not h.startswith(HEAD_DROP)]
    out.append(strip_db(deep_text).strip('\n'))
    out.append(qreadissued.CF_FACTS + ' (names of callees / callers, strings, anchors; the decomp fields / shape lines are not repeated):')
    for f in funcs:
        if only is not None and f['addr'] not in only:
            continue
        for k, ln in enumerate(f['lines']):
            if k and f['addr'] in blocked and ln.startswith(FUNC_DROP):
                continue
            out.append(ln)
    out += tail
    import qcallgloss
    import qsubthis
    text = qsubthis.annotate('\n'.join(out) + '\n')      # S112 SUBTHIS: a sub-object's slot function says where its this points
    import qretgloss
    text = qretgloss.annotate(text)      # S112 RETGLOSS: what a constant-return callee returns and when, once per decompiled function
    import qindexfold
    return qindexfold.fold(qcallgloss.gloss(text))      # S112 ALLOCGLOSS: the allocator pair glossed; INDEXFOLD: shifted indexed addresses folded


def build(ctx, uid, n):
    """-> (text, flags) the code-first sheet of unit uid (n = the number of decomp blocks); flags as qsheet.build's"""
    import qreaddeep
    import qsheet
    text, fl = qsheet.build(ctx, uid, earlier=False)
    import qreadoutline
    deep = qreadoutline.add_outlines(qreaddeep.deep_block(ctx, uid, n))     # S112 LISTINGTOPUP: the branch outline of each cut tail under its cut line
    blocked = {a for _s, a in qreaddeep.top_funcs(ctx, uid, n)}
    import qsheetmap
    deep = qsheetmap.extend(ctx, uid, deep, blocked)       # S112 SHEETFIX: writes by condition, the index of every function in clusters, the objects block
    out = compose(uid, text, deep, blocked)
    fl = dict(fl, bytes=len(out.encode('utf-8')))
    return out, fl
