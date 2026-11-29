r"""S111 FEEDLOC2: the FORWARDER rule of tools\lint\feed_loc_lint.py.

A forwarder is a helper or a named lambda in a q feed scope folder whose body only calls a noting helper (one that takes WWE_FEED_LOC_PARAM) and does
not pass WWE_FEED_LOC_ARG, and which takes no WWE_FEED_LOC_PARAM itself: the recorder then notes EVERY caller at the forwarder's own line, and the
rows of its callers never show as reached (review FEEDLOC: stage_look_probe_hook.h ProbeFloat, the `rd` lambdas of wrestler_hook.h / inputs_core.h,
the `rw` lambdas of ring_recompute_contrib.h). The fix is the pair the macro names: WWE_FEED_LOC_PARAM on the forwarder, WWE_FEED_LOC_ARG on its call.

Only a body of at most one statement counts ("only calls"): a function that does other work around the read is a reader of its own, judged by the
reader rule. Files only the stream build compiles (tools\q\qfeedstream.py) are skipped: the coverage build never compiles them. Used by feed_loc_lint
(`find(files, L, skip)`; L = the feed_loc_lint module, so the two share one definition scanner)."""
import re

CALL = r'(?<![\w.>])(?:[A-Za-z_]\w*::)*%s\s*\('


def noting_names(files, L):
    """(names of every helper / lambda that takes WWE_FEED_LOC_PARAM over all files, {path: names that file defines WITHOUT it}). A call is matched by
    name only, so a file's own plain `Rd` (particle_reader.cpp) shadows the other files' noting `Rd` inside that file (forwarders())."""
    names, plain = set(), {}
    for path, text in files.items():
        t = L.blank_comments(text)
        for rx in (L.DEF, L.LAMBDA):
            for m in rx.finditer(t):
                if m.group('name') in L.KEYWORDS:
                    continue
                if 'WWE_FEED_LOC_PARAM' in m.group('params'):
                    names.add(m.group('name'))
                else:
                    plain.setdefault(path, set()).add(m.group('name'))
    return names, plain


def forwarders(text, L, noting):
    """[(name, line, called)] of the forwarders in one file's text; noting = the noting names visible in this file"""
    t = L.blank_comments(text)
    out, seen = [], set()
    for rx in (L.DEF, L.LAMBDA):
        for m in rx.finditer(t):
            name = m.group('name')
            if name in L.KEYWORDS or m.start() in seen or 'WWE_FEED_LOC_PARAM' in m.group('params'):
                continue
            if rx is L.DEF and re.search(r'(?<![\w.>])%s\b(?!\s*\()' % re.escape(name), t):
                continue   # a function used as a value (`&ReadBase`, a bare `Rd` passed as a ReadWordFn): a function pointer cannot carry the defaulted location parameter, so it stays plain by structure
            body = L.body_of(t, m.end() - 1)
            inner = body[1:-1]
            if 'WWE_FEED_LOC_ARG' in inner or inner.count(';') > 1 or '{' in inner:
                continue
            called = [n for n in sorted(noting) if n != name and re.search(CALL % re.escape(n), inner)]
            if called:
                seen.add(m.start())
                out.append((name, t.count('\n', 0, m.start()) + 1, called[0]))
    return out


def find(files, L, skip=(), allow=()):
    """[finding] over {path: text}; skip = paths the coverage build does not compile"""
    noting_all, plain = noting_names(files, L)
    bad = []
    for path in sorted(files):
        if path.endswith('feed_seen.h') or path in skip or path.endswith('_test.cpp') or not path.startswith(L.FEED_DIRS):
            continue
        for name, line, called in forwarders(files[path], L, noting_all - plain.get(path, set())):
            if (path, name) not in allow:
                bad.append('%s:%d: forwarder %s calls the noting helper %s without WWE_FEED_LOC_ARG (every caller is noted at this line; take WWE_FEED_LOC_PARAM and pass WWE_FEED_LOC_ARG)'
                           % (path, line, name, called))
    return bad


# (what, {path: text}, expected findings, skip)
HELPER = 'inline uint32_t ProbeWord(const uint8_t* b, uint32_t a WWE_FEED_LOC_PARAM) { WWE_FEED_NOTE(a, 4); return 0; }\n'
PLANTS = [
    ('a helper that only calls a noting helper without the arg (ProbeFloat)',
     {'src/scene_live/p.h': HELPER + 'inline float ProbeFloat(const uint8_t* b, uint32_t a) { return std::bit_cast<float>(ProbeWord(b, a)); }\n'}, 1, ()),
    ('a lambda that only calls a noting helper without the arg (rd / rw)',
     {'src/scene_live/p.h': HELPER + 'void F() {\n  const auto rd = [&](uint32_t a, uint32_t& v) { return ProbeWord(nullptr, a) != 0; };\n}\n'}, 1, ()),
    ('twin: the same helper passing WWE_FEED_LOC_PARAM and WWE_FEED_LOC_ARG is clean',
     {'src/scene_live/p.h': HELPER + 'inline float ProbeFloat(const uint8_t* b, uint32_t a WWE_FEED_LOC_PARAM) { return std::bit_cast<float>(ProbeWord(b, a WWE_FEED_LOC_ARG)); }\n'}, 0, ()),
    ('twin: a lambda with the pair is clean',
     {'src/scene_live/p.h': HELPER + 'void F() {\n  const auto rd = [&](uint32_t a, uint32_t& v WWE_FEED_LOC_PARAM) { return ProbeWord(nullptr, a WWE_FEED_LOC_ARG) != 0; };\n}\n'}, 0, ()),
    ('twin: a function that does more than call (two statements) is a reader of its own, not a forwarder',
     {'src/scene_live/p.h': HELPER + 'inline uint32_t Both(const uint8_t* b, uint32_t a) { uint32_t x = ProbeWord(b, a); return x + ProbeWord(b, a + 4); }\n'}, 0, ()),
    ('twin: a function calling something that is not a noting helper is not one',
     {'src/scene_live/p.h': HELPER + 'inline uint32_t Plain(uint32_t a) { return Other(a); }\n'}, 0, ()),
    ('twin: a forwarder in a file only the stream build compiles is skipped',
     {'src/scene_live/p.h': HELPER + 'inline float ProbeFloat(const uint8_t* b, uint32_t a) { return std::bit_cast<float>(ProbeWord(b, a)); }\n'}, 0, ('src/scene_live/p.h',)),
    ('twin: a forwarder outside the feed folders is out of scope',
     {'src/scene_live/p.h': HELPER, 'src/assets/q.h': 'inline float ProbeFloat(const uint8_t* b, uint32_t a) { return std::bit_cast<float>(ProbeWord(b, a)); }\n'}, 0, ()),
    ('twin: a file that defines its own plain ProbeWord shadows the noting one (particle_reader.cpp Rd)',
     {'src/scene_live/p.h': HELPER, 'src/scene_live/q.h': 'inline uint32_t ProbeWord(uint32_t a) { return a; }\ninline float ProbeFloat(uint32_t a) { return std::bit_cast<float>(ProbeWord(a)); }\n'}, 0, ()),
    ('twin: a forwarder whose address is taken (movie_planes_tap.h ReadBase as a ReadFn) cannot carry the parameter and is not one',
     {'src/scene_live/p.h': HELPER + 'inline float ProbeFloat(const uint8_t* b, uint32_t a) { return std::bit_cast<float>(ProbeWord(b, a)); }\nvoid G() { Take(&ProbeFloat); }\n'}, 0, ()),
    ('twin: a forwarder passed bare as a function pointer (light_index_hook.h Rd as a ReadWordFn) is not one',
     {'src/scene_live/p.h': HELPER + 'inline bool Rd(uint32_t a, uint32_t& v) { return ProbeWord(nullptr, a) != 0; }\nvoid G() { Walk(Rd, 1); }\n'}, 0, ()),
    ('twin: a LAMBDA forwarder passed bare to a template is still one (a lambda takes the parameter)',
     {'src/scene_live/p.h': HELPER + 'void G() {\n  const auto rd = [&](uint32_t a, uint32_t& v) { return ProbeWord(nullptr, a) != 0; };\n  Walk(rd, 1);\n}\n'}, 1, ()),
    ('a commented forwarder is not one',
     {'src/scene_live/p.h': HELPER + '// inline float ProbeFloat(const uint8_t* b, uint32_t a) { return ProbeWord(b, a); }\n'}, 0, ()),
]


def selftest(L):
    out = []
    for what, files, want, skip in PLANTS:
        got = len(find(files, L, skip))
        if got != want:
            out.append('forwarder twin "%s": %d finding(s), expected %d' % (what, got, want))
    return out
