r"""PreToolUse hook on Agent|Task: inject the `q brief` pack into a probe / review brief (S111 HOOKS2, MAINSLOW audit fix 1).

Replaces brief_pack_hook.py, which refused a spawn until the main session had made a pack by hand (a guard, and 4.8 min of
foreground pack-making). Now: for subagent_type lane-probe or review-fixbuilder this hook runs
    py tools\q\q.py brief "<the prompt>" --out out\briefs\inject_<stamp>_<hash>.md      (a few seconds)
and answers with hookSpecificOutput.updatedInput = the whole tool_input with the prompt plus one line
    Read the pack first: <repo>\out\briefs\inject_....md
Pass-through, never a block:
  - a prompt that already names an out\briefs\*.md pack, or has a `pack: none (<why>)` line, goes on unchanged;
  - any other agent type, any other tool, an unreadable payload: unchanged;
  - q brief fails or times out: prompt unchanged, one warning line on stderr.
updatedInput REPLACES the whole input, so every other field (subagent_type, description, ...) is copied. 0 game runs.
"""
import concurrent.futures
import hashlib
import json
import os
import re
import subprocess
import sys
import time

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
GATED = ('lane-probe', 'review-fixbuilder')
PACK = re.compile(r'out[\\/]+briefs[\\/]+[^\s"\'`]+\.md', re.I)
WAIVER = re.compile(r'^\s*pack:\s*none\s*\(', re.I | re.M)
PROMPT_CAP = 6000        # the command line is the carrier; Windows allows ~32k
# S111 2026-11-29: the pack is routed from the brief's `symptom:` / `question:` / `bug:` line only. Routing the whole lane brief matched its
# boilerplate ("Lane", "index", "hand back") and pointed two probes at unrelated units; no such line = no pack (a misleading pack costs tokens).
# S112 STAGEBLACK (2026-12-03): a bug brief's `Report:` line (the player's words, which lane-probe puts at the note's head) routes too, with an
# optional parenthesis before the colon ("Report (Jarrod's words): ..."); the first timed fresh bug went out with no pack because only that line held it
QUESTION = re.compile(r'^\s*(?:symptom|question|bug|report)(?:\s*\([^)\n]*\))?\s*:\s*(.+)$', re.I | re.M)
TIMEOUT = 40             # q brief takes ~5 s warm; a cold library rebuild (after doc edits) + the S112 second round (chain, covers, branches)
                         # took 21 s, over the old 15: no pack at all. A band-aid (the structural fix: a library kept warm); the hook's own timeout is 60


def run_brief(prompt, out):
    """Run q brief; return (ok, why). The real runner; the selftest swaps it."""
    q = os.path.join(ROOT, 'tools', 'q', 'q.py')
    try:
        r = subprocess.run([sys.executable, '-I', q, 'brief', prompt[:PROMPT_CAP], '--out', out], cwd=ROOT,
                           capture_output=True, text=True, timeout=TIMEOUT)
    except Exception as e:  # timeout, spawn failure
        return False, type(e).__name__
    if r.returncode != 0 or not os.path.isfile(out):
        return False, 'q brief exit %s' % r.returncode
    return True, ''


def named_block(prompt):
    """S112 PACKPUSH: the facts of everything the brief names (tools\\harness\\pack_named.py); '' on any failure (never blocks a spawn)."""
    try:
        sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
        import pack_named
        return pack_named.block(prompt)
    except Exception as e:
        print('pack_inject_hook: named facts failed (%s)' % type(e).__name__, file=sys.stderr)
        return ''


NAMER = named_block      # the selftest swaps it (the real one runs q)


def decide(payload, runner=run_brief, namer=None):
    """(updatedInput or None, warning). None = pass the call through unchanged."""
    namer = namer or NAMER
    if payload.get('tool_name') not in ('Agent', 'Task'):
        return None, ''
    ti = payload.get('tool_input') or {}
    if (ti.get('subagent_type') or '').strip() not in GATED:
        return None, ''
    prompt = ti.get('prompt') or ''
    if not prompt.strip():
        return None, ''
    # the named-facts block runs beside q brief (both are slow the first time); a blind audit gets none (pack_named.BLIND)
    with concurrent.futures.ThreadPoolExecutor(max_workers=1) as ex:
        fut = ex.submit(namer, prompt)
        new, warn = _routed(ti, prompt, runner)
        named = fut.result()
    if not named:
        return new, warn
    base = new if new is not None else dict(ti)
    base['prompt'] = base['prompt'].rstrip() + '\n\n' + named
    return base, warn


def _routed(ti, prompt, runner):
    """the existing `q brief` routing: (updatedInput or None, warning)"""
    if PACK.search(prompt) or WAIVER.search(prompt):
        return None, ''
    found = [(m.group(0).lstrip().lower().startswith('report'), m.group(1).strip()) for m in QUESTION.finditer(prompt)]
    # S112 CUTSTUTTER (Jarrod: "perhaps my direct quote isn't the route maybe more your interpretation of my report"): the main session's own
    # symptom: / question: / bug: line routes; the player's verbatim Report: line only when there is no such line (its loose words, "similar to
    # the flashes", "players have been reporting", pulled unrelated rows in)
    qs = [t for is_report, t in found if not is_report] or [t for _r, t in found]
    if not qs:
        return None, 'pack_inject_hook: no symptom: / question: line, so no pack (route a question, not a lane brief)'
    ask = ' '.join(qs)
    name = 'inject_%s_%s.md' % (time.strftime('%m%d_%H%M%S'), hashlib.md5(ask.encode('utf-8', 'replace')).hexdigest()[:6])
    out = os.path.join(ROOT, 'out', 'briefs', name)
    ok, why = runner(ask, out)
    if not ok:
        return None, 'pack_inject_hook: q brief failed (%s); the brief goes on without a pack' % why
    new = dict(ti)
    new['prompt'] = prompt.rstrip() + '\n\nRead the pack first: ' + out + '\n'
    return new, ''


def selftest():
    calls = []

    def good(prompt, out):
        calls.append(out)
        return True, ''

    def bad(prompt, out):
        return False, 'planted failure'

    def ag(kind, prompt):
        return {'tool_name': 'Agent', 'tool_input': {'subagent_type': kind, 'prompt': prompt, 'description': 'd'}}

    global NAMER
    NAMER = lambda p: ''                  # the old cases run without the named-facts block
    fails = []
    seen = []

    def good2(prompt, out):
        seen.append(prompt)
        return good(prompt, out)
    u, w = decide(ag('lane-probe', 'Lane X (index work). Hand back in 10 lines.\nsymptom: the desk logo is blank in a created arena\n'), good2)
    if not (u and u['prompt'].count('Read the pack first: ') == 1 and 'out' in u['prompt'] and u['description'] == 'd'
            and u['subagent_type'] == 'lane-probe' and len(calls) == 1 and PACK.search(u['prompt'])):
        fails.append('probe gets a pack line')
    if not seen or 'desk logo' not in seen[-1] or 'Lane' in seen[-1]:
        fails.append('only the symptom line is routed (not the lane boilerplate)')
    seen.clear()
    u, w = decide(ag('lane-probe', 'Lane STAGEBLACK (timed).\n\nReport (Jarrod\'s words, verbatim): "the side screens show as completely black"\n\nNote: x.md'), good2)
    if not u or not seen or 'side screens' not in seen[-1] or 'Lane' in seen[-1] or 'Note' in seen[-1]:
        fails.append('a Report (...): line routes, alone (S112 STAGEBLACK)')
    seen.clear()
    u, w = decide(ag('lane-probe', 'Lane X.\nReport (Jarrod\'s words): "similar to the flashes, players report stutters"\nsymptom: stutter in 30 Years cutscenes\n'), good2)
    if not u or not seen or 'stutter in 30 Years' not in seen[-1] or 'flashes' in seen[-1]:
        fails.append('a symptom: line wins over the Report: line (S112 CUTSTUTTER)')
    u, w = decide(ag('review-fixbuilder', 'review it\nquestion: does the glare star turn per frame?'), good)
    if not u:
        fails.append('review gets a pack line')
    n0 = len(calls)
    u, w = decide(ag('lane-probe', 'Lane Y. settle sub_82001234 and lodge claims.'), good)
    if u is not None or len(calls) != n0 or 'no symptom' not in w:
        fails.append('a brief with no symptom / question line gets no pack')
    n = len(calls)
    u, w = decide(ag('lane-probe', r'Read the pack first: out\briefs\glare_x.md'), good)
    if u is not None or len(calls) != n:
        fails.append('named pack passes through')
    u, w = decide(ag('lane-probe', 'x\npack: none (a pure tool lane)\n'), good)
    if u is not None or len(calls) != n:
        fails.append('waiver passes through')
    u, w = decide(ag('lane-builder', 'build'), good)
    if u is not None or len(calls) != n:
        fails.append('builder passes through')
    u, w = decide({'tool_name': 'Bash', 'tool_input': {'command': 'ls'}}, good)
    if u is not None:
        fails.append('other tool passes through')
    u, w = decide(ag('lane-probe', 'settle it\nsymptom: crowd flickers'), bad)
    if u is not None or 'planted failure' not in w:
        fails.append('q brief failing passes through with a warning')
    # S112 PACKPUSH: the named-facts block rides after the routing; with no symptom line it still goes out; blind gets none
    nm = lambda p: '' if 'BLIND' in p else '== Named facts\n-- unit 1\n'
    u, w = decide(ag('lane-probe', 'Lane Z. units 25960 and 730.'), good, nm)
    if not (u and u['prompt'].rstrip().endswith('-- unit 1') and 'Read the pack first' not in u['prompt']):
        fails.append('named facts without a symptom line')
    u, w = decide(ag('lane-probe', 'Lane Z. units 25960.\nsymptom: the logo is blank'), good, nm)
    if not (u and u['prompt'].count('Read the pack first') == 1 and u['prompt'].rstrip().endswith('-- unit 1')):
        fails.append('named facts after the pack line')
    u, w = decide(ag('lane-probe', 'BLIND audit of unit 25960'), good, nm)
    if u is not None:
        fails.append('blind prompt gets nothing')
    print('pack_inject_hook selftest: %d of 12 ok' % (12 - len(fails)))
    for f in fails:
        print('FAIL', f)
    return 1 if fails else 0


def main():
    if sys.argv[1:2] == ['--selftest']:
        return selftest()
    try:
        payload = json.load(sys.stdin)
        upd, warn = decide(payload)
    except Exception as e:
        print('pack_inject_hook: %s' % e, file=sys.stderr)
        return 0
    if warn:
        print(warn, file=sys.stderr)
    if upd is not None:
        json.dump({'hookSpecificOutput': {'hookEventName': 'PreToolUse', 'permissionDecision': 'allow',
                                          'updatedInput': upd}}, sys.stdout)
    return 0


if __name__ == '__main__':
    sys.exit(main())
