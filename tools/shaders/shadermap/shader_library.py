r"""XDKTAG (S112): the XEX image holds shader blobs that are the XDK's own library code, not the game's: the WMV9 / VC-1 decoder's GPU helpers and the
XMedia / XMV player's frame presenter (docs\research\s111\VIDEOGPU.md). shader_gather enumerate_shaders adds the whole image as one `_xex_image` effect, so the
shader map counted them as game shader families (units 10001-10007). This module is the tag: pure functions, no game data of its own, no listing text (rule 1).

  debug_name(b, off)         -> text   the debug-file name each blob stores 0x2C bytes into its container ('' when none / not printable)
  classify(off, dbg)         -> lib    'wmv_decoder' (the name holds codecs\wmv), 'xmedia_xmv' (a name with xmv / xmedia, or NO name inside XMEDIA_REGION), else None (game)
  tag(b, off)                -> {'off': image offset, 'dbg': name, 'lib': lib or None}   one record per container of the image
  library_only(blobs, effects) -> lib | None   the library of a shader only when its sole effect is `_xex_image` and EVERY image blob of it is tagged (a shader
                             the game's own effects also name, e.g. the passthrough vertex shader yPostBase binds, is a game shader)
  drop_rows(rows, hashes)    -> rows of diff.json without the shaders in `hashes` (a library shader is not a gamediff row)
  library_table / write_table / read_table   out\shadermap\library.json: {'shaders': [{hash, stage, lib, gid, blobs:[{off, dbg}]}], 'gids': [library group ids]}
  split(fams, gids)          -> (game families, library families): a family is library when ALL its groups are library groups
The unnamed-blob rule is a LEAD ([L] in VIDEOGPU.md: the neighbours of the two PS copies at image offset 0xB4760 / 0xB4940 are the XMedia option strings), so it is
bounded by XMEDIA_REGION, not 'any unnamed blob'."""
import json
import os

NAME_AT = 0x2C                                  # the debug name starts this far into the container
XMEDIA_REGION = (0xB4600, 0xB5200)               # image offsets: the XMV presenter's blobs and the XMedia option strings after them (VIDEOGPU.md)
XEX_EFFECT = '_xex_image'
TITLE = {'wmv_decoder': 'XDK WMV9 / VC-1 decoder (dxva_pk), unused by the game', 'xmedia_xmv': 'XDK XMedia / XMV player frame presenter, unused by the game'}
TABLE = 'library.json'
LIBRARY_TSV = 'library.tsv'                     # out\shadermap\families\library.tsv: the library families, listed apart


def debug_name(b, off, limit=240):
    s = b[off + NAME_AT:off + NAME_AT + limit]
    e = s.find(b'\0')
    s = s[:e] if e >= 0 else s
    if not s or any(c < 0x20 or c > 0x7E for c in s):
        return ''
    return s.decode('ascii')


def classify(off, dbg):
    d = dbg.lower()
    if 'codecs\\wmv' in d or 'codecs/wmv' in d:
        return 'wmv_decoder'
    if 'xmv' in d or 'xmedia' in d:
        return 'xmedia_xmv'
    if not dbg and XMEDIA_REGION[0] <= off < XMEDIA_REGION[1]:
        return 'xmedia_xmv'
    return None


def tag(b, off):
    dbg = debug_name(b, off)
    return {'off': off, 'dbg': dbg, 'lib': classify(off, dbg)}


def library_only(blobs, effects):
    if not blobs or set(effects) != {XEX_EFFECT}:
        return None
    libs = {t['lib'] for t in blobs}
    return libs.pop() if len(libs) == 1 and None not in libs else None


def drop_rows(rows, hashes):
    return [r for r in rows if r.get('hash') not in hashes]


def library_table(shaders, of, groups):
    """-> {'shaders': [...], 'gids': [...]} from the gathered shaders ({(kind, hash): rec with 'blobs' / 'effects'}), their group ids and the groups
    ({gid: {'members': [(kind, hash)]}}); a group is a library group when all its members are library-only"""
    lib = {k: library_only(s.get('blobs', ()), s['effects']) for k, s in shaders.items()}
    rows = [{'hash': '%016X' % k[1], 'stage': k[0], 'lib': v, 'gid': of[k], 'blobs': [{'off': t['off'], 'dbg': t['dbg']} for t in shaders[k]['blobs']]}
            for k, v in sorted(lib.items(), key=lambda kv: (kv[0][1], kv[0][0])) if v]
    gids = sorted(g for g, d in groups.items() if d['members'] and all(lib.get(m) for m in d['members']))
    return {'shaders': rows, 'gids': gids}


def write_table(od, table):
    with open(os.path.join(od, TABLE), 'w', encoding='utf-8') as f:
        json.dump(table, f, separators=(',', ':'))


def read_table(od):
    try:
        with open(os.path.join(od, TABLE), encoding='utf-8') as f:
            return json.load(f)
    except (OSError, ValueError):
        return {'shaders': [], 'gids': []}


def split(fams, gids):
    """fams [(key, [gid])] -> (game, library); the family number stays the position in the WHOLE list (so a unit number never moves)"""
    lib = set(gids)
    game, libs = [], []
    for num, (key, ids) in enumerate(fams, 1):
        (libs if ids and all(i in lib for i in ids) else game).append((num, key, ids))
    return game, libs


def evidence(table, ids):
    """one text line for a library family: library, shader count, image offset span, how many blobs carry a debug name, the first names"""
    gs = set(ids)
    rows = [r for r in table['shaders'] if r['gid'] in gs]
    offs = [t['off'] for r in rows for t in r['blobs']]
    names = sorted({t['dbg'].replace('\\', '/').rsplit('/', 1)[-1] or '(no name)' for r in rows for t in r['blobs']})
    libs = sorted({r['lib'] for r in rows})
    named = sum(1 for r in rows for t in r['blobs'] if t['dbg'])
    return '%s | %d shaders | %d blobs (%d named) | image offsets %#x-%#x | %s' % (
        '/'.join(libs), len(rows), len(offs), named, min(offs, default=0), max(offs, default=0), ' '.join(names[:6]) + (' ...' if len(names) > 6 else ''))
