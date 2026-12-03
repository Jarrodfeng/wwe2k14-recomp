r"""S111 ARMSRC2: the gate of the `mouse_arm` check row (tools\handback\rows\mouse_arm.toml): tools\lint\mouse_arm_lint.py reads src\mouse_*.h,
src\mouse_rules\*_sdk.h and src\touch_*.h (S114 CLEANUP), so a changed header under those names is its input, and the lint itself. Named by
`gate = "mouse_arm_gate:gate"` (check_rows.resolve imports it from tools\handback)."""
import check_gates

LINT = 'tools/lint/mouse_arm_lint.py'


def gate(ch):
    """The first changed path that is an input (a string = RUN the row), None = SKIP."""
    hit = check_gates._self(ch)
    if hit:
        return hit
    if LINT in ch.status:
        return LINT
    for p in sorted(ch.status):
        if (p.startswith('src/mouse_') or p.startswith('src/touch_')) and p.endswith('.h'):
            return p
    return None
