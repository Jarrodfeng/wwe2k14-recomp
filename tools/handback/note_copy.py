r"""S111 LANDCOPY: the game_copy lint (CLAUDE.md hard rule 1) run over a settle note BEFORE land_note.py commits it.

  py -I tools\handback\note_copy.py NOTE [--no-index]      exit 0 = clean, 1 = copied game text found (block named), 2 = could not read

Why: a lane that REMOVES game data from our code quotes the removed lines in a ```current block; the landing then commits the note (a copy
of that text under docs\research\landed_notes\) and the branch's new side. NODENAMES landed the game's names back into the repo that way.
land_note.py calls check_note() and REFUSES the landing (exit 8) naming the block. The fix for the note is the deletion form of note_sites.py
(a ```delete block: line range + sha1, nothing quoted).
What is checked: every ```current / ```new / ```file block (named `site N <path>, current|new|file block, note lines A-B`), then the whole note text
(prose, claims, anything outside the blocks). The checks are game_copy_lint.scan's: a pasted disassembly / decompilation listing (7+ lines) and a run
of 9+ consecutive entries of a game table (the table check needs the player's index; missing = said once, the listing check still runs).
Stdlib only; 0 game runs."""
import os
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
LINT_DIR = os.path.join(os.path.dirname(HERE), "lint")


def _load_lint(use_index):
    """-> (game_copy_lint module, index or None, why-no-index or None, allow rows)"""
    if LINT_DIR not in sys.path:
        sys.path.insert(0, LINT_DIR)
    import game_copy_lint as gl
    allow = gl.load_allow()
    if not use_index:
        return gl, None, "table check off (--no-index)", allow
    try:
        import game_copy_index as gi
        return gl, gi.load(False), None, allow
    except Exception as e:   # noqa: BLE001 (the player's files are missing: listing check only)
        return gl, None, "%s: %s" % (type(e).__name__, e), allow


def check_note(note_text, sites, note_rel, use_index=True):
    """-> (problems [str], notice str|None). A problem names the block and the first words of the hit; the game's text is never repeated beyond that."""
    gl, index, why, allow = _load_lint(use_index)
    probs = []

    def scan_text(label, path, text):
        rows = text.split("\n")
        for line, kind, msg in gl.scan(path, text, set(range(1, len(rows) + 1)), index, allow):
            probs.append("%s: line %d of the block: [%s] %s" % (label, line, kind, msg))

    # the blocks of the sites, named by site and kind
    for s in sites:
        for k, (cur, new) in enumerate(s["edits"], 1):
            scan_text("site %r edit %d, ```current block" % (s["path"], k), s["path"], cur)
            scan_text("site %r edit %d, ```new block" % (s["path"], k), s["path"], new)
        if s["file"] is not None:
            scan_text("site %r, ```file block" % s["path"], s["path"], s["file"].rstrip("\n"))
        if s.get("staged_data"):   # S113 NOTEFILES: a staged new file is committed like a ```file block
            scan_text("site %r, staged file %s" % (s["path"], s.get("staged_src", "")), s["path"],
                      s["staged_data"].decode("utf-8", "replace").replace("\r\n", "\n").rstrip("\n"))
    # the whole note (prose, claims, proof, every block again at its own note lines)
    for line, kind, msg in gl.scan(note_rel, note_text.replace("\r\n", "\n"), set(range(1, note_text.count("\n") + 2)), index, allow):
        probs.append("the note itself (%s), note line %d: [%s] %s" % (note_rel, line, kind, msg))
    # a block hit is also a whole-note hit: both lines stay (the block names WHICH site; the note line says WHERE)
    return probs, ("table check not run: %s" % why if why else None)


def main(argv=None):
    argv = sys.argv[1:] if argv is None else list(argv)
    use_index = "--no-index" not in argv
    args = [x for x in argv if not x.startswith("--")]
    if len(args) != 1:
        print("usage: note_copy.py NOTE [--no-index]")
        return 2
    sys.path.insert(0, HERE)
    import note_sites as ns
    try:
        with open(args[0], "rb") as f:
            text = f.read().decode("utf-8", "replace")
        sites = ns.parse_note(text)
    except ns.NoSites:
        sites = []
    except (OSError, ns.NoteError) as e:
        print("note_copy: cannot read the note: %s" % e)
        return 2
    # S113 NOTEFILES review: staged files are committed like ```file blocks: read them from the staging folder of the checkout the note lives in
    top = subprocess.run(["git", "rev-parse", "--show-toplevel"], cwd=os.path.dirname(os.path.abspath(args[0])), capture_output=True, text=True)
    ns.load_staged(sites, ns.stage_dir_for(args[0], top.stdout.strip() if top.returncode == 0 else os.getcwd()))
    probs, notice = check_note(text, sites, os.path.basename(args[0]), use_index)
    if notice:
        print("note_copy: " + notice)
    for p in probs:
        print("note_copy: COPIED GAME TEXT: " + p)
    print("note_copy: %s" % ("%d hit(s): FAIL" % len(probs) if probs else "no copied game text: OK"))
    return 1 if probs else 0


if __name__ == "__main__":
    sys.exit(main())
