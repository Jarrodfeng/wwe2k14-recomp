r"""qanswer_report (S111 ANSWERWORDS): the REPORT of a note, scored beside its answer by `q answer` (tools\q\qanswer.py). Library only.

Players say "shiny / wet / oily"; a settled note's answer says "sweat map, 4-bit, rounded". A note keeps the report as given in its head (`Report:` / `Question:` /
`Brief:` / `Asked:` / `Symptom:`, the line after the first `# ` title up to the first blank line: MARK). The report is how the bug LOOKED, the answer is the CAUSE.

THE WEIGHTING (qanswer.analyse).  For a note with a [C] answer whose answer does not refute itself (REFUTE_RE: "ruled out", "not the cause", "neither suspect causes it"):
  - the terms of the symptom that the report holds and the scoring passage (title + answer window) does not are REPORT-ONLY terms;
  - they count toward m (the specific terms) and toward c at HALF weight (REPORT_W); the idf mass of a lone STRONG and its solid coverage count them at half too;
  - nothing else changes: the note still needs the cause shape (it always has it), c >= MIN_COV, m >= min(3, ...), and LODGED still needs a second agreeing
    candidate (the passages that scored naming the shared function) or STRONG (c >= 0.90, mass >= 18 with the report-only terms at half). So a report match alone
    never lodges; it lets a note whose ANSWER is in other words qualify and then agree with a claim row on the same game function.
A note whose answer refutes (a suspect ruled out) gets no report terms: its report is the symptom, its answer says the symptom is NOT caused by what it checked.
THE HOLDOUT.  note_cands drops a held-out note (qholdout) before it reads it, so its report goes with it; the batch (qanswer_batch) holds each note out and uses its
own report as the symptom, so a note never answers by its own report.
"""
import re

MARK = re.compile(r'\b(?:Report|Question|Brief|Asked|Symptom)\s*:\s*(.+?)(?:\n\s*\n|\Z)', re.S)
REFUTE_RE = re.compile(r"\b(?:ruled out|rules? out|not the cause|is not (?:a|the) cause|neither (?:\w+ ){0,2}(?:cause[sd]?|is)|does not cause|cannot cause|"
                       r"not what (?:makes|causes)|no code difference|nothing (?:in|of) (?:ours|our code))\b", re.I)
REFUTE_CHARS = 900
REPORT_W = 0.5            # a report-only term counts at half weight


def report_of(lines):
    """the text after Report: / Question: / Brief: / Asked: / Symptom: in a note's head ('' when it has none)"""
    first = next((i for i, ln in enumerate(lines) if ln.startswith('## ')), len(lines))
    m = MARK.search('\n'.join(lines[:first]))
    return re.sub(r'[`*]', '', ' '.join(m.group(1).split())) if m else ''


def refuted(answer):
    return REFUTE_RE.search(str(answer)[:REFUTE_CHARS]) is not None
