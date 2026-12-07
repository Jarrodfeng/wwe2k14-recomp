r"""S115 LINTBLIND: the text of a CMakeLists.txt without its comments, for the rows that ask whether a build list NAMES a path (tools\handback\check.py check_new_src).

A comment is not a list entry: TIPGREEN115's first run failed because a `#` comment inside WWE2K14_SOURCES named src/assets/view/pick_own.cpp, and check_new_src read
that file as a game unit. strip_comments keeps every command and argument as written and blanks the comments (CMake's own grammar): a line comment `# ...` to the end of the
line and a bracket comment `#[[ ... ]]` / `#[==[ ... ]==]`; a `#` inside a quoted argument "..." (with its \ escapes) or a bracket argument [[ ... ]] is text, not a comment.
Line breaks are kept (a line number still points at the same line). 0 game runs."""
import re

_OPEN_BRACKET = re.compile(r'\[(=*)\[')


def strip_comments(text):
    out, i, n = [], 0, len(text)
    while i < n:
        c = text[i]
        if c == '"':   # a quoted argument: copied whole (a # in it is text)
            j = i + 1
            while j < n and text[j] != '"':
                j += 2 if text[j] == '\\' else 1
            out.append(text[i:j + 1])
            i = j + 1
        elif c == '[' and _OPEN_BRACKET.match(text, i):   # a bracket argument: copied whole
            m = _OPEN_BRACKET.match(text, i)
            close = ']' + m.group(1) + ']'
            j = text.find(close, m.end())
            j = n if j < 0 else j + len(close)
            out.append(text[i:j])
            i = j
        elif c == '#':
            m = _OPEN_BRACKET.match(text, i + 1)
            if m:   # a bracket comment: dropped, its line breaks kept
                close = ']' + m.group(1) + ']'
                j = text.find(close, m.end())
                j = n if j < 0 else j + len(close)
            else:   # a line comment: dropped to the end of the line
                j = text.find('\n', i)
                j = n if j < 0 else j
            out.append('\n' * text.count('\n', i, j))
            i = j
        else:
            out.append(c)
            i += 1
    return ''.join(out)
