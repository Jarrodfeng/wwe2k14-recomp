r"""qblind (S111 QBLIND): the ONE switch that makes q print game facts only, for blind accuracy audits.

    py tools\q\q.py --blind VERB ...          (the flag anywhere in the words: q decomp sub_X --blind, q multi --blind "..." "...")
    set WWE_Q_BLIND=1                         (the same for every q call of a shell / an agent run)

Why: a blind audit re-derives a unit from the code before it sees the stored reading. Two auditors found our own labels in q's answers
(READAUDIT-R2: "q range prints db names, and q callers / q fn print claim lines"; READAUDIT-R: an early q decomp showed a fact card). The
per-verb flags (q decomp --raw-names, --facts none on decomp / asm / callers / field) each turned off ONE kind in ONE verb; a verb without them
(range, fn, roads, lib) could not be made blind at all.

What is off under the switch (every one is read through a gate that asks on(), so a verb that reads these sources is blind without knowing it):
  db names / summaries     q.load_db_entries        (decomp's name overlay and db: line, range's db name column, fn's db: lines, the
                                                     name lookups of args / vtable / field / copier / struct, a db name as a FUNC argument)
  lodged claims            q.load_claims            (fn's claim lines, db's claims, the fact card's rows, the claim views)
  fact cards               qfactcard.mode_of        (= --facts none: decomp / asm / callers / field print no card, no notes / when / seams lines)
  docs                     q.docs_mentions, qfact.documented_in   (fn / db: `doc:` and `documented in:` lines; q obj's pages)
  the library              qfact.main               (q fact refuses: its whole answer is our docs / db / claims; q look's fact part)
  claims read from files   qobj.load_all_claims, qfactkey.load_typed   (q obj's claims block, q struct's claim names: q look's object parts)
  roads                    qroads.real, qroads.main (our road table tools\q\roads.toml: fn's roads: line; the roads verb refuses)
  API names from our docs  qlibapi.lines_for / all_lines, and qlib's XDK rows whose evidence IS a db name (rules db / dblow)
Kept (they come from the game's code / image or from a run, not from a reading): the index's own function names (sub_X, the compiler helpers,
xstart), strings, RTTI class names, vtables, edges, constants, the decomp body, the mechanical shape line, coverage `ran in` lines, observed
indirect calls, our midasm hook jump targets (config\*.toml: code that moves control, not a label).

Store builders read the raw sources (q.load_claims(raw=True), q.load_db_entries(raw=True)): a blind call that rebuilds a shared store (the route
index, the feed table) must not write a store with the labels missing.

The switch binds to a q.py process (q.main calls take()); a module imported by another tool (tools\labelling, tools\triage) is never blind, so a
writer cannot drop the db because an audit's environment leaked into it. take() puts WWE_Q_BLIND=1 into the environment, so a q process this one
starts (q look's parts) is blind too. Inside one process the switch stays on once set: `q multi "a" "b --blind" "c"` answers b and c blind; a
per-process cache of a label source is keyed on what the source returned (qfield.fname), so a name cached by "a" is not printed by "b".

A new verb or a new source of our labels: read it through one of the gates above, or ask `qblind.on()` before printing (lane UNITFACTS:
tools\q\qunitfacts.py calls qblind.on()). Selftest: py -I tools\q\qblind_selftest.py [--plant]   (--plant: the gates report off; must exit 1)
"""
import os

ENV = 'WWE_Q_BLIND'
FLAG = '--blind'
_ON = [False]
PLANT = [False]          # selftest only: every gate reports off, so the blind checks must FAIL


def on():
    """True when q prints game facts only (the one question every gate asks)"""
    return _ON[0] and not PLANT[0]


def set_on(v):
    """selftest: switch it on / off in this process (the environment is not touched)"""
    _ON[0] = bool(v)


def take(argv):
    """q.main's first step: -> argv without --blind. The flag (or WWE_Q_BLIND=1) switches blind on for this process and for the q processes it starts."""
    argv = list(argv)
    if FLAG in argv:
        argv = [a for a in argv if a != FLAG]
        os.environ[ENV] = '1'
    if os.environ.get(ENV) == '1':
        _ON[0] = True
    return argv


def withheld(what):
    """the one line a verb prints instead of a label it withholds"""
    return f'(blind: {what} not printed; {FLAG} / {ENV}=1)'
