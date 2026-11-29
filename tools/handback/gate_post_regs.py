r"""S111 POSTLINT: the gate of the `post_regs` row (tools\handback\rows\post_regs.toml, gate = "gate_post_regs:gate"): a diff is an input of the lint when it touches a post source (src\post*,
src\renderer_scene\post*, src\scene_live\post*, any `post*` file under src\) or the lint's own files (tools\lint\post_regs_lint.py / post_regs_derive.py / fieldsrc.py / post_regs.json) or
check.py / check_gates.py / check_rows.py (the gate itself changed). The lint reads exactly src\renderer_scene\post_pass.cpp, post_from_record.cpp and src\scene_live\post_settings.h, all of
them under those prefixes. A deleted file is an input too (its absence changes the verdict)."""
import posixpath

SELF = ('tools/handback/check.py', 'tools/handback/check_gates.py', 'tools/handback/check_rows.py', 'tools/handback/gate_post_regs.py')
OWN = ('tools/lint/post_regs_lint.py', 'tools/lint/post_regs_derive.py', 'tools/lint/fieldsrc.py', 'tools/lint/post_regs.json')
CODE_EXT = ('.h', '.hpp', '.cpp', '.cc', '.inc')


def gate(ch):
    for p in sorted(ch.status):
        if p in SELF or p in OWN:
            return p
        if p.startswith('src/') and p.endswith(CODE_EXT) and posixpath.basename(p).startswith('post'):
            return p
    return None
