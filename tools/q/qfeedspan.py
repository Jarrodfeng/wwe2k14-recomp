r"""QFEEDREAD: the SPAN rows of `q feed`: reads of guest memory that are not one named field (tools\q\qfeed.py calls span_rows per line).

A span row has kind 'span': reader = the primitive, addr = the base expression (the address argument, split like a field row's: base + constant
offset), width = the length where the code states it (a number, or `n=EXPR`), else `?`. It has no struct key and no writers (a span is a base and a
length, never a field: no offset is invented). The primitives:
  GuestPtr(base, ADDR) / Guest(ADDR) / Host(base, ADDR) / TranslateVirtual<T>(ADDR) / TranslatePhysical<T>(ADDR)   a host pointer into guest memory
  memcpy(dst, SRC, N)       when SRC is one of the pointers above: ONE row (reader memcpy, the inner address, the length N); the inner call is not
                            listed again
  PhysRangeReadable(ADDR, N)    the page check in front of a physical read: the range read next
  GuestMem() / virtual_membase()   the guest memory base itself (addr `membase`, or the expression added to it on the same line: `GuestMem() + E`)
`load` (the callee name the OURS100 store counts in geometry_build.inc) is std::atomic::load there, not a guest read: no row.
Rule 1: our own names and addresses only.
"""
import re

SPAN_RE = re.compile(r'(\.|->|::|\b)(__builtin_memcpy|memcpy|GuestPtr|Guest|Host|TranslateVirtual|TranslatePhysical|PhysRangeReadable|GuestMem|virtual_membase)'
                     r'\s*(<[^<>()]*>)?\s*\(')
# name -> {nargs: address arg index}; the rest is decided in span_rows
PTR_NAMES = {'GuestPtr': {2: 1}, 'Guest': {1: 0}, 'Host': {2: 1}, 'TranslateVirtual': {1: 0}, 'TranslatePhysical': {1: 0}}
MEMCPY = ('memcpy', '__builtin_memcpy')
DEF_PRE = re.compile(r'\b(?:bool|uint32_t|uint8_t\*|float|void|auto|int|static|inline)\s*[\w:]*$')
DEF_PRE_MEMBASE = re.compile(r'\b(?:uint8_t\s*\*|auto\s*\*?)\s*$')


def _len_text(arg, eval_int, consts):
    v = eval_int(arg, consts)
    if v is not None:
        return str(v)
    return 'n=' + re.sub(r'\s+', '', arg)


def _addr(arg, parse_addr, consts):
    base, off, indexed = parse_addr(arg, consts)
    if base == '?' and off in (0, None):
        return re.sub(r'\s+', '', arg), base, ''            # no variable base parsed: the expression as written
    txt =('0x%08X' % off + ('+idx' if indexed else '')) if base == 'ABS' and off is not None else (
        base + ('+%d' % off if off else '') + ('+idx' if indexed else ''))
    return txt, base, '' if off is None else str(off)


def _inner(text, split_args, parse_addr, consts):
    """the first pointer call (GuestPtr / Guest / Host / TranslateVirtual / TranslatePhysical) inside an expression -> (addr text, base, off) or None"""
    for m in SPAN_RE.finditer(text):
        name = m.group(2)
        if name in PTR_NAMES:
            args, _e = split_args(text, m.end())
            if args is None:
                continue
            ai = PTR_NAMES[name].get(len(args))
            if ai is not None and ai < len(args):
                return _addr(args[ai], parse_addr, consts)
    return None


def span_rows(ln, joined, split_args, parse_addr, eval_int, consts):
    """-> [(reader, addr text, base, off, width)] for one source line (`joined` = the line with its continuation lines, as the field scanner uses)"""
    out, taken = [], []
    for cm in SPAN_RE.finditer(ln):
        sep, name = cm.group(1), cm.group(2)
        pre = ln[:cm.start(2)]
        if sep != '.' and DEF_PRE.search(pre.rstrip()[-40:]):
            continue                                       # a definition, not a call
        if any(a <= cm.start() < b for a, b in taken):
            continue                                       # the pointer call inside a memcpy source: that memcpy row carries it
        args, _e = split_args(joined, cm.end())
        if args is None:
            continue
        if name in MEMCPY:
            if len(args) != 3:
                continue
            inner = _inner(args[1], split_args, parse_addr, consts)
            if inner is None:
                continue
            s = joined.find(args[1], cm.end())
            if s >= 0:
                taken.append((s, s + len(args[1])))
            out.append((name.replace('__builtin_', ''), inner[0], inner[1], inner[2], _len_text(args[2], eval_int, consts)))
        elif name in PTR_NAMES:
            if name in ('Host', 'TranslateVirtual'):
                continue                                    # qfeed.READERS already lists these as host_ptr rows
            ai = PTR_NAMES[name].get(len(args))
            if ai is None or ai >= len(args):
                continue
            a = _addr(args[ai], parse_addr, consts)
            out.append((name, a[0], a[1], a[2], '?'))
        elif name == 'PhysRangeReadable':
            if len(args) == 2:
                a = _addr(args[0], parse_addr, consts)
                out.append((name, a[0], a[1], a[2], _len_text(args[1], eval_int, consts)))
        elif not args:                                      # GuestMem() / virtual_membase(): the base itself
            if DEF_PRE_MEMBASE.search(pre.rstrip()[-40:]) and re.match(r'\s*(?:const\s*)?(?:noexcept\s*)?\{', ln[cm.end() + 1:]):
                continue
            tail = joined[cm.end() + 1:]
            am = re.match(r'\s*\+\s*', tail)
            if am:
                rest, depth, i = tail[am.end():], 0, 0
                while i < len(rest):
                    c = rest[i]
                    if c in '([{':
                        depth += 1
                    elif c in ')]}':
                        if depth == 0:
                            break
                        depth -= 1
                    elif c in ',;' and depth == 0:
                        break
                    i += 1
                a = _addr(rest[:i], parse_addr, consts)
                out.append((name, 'membase+' + a[0], a[1], a[2], '?'))
            else:
                out.append((name, 'membase', '?', '', '?'))
    return out
