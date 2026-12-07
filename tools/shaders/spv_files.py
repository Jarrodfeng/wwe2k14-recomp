"""S115 SHADERSOUT: the one reader of our own shaders' SPIR-V words, in the working tree or at any git ref, in either form.

Since S115 the words are binary `.spv` files that the data units `#embed` (nothing parses them as text):
    src\\renderer\\shaders\\spv\\fx_<effect>\\<symbol>.spv      one per effect array (tools\\renderer\\compile_shaders.py)
Before S115 (any older ref) they were hex text: `fx_<effect>_data.inc` / `<stem>_data.inc` (S105 / S110), or the headers themselves
(`inline constexpr uint32_t NAME[] = {...}`). `arrays(root, folder, ref)` reads whichever form the tree or ref holds and returns
{symbol: tuple of words}, so a lint that compares the tree with an old base works across the change.

    py -I tools\\shaders\\spv_files.py --count [REF]     the arrays per folder (the working tree, or REF)
"""
import os, re, struct, subprocess, sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
FX = 'src/renderer/shaders/spv'
FOLDERS = (FX,)   # (S115 DEADSWAP: src/scene/spirv and src/post/spirv were deleted)
DEF = re.compile(r'(?:inline constexpr |extern const |const )uint32_t (\w+)\[(\d*)\] = \{(.*?)\};', re.S)
HEX = re.compile(r'0x[0-9A-Fa-f]+')


def words_of_bytes(data):
    if len(data) % 4:
        raise ValueError('a .spv file of %d bytes (not whole words)' % len(data))
    return struct.unpack('<%dI' % (len(data) // 4), data)


def bytes_of_words(words):
    return struct.pack('<%dI' % len(words), *words)


def text_arrays(text):
    """{symbol: words} of every array DEFINED in a text (a data .inc, an old header)."""
    return {m.group(1): tuple(int(x, 16) for x in HEX.findall(m.group(3))) for m in DEF.finditer(text.replace('\r\n', '\n'))}


def _git(root, *a, **kw):
    return subprocess.run(['git', '-C', root] + list(a), capture_output=True, **kw)


def _blobs(root, ref, paths):
    """{path: bytes} of the paths at ref, through one `git cat-file --batch`."""
    if not paths:
        return {}
    p = _git(root, 'cat-file', '--batch', input=''.join('%s:%s\n' % (ref, x) for x in paths).encode())
    out, data, i = {}, p.stdout, 0
    for path in paths:
        nl = data.index(b'\n', i)
        head = data[i:nl].split()
        i = nl + 1
        if len(head) < 3 or head[1] == b'missing':
            continue
        n = int(head[2])
        out[path] = data[i:i + n]
        i += n + 1
    return out


def _listing(root, folder, ref):
    """Repo-relative paths (forward slashes) under folder, in the tree (ref None) or at ref."""
    if ref is None:
        base = os.path.join(root, *folder.split('/'))
        out = []
        for d, _, fs in os.walk(base):
            for f in fs:
                out.append(os.path.relpath(os.path.join(d, f), root).replace('\\', '/'))
        return sorted(out)
    p = _git(root, 'ls-tree', '-r', '--name-only', ref, '--', folder)
    if p.returncode:
        raise RuntimeError('git ls-tree %s %s failed: %s' % (ref, folder, p.stderr.decode(errors='replace')))
    return sorted(p.stdout.decode().split())


def _read(root, ref, paths):
    if ref is None:
        out = {}
        for p in paths:
            with open(os.path.join(root, *p.split('/')), 'rb') as f:
                out[p] = f.read()
        return out
    return _blobs(root, ref, paths)


def arrays(root=ROOT, folder=FX, ref=None):
    """{symbol: tuple of words} of the shader folder (FX), in the tree (ref None) or at ref, whatever the form."""
    files = _listing(root, folder, ref)
    spv = [p for p in files if p.endswith('.spv')]
    text = [p for p in files if p.endswith(('_data.inc', '.h')) and not p.endswith('fx_registry.h')]
    got = _read(root, ref, spv + text)
    out = {}
    for p in text:
        if p in got:
            out.update(text_arrays(got[p].decode('utf-8', errors='replace')))
    for p in spv:
        if p not in got:
            continue
        out[os.path.basename(p)[:-4]] = words_of_bytes(got[p])
    return out


def fx_text(root=ROOT, ref=None):
    """The fx arrays as the old lints compared them: {symbol: '0x........,0x........,...'} (lower-case hex, no spaces)."""
    return {k: ','.join('0x%08x' % w for w in v) for k, v in arrays(root, FX, ref).items() if k.startswith('kFx_')}


if __name__ == '__main__':
    if '--count' in sys.argv:
        i = sys.argv.index('--count')
        ref = sys.argv[i + 1] if len(sys.argv) > i + 1 else None
        for folder in FOLDERS:
            print('%-28s %5d arrays (%s)' % (folder, len(arrays(ROOT, folder, ref)), ref or 'working tree'))
        sys.exit(0)
    print(__doc__)
    sys.exit(2)
