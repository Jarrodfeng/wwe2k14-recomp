r"""S111 NODENAMES: names read from the player's own guest image (out\harness\index\image.bin, the game's image as it sits in
guest memory from 0x82000000: src\image_dump.h writes it; a local build artefact, never committed). The tools that need the
game's node names read them here at run time instead of keeping a copy.

  find_image()            the image.bin path (walking up from the working folder, then from this file: a worktree under
                          out\wt\ finds the main checkout's), or None
  image()                 its bytes (read once)
  cstr(addr)              the C string at a guest address (latin-1), at most `limit` bytes
  copy16(addr)            the string as the game's 16-byte name copy keeps it (sub_82C35118: at most 15 bytes)
  pointer_table(addr, n)  the C strings of n big-endian string pointers at a guest address
  hash_index(hash_fn)     {hash_fn(name): name} over the image's name-shaped strings (see below)

Users: tools\assets\yanm.py (node-name hashes of the motions), tools\scene\w2b_alias_table.py / w2b_alias_check.py (the
alias pairs of src\assets\node_alias.h, whose C++ reader reads the same image).
"""
import os
import re
import struct

BASE = 0x82000000
REL = os.path.join('out', 'harness', 'index', 'image.bin')
_IMG = None


def find_image():
    for start in (os.getcwd(), os.path.dirname(os.path.abspath(__file__))):
        d = os.path.abspath(start)
        for _ in range(8):
            p = os.path.join(d, REL)
            if os.path.isfile(p):
                return p
            up = os.path.dirname(d)
            if up == d:
                break
            d = up
    return None


def image():
    global _IMG
    if _IMG is None:
        p = find_image()
        if p is None:
            raise FileNotFoundError('no %s above the working folder or tools\\assets (the player\'s guest image; '
                                    'see src\\image_dump.h)' % REL)
        with open(p, 'rb') as f:
            _IMG = f.read()
    return _IMG


def cstr(addr, limit=256):
    img = image()
    o = addr - BASE
    if not 0 <= o < len(img):
        raise ValueError('guest address 0x%08X is outside the image' % addr)
    e = img.find(b'\0', o, o + limit)
    return img[o:(e if e >= 0 else o + limit)].decode('latin-1')


def copy16(addr):
    return cstr(addr, 15)


def pointer_table(addr, n):
    img = image()
    o = addr - BASE
    return [cstr(p) for p in struct.unpack_from('>%dI' % n, img, o)]


# A name-shaped string: [A-Za-z0-9_ space], 2..15 bytes, ending at a NUL; it starts where such a run starts or at any
# 4-aligned address inside the run (the image packs short strings at 4-byte alignment behind other data, so a name's
# first byte can follow a printable byte of a float or a pointer). The first string of a hash wins.
_NAME_RUN = re.compile(rb'[A-Za-z0-9_ ]{2,}(?=\x00)')


def hash_index(hash_fn):
    img = image()
    idx = {}
    for m in _NAME_RUN.finditer(img):
        starts = [m.start()] + [a for a in range(m.start() + 1, m.end() - 1) if a % 4 == 0]
        for st in starts:
            if m.end() - st > 15:
                continue
            s = img[st:m.end()].decode('latin-1')
            idx.setdefault(hash_fn(s), s)
    return idx
