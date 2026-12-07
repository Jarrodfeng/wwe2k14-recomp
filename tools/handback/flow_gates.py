r"""S111 FLOWWALK: the gate of the `flow_census` row (tools\handback\rows\flow_census.toml): the census lint reads the flow pass, its linear-form helpers, the
listing reader of qx7 and the index builder; a diff that touches none of them (or the lint) cannot change its verdict."""

INPUTS = ('tools/q/qflow_pass.py', 'tools/q/qcomputed.py', 'tools/q/qflow_db.py', 'tools/q/qx7.py', 'tools/q/qflow_agree.py', 'tools/q/qflow_census_lint.py')


def _self(ch):
    """S115 TIPGREEN3: a change of the runner's own files (check_gates.SELF: check.py, check_gates.py, check_rows.py) runs every gated row, these two too."""
    import check_gates
    return check_gates._self(ch)


def flow_census(ch):
    return _self(ch) or next((p for p in INPUTS if p in ch.status), None)


# S111 FLOWCLASS: the `flow_walksound` row (tools\handback\rows\flow_walksound.toml): the walk-soundness lint reads the walk, its targets and class
# modules, the pass (through the planted index) and the planted plant / cases it shares with qflow_selftest
WALK_INPUTS = ('tools/q/qflow.py', 'tools/q/qflow_targets.py', 'tools/q/qflow_class.py', 'tools/q/qflow_class_cases.py', 'tools/q/qflow_selftest.py',
               'tools/q/qflow_pass.py', 'tools/q/qcomputed.py', 'tools/q/qflow_pass_selftest.py', 'tools/q/qflow_walksound_lint.py',
               'tools/q/qflow_walksound_gaps.py', 'tools/q/qflow_entry.py', 'tools/q/qflow_vptr.py')      # S112 FLOWGAPS


def flow_walksound(ch):
    return _self(ch) or next((p for p in WALK_INPUTS if p in ch.status), None)
