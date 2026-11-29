"""qlibapi (S111 QMISS6): the D3D API name of a library function, where OUR OWN docs already state one. `q lib sub_82CAB6C8` said "XDK library d3d (span, low)" and no
name; the probe had to read the decomp to learn it is the library's SetGammaRamp.

Every row is (address, API name, source file, anchor): the name comes from a doc that says it (docs\\native\\d3d\\B_d3d_api.md's API tables, D_resources.md, HALF2_MAP.md,
D3D_LAYER_PLAN.md, the E1THREAD note), and the ANCHOR is the exact phrase on the source line that carries both the address and the name. qlibapi_selftest.py opens each
source and fails when the anchor and the address are not on one line of it, so a row cannot outlive its source and a name cannot be added without one. The source is
cited by file and phrase, never by line number. An address with no row stays unnamed: the db's descriptive names (d3d_swap_present, ...) are NOT API names and are not
used here; nothing is guessed from a neighbour, from the call pattern or from the XDK headers.

    py tools/q/q.py lib sub_82CAB6C8     the XDK label (qxdk) + the API name and its source
    py tools/q/q.py lib --api            every named row
"""
import os
import re

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))

B = 'docs\\native\\d3d\\B_d3d_api.md'
D = 'docs\\native\\d3d\\D_resources.md'
H = 'docs\\native\\HALF2_MAP.md'
P = 'docs\\native\\D3D_LAYER_PLAN.md'
E = 'docs\\research\\s111\\E1THREAD.md'

ROWS = [
    # (address, API name, source file, anchor phrase on the line that also holds the address)
    (0x82CA8B40, 'SetTexture', B, '| SetTexture |'),
    (0x82CAB3C8, 'SetStreamSource', B, 'SetStreamSource (op 14'),
    (0x82CAB570, 'SetIndices', B, 'SetIndices (op 12)'),
    (0x82CAC9A8, 'SetRenderTarget', B, 'SetRenderTarget(i, surf)'),
    (0x82CABCF8, 'SetRenderTarget', D, 'SetRenderTarget `sub_82CABCF8`'),
    (0x82CAC088, 'SetDepthStencil', B, 'SetDepthStencil(surf)'),
    (0x82CAB378, 'GetViewport', B, 'Get/SetViewport'),
    (0x82CABBC8, 'SetViewport', B, 'Get/SetViewport'),
    (0x82CAB960, 'SetViewport', D, 'SetViewport clamped'),
    (0x82CAB280, 'SetScissor', B, 'SetScissor / tiled scissor'),
    (0x82CB0BB8, 'SetVertexShader', B, '| SetVertexShader |'),
    (0x82CB09B0, 'SetPixelShader', B, '| SetPixelShader |'),
    (0x82CB0658, 'SetVertexShaderConstantF', B, '| SetVertexShaderConstantF |'),
    (0x82CB0730, 'SetPixelShaderConstantF', B, '| SetPixelShaderConstantF |'),
    (0x82CB1520, 'BeginVertices', H, '**BeginVertices**'),
    (0x82CB52B8, 'Clear', P, 'Clear `0x82CB52B8`'),
    (0x82CAFB88, 'Resolve', P, 'Resolve `0x82CAFB88`'),
    (0x82CAEA30, 'Resolve', D, 'Resolve `sub_82CAEA30`'),
    (0x82CAB6C8, 'SetGammaRamp', E, "library's SetGammaRamp"),
]
BY_ADDR = {}
for _a, _n, _f, _k in ROWS:
    BY_ADDR.setdefault(_a, []).append((_n, _f, _k))


def lookup(addr):
    """-> [(API name, source file, anchor)] ([] = no doc names it)"""
    return BY_ADDR.get(addr, [])


def lines_for(addr):
    import qblind      # S111 QBLIND: the API names come from our docs, not from the game's code
    if qblind.on():
        return ['  API name: ' + qblind.withheld('the API names of our docs')]
    rows = lookup(addr)
    if not rows:
        return ['  API name: - (no name stated in our code or docs; the db names are descriptions, not API names)']
    out = []
    for n, f, k in rows:
        out.append('  API name: %s   [source: %s, the row "%s"]' % (n, f, k))
    return out


def all_lines():
    import qblind      # S111 QBLIND
    if qblind.on():
        return [qblind.withheld('the API names of our docs')]
    out = ['%-10s %-26s %s' % ('function', 'API name', 'source (file, phrase on the line that holds the address and the name)')]
    for a, n, f, k in sorted(ROWS):
        out.append('sub_%08X %-26s %s, "%s"' % (a, n, f, k))
    out.append('%d named functions; every other function stays unnamed (never guessed)' % len(BY_ADDR))
    return out


def check_sources(root=REPO):
    """-> [problem text]: a source that is missing, or has no line holding both the anchor and the address (as 0xADDR or sub_ADDR)"""
    bad = []
    cache = {}
    for a, n, f, k in ROWS:
        p = os.path.join(root, f)
        if p not in cache:
            try:
                with open(p, encoding='utf-8', errors='replace') as fh:
                    cache[p] = fh.read().split('\n')
            except OSError:
                cache[p] = None
        lines = cache[p]
        if lines is None:
            bad.append('%08X %s: source %s is missing' % (a, n, f))
            continue
        rx = re.compile(r'(?:0x|sub_)%08X\b' % a, re.I)
        if not any(k in ln and rx.search(ln) for ln in lines):
            bad.append('%08X %s: no line of %s holds both "%s" and the address' % (a, n, f, k))
    return bad
