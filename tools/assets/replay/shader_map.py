"""Frame replay (Session 98): which of OUR scene shaders a captured draw ran, and the guest register each packed float constant is.
  ps md5 (rdc_draw meta) -> the dumped translation file (out\\...\\shaders\\shader_<guest>_<mods>.vk_fbo.bin.frag, md5 of the SPIR-V)
  -> guest hash -> our swap shader of that era -> its float register packing (register NNN = slot i), from swap_shaders.json
  (S115 DEADSWAP: the frozen table of the deleted src\\scene_swap.h and src\\scene\\*.frag).
Reads local dumps only; writes nothing."""
import glob
import hashlib
import json
import os

HERE = os.path.dirname(os.path.abspath(__file__))
TABLE = os.path.join(HERE, 'swap_shaders.json')   # S115 DEADSWAP: the frozen swap table


def md5_table(shader_dir):
    out = {}
    for f in glob.glob(os.path.join(shader_dir, 'shader_*.vk*.bin.frag')):
        out[hashlib.md5(open(f, 'rb').read()).hexdigest()] = os.path.basename(f).split('_')[1]
    return out


def swap_table():
    """guest hash -> scene frag file name (swap_shaders.json `swap`)."""
    return dict(json.load(open(TABLE, encoding='utf-8'))['swap'])


def frag_regs(name):
    """register -> slot of that frag's packed float constants (swap_shaders.json `regs`); None for a name it does not hold."""
    regs = json.load(open(TABLE, encoding='utf-8'))['regs'].get(name.replace('_frag', ''))
    return None if regs is None else {int(k): v for k, v in regs.items()}


def resolve(ps_md5, shader_dir):
    g = md5_table(shader_dir).get(ps_md5)
    if not g:
        return None, None, None
    name = swap_table().get(g.upper())
    return g, name, frag_regs(name) if name else None


if __name__ == '__main__':
    import sys
    sd = sys.argv[1]
    for md in sys.argv[2:]:
        g, n, r = resolve(md, sd)
        print(md[:12], g, n, (sorted(r) if r else None))
