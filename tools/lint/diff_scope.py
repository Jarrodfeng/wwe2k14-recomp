r"""S111 RULE1LINT: which lines a change ADDS, for the lints that judge only what a diff adds (game_copy_lint.py, twin_lint.py).

    scope = Scope(root, base=None, tree=None, staged=False)
    scope.added()          -> {path: sorted line numbers added}      (a text file; a deleted file is not listed)
    scope.text(path)       -> the file's text as the change leaves it (None when unreadable)
    scope.tracked(prefixes)-> every tracked path under the prefixes (the --all sweep)

  base only          the working tree against BASE (untracked, not ignored files count as wholly added) - how check.py runs a lint
  base + tree REV    the commit REV against BASE (the files are read with `git show REV:path`; no working tree is looked at)
  staged             the index against HEAD (`git diff --cached`)
  blobs              [(REV, path)]: the whole file at REV counts as added (a proof of one named file at one commit)
0 game runs; reads git only."""
import os
import re
import subprocess

HUNK = re.compile(r'^@@ -\d+(?:,\d+)? \+(\d+)(?:,(\d+))? @@')


class ScopeError(RuntimeError):
    pass


def _git(root, *args):
    r = subprocess.run(['git', '-C', root] + list(args), capture_output=True, timeout=120)
    if r.returncode != 0:
        raise ScopeError('git %s: exit %d: %s' % (' '.join(args[:3]), r.returncode, r.stderr.decode('utf-8', 'replace').strip()[:300]))
    return r.stdout.decode('utf-8', 'replace')


def parse_added(diff_text):
    """{path: [added line numbers]} from `git diff -U0 --no-renames` text (a deleted file has no `+++ b/` path and is dropped)."""
    out, cur = {}, None
    for ln in diff_text.splitlines():
        if ln.startswith('+++ '):
            cur = ln[6:].strip() if ln.startswith('+++ b/') else None
            if cur is not None:
                out.setdefault(cur, [])
            continue
        m = HUNK.match(ln)
        if m and cur is not None:
            start, cnt = int(m.group(1)), int(m.group(2)) if m.group(2) is not None else 1
            out[cur].extend(range(start, start + cnt))
    return out


class Scope:
    def __init__(self, root, base=None, tree=None, staged=False, blobs=None):
        self.root, self.base, self.tree, self.staged, self.blobs = root, base, tree, staged, list(blobs or [])
        self._read = {}

    def added(self):
        out = {}
        if self.blobs:
            for rev, p in self.blobs:
                t = self.text(p, rev)
                if t is not None:
                    out[p] = list(range(1, len(t.splitlines()) + 1))
            return out
        if self.staged:
            out = parse_added(_git(self.root, 'diff', '--cached', '-U0', '--no-renames', '--no-color'))
        elif self.tree:
            out = parse_added(_git(self.root, 'diff', '-U0', '--no-renames', '--no-color', self.base or 'HEAD', self.tree))
        else:
            out = parse_added(_git(self.root, 'diff', '-U0', '--no-renames', '--no-color', self.base or 'HEAD'))
            for p in _git(self.root, 'ls-files', '--others', '--exclude-standard').splitlines():
                p = p.strip().replace('\\', '/')
                if p and p not in out:
                    t = self.text(p)
                    out[p] = list(range(1, len(t.splitlines()) + 1)) if t is not None else []
        return {p: sorted(set(v)) for p, v in out.items() if v}

    def text(self, path, rev=None):
        key = (path, rev)
        if key in self._read:
            return self._read[key]
        rev = rev or self.tree
        t = None
        try:
            if self.staged and not rev:
                t = _git(self.root, 'show', ':' + path)
            elif rev:
                t = _git(self.root, 'show', '%s:%s' % (rev, path))
            else:
                with open(os.path.join(self.root, path), 'rb') as f:
                    t = f.read().decode('utf-8', 'replace')
        except (OSError, ScopeError):
            t = None
        self._read[key] = t
        return t

    def tracked(self, prefixes):
        rev = self.tree or ('HEAD' if self.staged else None)
        args = ['ls-tree', '-r', '--name-only', rev] if rev else ['ls-files']
        return [p.replace('\\', '/') for p in _git(self.root, *args).splitlines() if p.replace('\\', '/').startswith(tuple(prefixes))]
