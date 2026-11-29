r"""qreadgpu (S112 lane PICKD3D): the code-first picker puts a unit's D3D-calling functions on its sheets FIRST, and a function the reader cannot see is still shown.

Why (Jarrod, 2026-11-29; the last 7 unread render100 units): the Opus reader wrote "missing: the decomp of the function that makes the 6 D3D calls", "decomp of the 3
functions with 20 D3D calls", "the constant values at 0x82092650 / 0x82092660". The picker (qreadparts.choose) took functions by size until 80 % of the unit's
instructions were credited, so a small function that makes the unit's D3D calls was left off whenever an earlier reading already counted it as read (its block cited,
the unit still short of 80 %), a big one was shown cut at the body depth (read at 0.49 / 0.67), and a function whose decomp q could not build was skipped outright.

The rules (qreadparts uses them):
  1. gpu_funcs: the unit's member functions with REAL D3D-layer calls (the sheet's own `gpu:` evidence: qsheetgpu.calls / real_calls, a dropped memset thunk is not one),
     most call sites first. qreadparts.unit_parts puts them on the sheets before size order, whether or not an earlier reading counted them, and shows them WHOLE
     (FULL_BODY lines, not the part body depth): the function that matters is never cut.
  2. asm_fallback: a function q decomp cannot render (qreaddeep.func_block prints `no decomp (...)`) gets its `q asm` listing in the block instead, marked `asm only`,
     so a reader can still read it. The block is not `no decomp` for the plan (qreadfunc.block_frac): the listing counts as shown (cut at ASM_LINES like a body).
  3. image_values: an absolute address a function READS (the `fields read:` line of its decomp header, `[0x82092650] vec`) is printed as the word(s) the game image holds
     there (u32 hex and the float view; a vec = 4 words), when the index image (qwords.image_path) has them: the constant pool values a reader needs.
The sheets live in out\ only (rule 1: never committed).
"""
import os
import re
import struct
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
if HERE not in sys.path:
    sys.path.insert(0, HERE)

FULL_BODY = 4000                # body lines of a D3D function (whole)
ASM_LINES = 400                 # listing lines of an asm-only block
MAX_VALUES = 12                 # absolute addresses printed per function
READ_ADDR = re.compile(r'\[(0x[0-9A-Fa-f]{8})\]\s+(\w+)')
WORDS = {'vec': 4, 'f64': 2, 'u64': 2, 'i64': 2}
BASE = 0x82000000


def gpu_funcs(ctx, uid, calls=None):
    """[addr] the member functions of unit uid with real D3D-layer calls, most call sites first (then address). calls: {func: Counter} instead of the index (tests)"""
    if calls is None:
        import qsheetgpu
        lo, hi = ctx.units.execute('select lo,hi from unit where unit_id=?', (uid,)).fetchone()
        calls = qsheetgpu.real_calls(qsheetgpu.calls(ctx, lo, hi, xdk=qsheetgpu.xdk_for(ctx)))
    mem = {r[0] for r in ctx.units.execute('select func from units where unit_id=?', (uid,))}
    out = [(-sum(cnt.values()), a) for a, cnt in calls.items() if a in mem]
    return [a for _n, a in sorted(out)]


def run_asm(addr):
    """the `q asm sub_X` text (a subprocess of q itself); '' when it fails"""
    q = os.path.join(HERE, 'q.py')
    try:
        r = subprocess.run([sys.executable, '-I', q, 'asm', 'sub_%08X' % addr], capture_output=True, text=True, timeout=120, cwd=os.path.dirname(os.path.dirname(HERE)))
    except (OSError, subprocess.SubprocessError):
        return ''
    return r.stdout if r.returncode == 0 else ''


def asm_fallback(lines, addr, asm=None, limit=ASM_LINES):
    """a block that is only `sub_X: no decomp (why)` -> the asm-only block; any other block (and a function with no listing either) is returned as it is. asm(addr) -> text"""
    if len(lines) != 1 or 'no decomp (' not in lines[0]:
        return lines
    text = (asm or run_asm)(addr)
    body = [ln for ln in text.split('\n') if ln.strip()]
    body = [ln for ln in body if not ln.startswith(('window ', '-- ')) and not ln.startswith('sub_')]
    if not body:
        return lines
    why = lines[0].split('no decomp (', 1)[1].rstrip(')')
    out = ['  sub_%08X  asm only: q decomp could not render it (%s); the q asm listing follows (instruction per line, [:N] = generated listing line)' % (addr, why),
           '  body:']
    out += ['    ' + ln for ln in body[:limit]]
    if len(body) > limit:
        out.append('    ... %d more body lines (%d in all): py tools\\q\\q.py asm sub_%08X' % (len(body) - limit, len(body), addr))
    return out


def _words(data, a, n):
    o = a - BASE
    if o < 0 or o + 4 * n > len(data):
        return None
    return [struct.unpack('>I', data[o + 4 * i:o + 4 * i + 4])[0] for i in range(n)]


def _view(w):
    f = struct.unpack('>f', struct.pack('>I', w))[0]
    return '0x%08X' % w + (' (%.9g)' % f if f == f and f not in (float('inf'), float('-inf')) and (f == 0 or 1e-6 <= abs(f) <= 1e9) and w else '')


def image_values(lines, data=None):
    """the block with an `image values:` line (before `body:`) for the absolute addresses its `fields read:` line holds; unchanged when none or the image lacks them.
    data: the image bytes (None = qwords.image_path, read once)"""
    head = [k for k, ln in enumerate(lines) if ln.startswith('  body:')]
    cut = head[0] if head else len(lines)
    reads = []
    for ln in lines[:cut]:
        if ln.strip().startswith('fields read:'):
            for m in READ_ADDR.finditer(ln):
                a = int(m.group(1), 16)
                if a not in [r[0] for r in reads]:
                    reads.append((a, m.group(2)))
    if not reads:
        return lines
    if data is None:
        data = _image()
    if not data:
        return lines
    parts = []
    for a, kind in reads[:MAX_VALUES]:
        ws = _words(data, a, WORDS.get(kind, 1))
        if ws is None:
            continue
        parts.append('0x%08X %s = %s' % (a, kind, ' '.join(_view(w) for w in ws)))
    if not parts:
        return lines
    return lines[:cut] + ['  image values (the words the game image holds at the absolute addresses read, initial values): ' + '; '.join(parts)] + lines[cut:]


_IMG = []


def _image():
    if not _IMG:
        import qwords
        p = qwords.image_path()
        data = b''
        if p:
            with open(p, 'rb') as fh:
                data = fh.read()
        _IMG.append(data)
    return _IMG[0]
