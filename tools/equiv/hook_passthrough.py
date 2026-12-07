"""S111 EQUIVHOOK: the table of OUR hooks that pass straight through to the game's original under named flags, and the lint of it.

`equiv.py plan / run` refuses a target (or a callee in its closure) that one of our hooks sits on: the test would call our hook, not the game.
A hook whose every path before the call of the original is closed by a cvar the exe can be started with (`--wwe2k14_gfx_menu=false`) runs
the original and nothing else, so such a function is testable when the run passes those flags. This file is the one place that says which
hooks those are. A hook that is not listed is refused as before: there is no blanket bypass.

Each entry: hook address -> where the hook is, `flags` (cvar -> the value the run passes), `early_returns` (how many `return` the hook's text
holds before it calls the original: the answers it gives without the game, all closed by the flags or by state the headless tester run never
sets), `state` (names the hook tests before the call that are not cvars, each with why it is off in a tester run). An entry with `native` is a
native function (src\\native_fn.h WWE2K14_NATIVE_FN): its flags are NATIVE_FLAGS and check_native reads native_fn.h's dispatch instead.
A listed hook is also where a tester STUB on it can answer (S111 EQUIVSAFE review): the game's calls bind to our hook, which has no coverage
prologue; only the original's prologue runs the stub, so a stub on an unlisted hook never answers and the closure refuses it.
The code a hook runs AFTER the original is not linted (the heap hooks' After() logs only in a +dev build with its own switch on).

The lint (`check_entry`, run on the live src text by `allowed` and by equiv_selftest) fails an entry when:
  - the hook is not found in its file, or does not call `__imp__sub_X(ctx, base)`,
  - the cvars the hook reads (REXCVAR_GET) before that call are not exactly the entry's flags (a flag dropped from the entry, or a new cvar the
    hook began to read),
  - a `state` name no longer appears before the call, or the count of `return` before the call changed (a new early answer nobody listed).
Contains nothing from the game.
"""
import os
import re

PLANT = os.environ.get('EQUIV_PLANT', '')   # equiv_selftest's planted fault: the flag comparison skipped

TABLE = {
    # Flow table lookup (menu id, item index -> record): EnsureFlowPatched only while one of the two menu cvars is on, then the original.
    'sub_83424808': {
        'file': 'src\\gfx_menu.h',
        'flags': {'wwe2k14_gfx_menu': 'false', 'wwe2k14_quit_item': 'false'},
        'early_returns': 0,
        'state': {},
    },
    # Text manager GetString: our own ids are answered before the original; every one of those answers is closed as below.
    'sub_822563F8': {
        'file': 'src\\gfx_menu.h',
        'flags': {'wwe2k14_gfx_menu': 'false', 'wwe2k14_quit_item': 'false'},
        'early_returns': 4,
        'state': {
            'music_slots::NameFor': 'answers only when music_slots::Active() (the slot files of a mods folder)',
            'tron_slots::NameFor': 'answers only when tron_slots::Active() (a mods folder is set)',
            'g_music_hint_on': 'null until music_picker.h enables it',
            'g_photo_pause_item': 'false until photo_mode.h sets it from its cvars (default off)',
            'g_ramp_pause_item': 'false until ramp_menu.h sets it from its row (default off)',
        },
    },
    # S111 EQUIVSAFE review: the two CYMem allocators placement_table / flow_build stub (heap_alloc_log.h): the original first, then After(),
    # which returns at once unless a +dev build has --wwe2k14_heap_alloc_log (default false). S113 CPUGROW: between them the overflow retry
    # (cpu_heap_overflow::Retry), closed by --wwe2k14_mem_unbound=false.
    'sub_82C2DCD8': {'file': 'src\\heap_alloc_log.h', 'flags': {'wwe2k14_mem_unbound': 'false'}, 'early_returns': 0, 'state': {}},
    'sub_82C2F5A8': {'file': 'src\\heap_alloc_log.h', 'flags': {'wwe2k14_mem_unbound': 'false'}, 'early_returns': 0, 'state': {}},
    # S113 CPUGROW (cpu_heap_overflow.h): the heap-id read answers an overflow heap only inside a retry; the aligned allocator retries
    # after the original and the two re-cuts free overflow blocks before it, all three closed by --wwe2k14_mem_unbound=false.
    'sub_82C2D8C0': {'file': 'src\\cpu_heap_overflow.h', 'flags': {}, 'early_returns': 1, 'state': {
        'cpu_heap_overflow::t_heap_override': '-1 outside an overflow retry; a retry runs only inside the allocator hooks with --wwe2k14_mem_unbound on'}},
    'sub_82C2F718': {'file': 'src\\cpu_heap_overflow.h', 'flags': {'wwe2k14_mem_unbound': 'false'}, 'early_returns': 0, 'state': {}},
    'sub_82C2EA70': {'file': 'src\\cpu_heap_overflow.h', 'flags': {'wwe2k14_mem_unbound': 'false'}, 'early_returns': 0, 'state': {}},
    'sub_82C2F000': {'file': 'src\\cpu_heap_overflow.h', 'flags': {'wwe2k14_mem_unbound': 'false'}, 'early_returns': 0, 'state': {}},
    # S113 CPUGROW review: the re-cuts' lock walker; the original first, then the release of overflow blocks, which runs only inside a
    # re-cut hook's range (t_release_first, set by the two hooks above only with --wwe2k14_mem_unbound on).
    'sub_82C2DC88': {'file': 'src\\cpu_heap_overflow.h', 'flags': {}, 'early_returns': 0, 'state': {}},
    # S113 TOPEDGE (cpu_heap_topedge.h), game bug fix GBF-4 (always on, no switch): the top-down search; before the original, a heap's
    # empty top cell is kept out of it (its one early answer, 0, when that cell is the heap's only free block). It changes the game only
    # in that state: a heap packed to its last cell, which no tester input lays.
    'sub_82C2F3E0': {'file': 'src\\cpu_heap_topedge.h', 'flags': {}, 'early_returns': 1, 'state': {
        'te::Before': 'true or edits the list only for a heap whose last cell is an empty free block (GBF-4), a state no tester input lays'}},
    # S113 ENTPRE (entrance_preread.h): a row's directory size; the original first, then, at the entrance pre-read's gate only, the slot's
    # buffer grown to the row and the gate's limit register set, closed by --wwe2k14_mem_unbound=false.
    'sub_82C35FC0': {'file': 'src\\entrance_preread.h', 'flags': {'wwe2k14_mem_unbound': 'false'}, 'early_returns': 0, 'state': {}},
    # The game's forward memcpy, a native function (nf\memcpy_fwd.h): with --wwe2k14_nf_all=off its dispatch runs the original only (its
    # kNotifyWrites report around the call is host state: the new renderer's reader).
    'sub_82C79000': {'file': 'src\\nf\\memcpy_fwd.h', 'native': True, 'flags': {'wwe2k14_nf_all': 'off'}, 'early_returns': 0, 'state': {}},
}

# A native function (S111 EQUIVSAFE review): the run passes these flags, and native_fn.h must still hold each rule below (the blanked text).
NATIVE_FLAGS = {'wwe2k14_nf_all': 'off'}
NATIVE_CORE = 'src\\native_fn.h'
NATIVE_RULES = [
    ('WWE2K14_NATIVE_FN hooks with Dispatch<Spec>(ctx, base, __imp__##sub)',
     r'#define\s+WWE2K14_NATIVE_FN\(\s*sub\s*,\s*Spec\s*\)\s*\\\s*REX_EXTERN\(\s*__imp__##sub\s*\);\s*\\\s*REX_HOOK_RAW\(\s*sub\s*\)\s*\{\s*'
     r'::wwe2k14::native_fn::Dispatch<Spec>\(\s*ctx\s*,\s*base\s*,\s*__imp__##sub\s*\);\s*\}'),
    ('DispatchMode: mode off runs the original and returns',
     r'const\s+Mode\s+mode\s*=\s*CachedMode<Spec>\(\);\s*if\s*\(\s*mode\s*==\s*Mode::kOff\s*\)\s*\{\s*original\(\s*ctx\s*,\s*base\s*\);\s*return;\s*\}'),
    ('ModeFromCvar: a non-empty wwe2k14_nf_all overrides the function\'s own mode',
     r'return\s+all\.empty\(\)\s*\?\s*ModeFromText\(\s*own\s*\)\s*:\s*ModeFromText\(\s*all\s*\);'),
    ('ResolveMode: wwe2k14_nf_lean upgrades an off function only while wwe2k14_nf_all is empty',
     r'if\s*\(\s*m\s*==\s*Mode::kOff\s*&&\s*REXCVAR_GET\(\s*wwe2k14_nf_lean\s*\)\s*&&\s*REXCVAR_GET\(\s*wwe2k14_nf_all\s*\)\.empty\(\)\s*\)\s*m\s*=\s*Mode::kLean;'),
]

HOOK_AT = r'\bREX_HOOK_RAW\(\s*%s\s*\)\s*\{'


def _blank_literals(text):
    """The text with comments and string / char literal bodies blanked (same length), so a brace or a word in them never counts."""
    out, i, n = [], 0, len(text)
    while i < n:
        c = text[i]
        if text.startswith('//', i):
            j = text.find('\n', i)
            j = n if j < 0 else j
            out.append(' ' * (j - i))
            i = j
        elif text.startswith('/*', i):
            j = text.find('*/', i)
            j = n if j < 0 else j + 2
            out.append(re.sub(r'[^\n]', ' ', text[i:j]))
            i = j
        elif c in '"\'':
            j = i + 1
            while j < n and text[j] != c:
                j += 2 if text[j] == '\\' else 1
            out.append(c + ' ' * (j - i - 1) + c)
            i = j + 1
        else:
            out.append(c)
            i += 1
    return ''.join(out)


def hook_text(text, fn):
    """(text of the hook's body before its call of the original, whether it calls the original), the body found by brace matching on the
    text with comments and literals blanked; None when the hook is not in `text`."""
    flat = _blank_literals(text)
    m = re.search(HOOK_AT % re.escape(fn), flat)
    if not m:
        return None
    depth, i = 1, m.end()
    while i < len(flat) and depth:
        depth += flat[i] == '{'
        depth -= flat[i] == '}'
        i += 1
    body = flat[m.end():i - 1]
    call = re.search(r'\b__imp__%s\s*\(\s*ctx\s*,\s*base\s*\)' % re.escape(fn), body)
    return (body[:call.start()], True) if call else (body, False)


def module_text(texts, f):
    """The text of a module: its header and, when it has one, the header's hooks part <stem>.hooks.cpp (S115 SPLIT: tools\\compile\\hook_units.py
    moves a header's hooks there; the header keeps its helpers and specs). None when the header is not in the scanned source."""
    text = texts.get(f)
    if text is None or not f.endswith('.h'):
        return text
    part = texts.get(f[:-2] + '.hooks.cpp')
    return text if part is None else text + '\n' + part


def check_native(fn, entry, texts):
    """[] when a native function's entry holds: the file hooks fn with WWE2K14_NATIVE_FN, its spec's mode comes from ModeFromCvar and its
    dispatch is never skipped whole (kSkinSkippable), native_fn.h still holds NATIVE_RULES, and the flags are NATIVE_FLAGS."""
    text, core = module_text(texts, entry['file']), texts.get(NATIVE_CORE)
    if text is None or core is None:
        return [f'{fn}: {entry["file"] if text is None else NATIVE_CORE} is not in the scanned source']
    flat, why = _blank_literals(text), []
    if not re.search(r'\bWWE2K14_NATIVE_FN\(\s*%s\s*,' % re.escape(fn), flat):
        why.append(f'{fn}: no WWE2K14_NATIVE_FN({fn}, ...) in {entry["file"]}')
    if not re.search(r'\bGetMode\(\)\s*\{\s*return\s+native_fn::ModeFromCvar\(', flat):
        why.append(f'{fn}: the spec in {entry["file"]} does not take its mode from native_fn::ModeFromCvar (wwe2k14_nf_all would not close it)')
    if re.search(r'\bkSkinSkippable\b', flat):
        why.append(f'{fn}: the spec in {entry["file"]} has kSkinSkippable (its dispatch may skip the call whole, the original included)')
    cflat = _blank_literals(core)
    why += [f'{fn}: {NATIVE_CORE} no longer holds: {what}' for what, rx in NATIVE_RULES if not re.search(rx, cflat)]
    if PLANT != 'passthrough_ignores_flags' and entry['flags'] != NATIVE_FLAGS:
        why.append(f'{fn}: a native function passes through only with the flags {NATIVE_FLAGS}, the table lists {entry["flags"]}')
    return why


def check_entry(fn, entry, texts):
    """[] when the entry holds against the live hook text, else the reasons it does not."""
    if entry.get('native'):
        return check_native(fn, entry, texts)
    text = module_text(texts, entry['file'])
    if text is None:
        return [f'{fn}: {entry["file"]} is not in the scanned source']
    got = hook_text(text, fn)
    if got is None:
        return [f'{fn}: no REX_HOOK_RAW({fn}) in {entry["file"]}']
    before, calls = got
    why = []
    if not calls:
        why.append(f'{fn}: the hook in {entry["file"]} does not call __imp__{fn}(ctx, base)')
    read = set(re.findall(r'\bREXCVAR_GET\(\s*(\w+)\s*\)', before))
    if PLANT != 'passthrough_ignores_flags' and read != set(entry['flags']):
        why.append(f'{fn}: the hook reads {sorted(read)} before the original, the table lists flags {sorted(entry["flags"])}')
    for name in entry['state']:
        if name.split('::')[-1] not in before:
            why.append(f'{fn}: state name {name} no longer appears before the original')
    rets = len(re.findall(r'\breturn\b', before))
    if rets != entry['early_returns']:
        why.append(f'{fn}: {rets} return before the original, the table says {entry["early_returns"]} (a new early answer: list it or close it)')
    return why


def allowed(hooked, texts, table=None):
    """({sub_X: {cvar: value}} for each hooked function whose table entry holds, {sub_X: reasons} for each listed one that does not)."""
    ok, bad = {}, {}
    for fn, entry in (TABLE if table is None else table).items():
        if fn not in hooked:
            continue
        why = check_entry(fn, entry, texts)
        if why:
            bad[fn] = why
        else:
            ok[fn] = dict(entry['flags'])
    return ok, bad


def merge_flags(per_fn):
    """One {cvar: value} from the flags of every passthrough hook a test reaches; a conflict is an error text (second value)."""
    out = {}
    for fn, flags in sorted(per_fn.items()):
        for k, v in flags.items():
            if out.setdefault(k, v) != v:
                return out, f'{fn} wants {k}={v} but another hook in the closure wants {k}={out[k]}'
    return out, ''
