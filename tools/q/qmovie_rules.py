r"""qmovie_rules (S115 QMOVIE): the GAME's rules of the tron / movie system as code, each with the code address it was read at and its mark.

Sources: docs\systems\video_tron.md blocks B (channels), C (which movie plays), E (stage screens), docs\systems\titantron_ids.md (id spaces), the claims of
the notes TRONPICK / TRONSYNC / TRONLIST (s111) and TRONSLOT (s110), and the listings named on each rule (q decomp). [C] = read in a listing or the data,
[L] = likely (printed as [L] wherever it is applied), [U] = unknown (not applied; printed as an open input). A rule this file cannot apply (a runtime word,
a function not modelled) is printed as such, never guessed.
"""

# ------------------------------------------------------------------------------------------------------------------------------------ constants

# the key -> channel tables of sub_824EC3C0 (CStage::SetupTitan) +1E0..+290 [C]; the created table when the arena id is 200..249 (sub_822A7240 -> sub_822AA2F8) [C]
SHIPPED = {800: -1, 801: 1, 802: 1, 803: 0, 804: 0, 805: 2, 806: 1, 807: 0, 808: 1, 809: 1, 810: -1, 811: -1, 812: -1, 813: -1, 814: -1}
CREATED = {800: -1, 801: 1, 802: -1, 803: 0, 804: 1, 805: -1, 806: 2, 807: 2, 808: 0, 809: -1, 810: -1, 811: 1, 812: 1, 813: 1, 814: 1}
TABLE_AT = 'sub_824EC3C0 +1E0..+290 [C]'

# the event set (S115 QMOVIE2: read from the listings, q decomp sub_8234AE28 / sub_82A9C990) [C]:
#   sub_8234AE28 +10: t < 500 -> the list test; +18: t >= 546 -> the list test; +2C: return 1 (so 500..545); +34: t == 550 -> return 1; +38: sub_82A9C990(t) != 0
#   sub_82A9C990 +14..+E0: 28 words stored on the stack (EVENT_WORDS, in store order); +E4..+FC: t compared with each (loop bound 28 at +FC) -> 1;
#   +10C..+134: else 1 when the runtime word [[[0x839295F0]+8]+48] is > 0 and == t (a runtime choice: not read here, printed as such)
EVENT_RANGE = (500, 546)
EVENT_ONE = 550
EVENT_WORDS = (964, 964, 964, 972, 972, 972, 950, 951, 952, 953, 954, 955, 956, 957, 958, 959, 960, 961, 962, 965, 963, 963, 966, 967, 968, 969, 970, 971)
EVENT_LIST = tuple(sorted(set(EVENT_WORDS)))
EVENT_AT = 'sub_8234AE28 +10 / +18 / +34 (500..545, 550) / sub_82A9C990 +14..+FC (the 28-word list: 950..972) [C]'

# frame sizes of the stock movies per channel (the file header decides at run time: sub_8359AB88 +24..+40 [C]); used only when the arena's own file is absent
CHANNEL_FRAME = {0: (320, 320), 1: (256, 256), 2: (256, 128)}

CHANNELS = [
    dict(ch=0, what='tron (the wrestler\'s titantron, streamed)', files='GAME:\\movies\\titantron\\NNN.bik2 (DLC resolver [0x8392476C] first)',
         opener='sub_8234B038 -> sub_827FAE08 -> sub_822C3350', request='loop 1 (0 for an event tron), hold 0 (opens held on frame 0), alpha 0x00100000 for 500..545 / 550 / 685 / '
         'the event set, key 0', at='sub_8234B038 +70 / +90 / +9C; sub_827FAE08 +40 / +D4 / +DC [C]'),
    dict(ch=1, what='panels (side / pillar / header screens)', files='MVSW/M<id> or MOV/M<arena> (evtmov.pac, memory movie, 256x256)',
         opener='sub_82344548 -> sub_82344420 -> sub_827FB030 -> sub_827FABA0', request='loop 1, hold 1 (plays at open), alpha 0, key 1', at='sub_82344420 +84 / +C0..+D4 [C]'),
    dict(ch=2, what='wall (mini-tron, key 805) / the MOVT arena wipe', files='MVSB/M<mini-tron> or MVAB/M<arena> (256x128); MOVT/M<row byte 5> (640x640 alpha, full-screen wipe)',
         opener='sub_82344420 (wall); sub_82350158 -> sub_82367CF0 -> sub_82367B30 -> sub_827FB150 (wipe)', request='loop 1, hold 1, alpha 0, key 2',
         at='sub_82344420 +C0..+D4; sub_82367B30 +E8..+138, sub_827FB150 +60 [C]'),
    dict(ch=3, what='menus / story (channels 3..5)', files='season\\%04d.bik2, UI movies', opener='sub_827FAFD0, sub_827FB0B8, sub_827FB1E8, sub_827FB280',
         request='per opener', at='callers of sub_827FABA0 (5) / sub_827FAA00 (3) [C]'),
    dict(ch=5, what='entrance UI movie: the name plate MOVN/M<model key + 500> (1280x400 alpha) and the location banner MOVL/M<arena> (1280x280 alpha), 2D',
         files='evtmov2*.pac MOVN, evtmov3.pac MOVL', opener='sub_8232B868 / sub_8232B9B0 -> sub_8232A8E8; sub_82349AF0', request='per opener',
         at='sub_8232B868, sub_8232B9B0, sub_823173F0 [C]'),
    dict(ch=-1, what='grab (no movie: the game\'s own frame, resolved on demand)', files='-', opener='sub_8276A808 (material slot 0 = [[0x8392DD8C]+4], request [0x8392DD90])',
         request='-', at='sub_8276A808, sub_82C27F88 [C]'),
]

LOOKS = ('idle', 'entrance', 'match')


def event_rule(t):
    """sub_8234AE28 as code -> (in the set, why, the code address that decided it) [C]; the runtime word of sub_82A9C990 +10C..+134 is not read"""
    if EVENT_RANGE[0] <= t < EVENT_RANGE[1]:
        return True, 'in 500..545', 'sub_8234AE28 +10 / +18 (500 <= t < 546 -> +2C return 1) [C]'
    if t == EVENT_ONE:
        return True, 'equals 550', 'sub_8234AE28 +34 (t == 550 -> return 1) [C]'
    if t in EVENT_WORDS:
        return True, 'in the 28-word list', 'sub_8234AE28 +38 -> sub_82A9C990 +E4..+FC (word %d of the list stored at +14..+E0) [C]' % EVENT_WORDS.index(t)
    return False, 'not in 500..545 / 550 / the 28-word list (the runtime word [[[0x839295F0]+8]+48] is not read)', \
        'sub_8234AE28 +10 / +18 / +34; sub_82A9C990 +E4..+FC, +10C..+134 (runtime) [C]'


def is_event_tron(t):
    return event_rule(t)[0]


def channel_of(arena_id, key):
    tab = CREATED if 200 <= arena_id <= 249 else SHIPPED
    return tab.get(key, -1)


def tron_file_id(t):
    """sub_822C3350 [C]: the id clamped: below 0 or above 999 -> 999"""
    return t if 0 <= t <= 999 else 999


def a2_of(a):
    """sub_8232B608 +4C..+6C [C]: 21 -> 14, 22 -> 13"""
    return 14 if a == 21 else 13 if a == 22 else a


def is_wrestler_bank(b):
    """sub_82328F00 / sub_82313820 [C]: 1..789 or 10000..14999, or 1820 / 2040 (the sub_82311710 exception is not modelled: printed)"""
    return (1 <= b <= 789) or (10000 <= b <= 14999) or b in (1820, 2040)


def in_800_859(b):
    """sub_82310EF8 [C]: 800..859 except 830, 833, 834, 835 and 855"""
    return 800 <= b <= 859 and b not in (830, 833, 834, 835, 855)


# the fixed panel / wall ids of the two special banks: sub_823150A8 +F4..+124 (1820 -> sub_82314FB8(139), 2040 -> 100; table 106 is not applied:
# sub_82314FB8 +18..+48 passes only the wrestler ranges) and sub_82314990 +10C..+120 (1820 -> 139, 2040 -> 100) [C]
BANK_IDS = {1820: 139, 2040: 100}


# ------------------------------------------------------------------------------------------------------------------------------------ the pick (block C)

def evtmov_index(census_rows):
    """{(tag, id): row} of the evtmov names; the last source (a pack) wins a name several pacs carry [L: pac_path_resolve sub_82C35E30, dlc.md]"""
    out = {}
    for r in census_rows:
        if r['kind'] == 'evtmov':
            out[(r['tag'], r['id'])] = r
    return out


def tron_files(census_rows, t):
    """the tron file rows for id t: DLC packs first (the resolver [0x8392476C], sub_827F3208), then the disc; mods = ours (src\\mods.h), listed apart.
    Two packs with the same id: the resolver takes the FIRST of its 32 pack slots that has the file (sub_827F3208 +18..+58 [C]); which slot a dlc folder
    takes is not read, so the last folder in name order here is [L] (no id is in two packs on the 2026-12-06 files)"""
    rows = [r for r in census_rows if r['kind'] == 'tron' and r['id'] == t]
    dlc = [r for r in rows if r['source'].startswith('dlc')]
    disc = [r for r in rows if r['source'] == 'disc']
    mods = [r for r in rows if r['source'] == 'mod']
    return (dlc[-1] if dlc else disc[0] if disc else None), mods


def pick(m, t106, census_rows, arena, movie, minitron, bank, mode=0, flags=0xF):
    """video_tron.md block C as a function. -> dict(lines [(text, at, mark)], channels {0/1/2: dict(file, loop, rule, at)}, keys {key: dict(on, why, at)})"""
    from qmovie_data import set0_byte, set_bit, arena_row
    L = []
    ev = evtmov_index(census_rows)
    A, A2 = arena, a2_of(arena)
    rec = arena_row(m, A)
    created = 200 <= A <= 249
    L.append(('arena A = %d, A2 = %d (21 -> 14, 22 -> 13)' % (A, A2), 'sub_8232B608 +4C..+6C', 'C'))
    L.append(('arena row %s: byte +24 (stage media) = %s, byte +5 (MOVT) = %s' % (
        'of 200 (ids 200..249 read row 200)' if created else 'of %d' % A, rec['media'] if rec else '?', rec['movt'] if rec else '?'),
        (rec['at'] + '; ' if rec else '') + 'sub_822C3440 +14..+30', 'C' if rec else 'U'))
    E = is_wrestler_bank(bank)
    L.append(('entrant bank B = %d: wrestler E = %s (1..789 / 10000..14999 / 1820 / 2040; the sub_82311710 exception is not modelled)' % (bank, E), 'sub_82328F00, sub_82313820', 'C'))
    media = (bank == 2040 or not in_800_859(bank)) and rec is not None and rec['media'] != 0 and A not in (76, 77, 79)
    L.append(('stage media at all: %s (B outside 800..859 but for 830 / 833..835 / 855, or B == 2040; row byte +24 != 0; A not 76 / 77 / 79; scene kind != 6 assumed)' % media,
              'sub_8232BD60 +84..+BC, +214..+21C; sub_82310EF8; sub_8232B608 +10..+30', 'C'))
    if bank in BANK_IDS:
        L.append(('bank %d: the panel id and the wall id are %d whatever the movie / mini-tron words' % (bank, BANK_IDS[bank]),
                  'sub_823150A8 +F4..+124; sub_82314990 +10C..+120', 'C'))
    ch = {}
    # ---- channel 0
    T = movie
    evt = is_event_tron(T)
    f, mods = tron_files(census_rows, tron_file_id(T))
    s0 = set0_byte(m, T)
    ch[0] = dict(file=('GAME:\\movies\\titantron\\%03d.bik2 [%s, %s]' % (tron_file_id(T), f['source'], f['at'])) if f else 'none: no file %03d.bik2 (the channel stays idle)' % tron_file_id(T),
                 loop=0 if evt else 1, alpha=evt or T == 685,
                 rule='T = %d%s; file = DLC resolver first, else the disc; id clamped 0..999 else 999; loop = 0 for an event tron' % (
                     T, ' (an EVENT tron: the game swaps in a runtime value, sub_8234AED8 +2C..+60; the tron screens go off)' if evt else ''),
                 at='sub_8234B038 +70 / +9C; sub_827FAE08 +40; sub_822C3350 +18..+A4; ' + EVENT_AT,
                 mods=['%s [ours: src\\mods.h OpenRedirect, only with USE MY VIDEOS]' % r['at'] for r in mods],
                 frame=(f['width'], f['height']) if f and f.get('width') else None, fps=f.get('fps') if f else None, frames=f.get('frames') if f else None)
    # ---- channel 1 (panels)
    P = movie
    note106 = ''
    if bank in BANK_IDS:
        P = BANK_IDS[bank]
        note106 = 'bank %d: P = %d, table 106 not applied (sub_823150A8 +F4..+124)' % (bank, P)
    elif movie >= 600:
        hit = [r for r in t106 if len(r['cols']) > 7 and r['cols'][6] == movie]
        if hit:
            P = hit[0]['cols'][7]
            note106 = 'table 106 row %s: %d -> %d (ids >= 600 match on column 6 alone)' % (hit[0]['at'], movie, P)
        else:
            note106 = 'table 106: no column-6 row for %d (id kept)' % movie
    else:
        note106 = 'id < 600: table 106 also tests the model key (not modelled: P = M) [L]'
    b2 = set_bit(m, 2, P)
    # sub_82314AD0(P) [C]: 756 -> 322 at once (+48..+54); MVSW/M<P> resolves -> P; else the model-key fallbacks (key / 100 in 344..362 -> 100 / 107 / 139 /
    # 102 / 343, +94..+180: the model key is not modelled [L]), then 909 when G+18576 != 2 and MVSW/M909 resolves (+184..+1B4), else -1 -> the arena MOV
    # (the story-context 756 of +2C..+40, sub_823136C0, is not modelled). sub_8232B608 +100..+114 then opens MVSW of that id when its path resolves.
    Q, qmark, qwhy = P, 'C', ''
    if P == 756:
        Q, qwhy = 322, 'P 756 -> 322 (sub_82314AD0 +48..+54); '
    elif not ev.get(('MVSW', P)):
        Q, qmark = (909 if mode != 2 and ev.get(('MVSW', 909)) else -1), 'L'
        qwhy = 'no MVSW/M%03d: the model-key fallbacks (not modelled) [L], then %s; ' % (P, 'MVSW/M909 (G+18576 != 2)' if Q == 909 else 'no 909 (%s)' % (
            'G+18576 = 2' if mode == 2 else 'no MVSW/M909'))
    mvsw = ev.get(('MVSW', Q)) if Q >= 0 else None
    mov = ev.get(('MOV', A2))
    if not media:
        ch[1] = dict(file='nothing (no stage media)', rule='the stage media gate is closed', at='sub_8232B608 +10..+30')
    elif E and b2 and mvsw:
        ch[1] = dict(file='MVSW/M%03d [%s]' % (Q, mvsw['at']), rule='%sE and set2[%d] and MVSW/M%03d resolves (%s)' % (qwhy, P, Q, note106),
                     at='sub_8232B608 +C0..+15C; sub_823150A8; sub_82314AD0', mark=qmark)
    elif mov:
        why = 'not a wrestler' if not E else ('set2[%d] = 0' % P if not b2 else '%sno MVSW to open' % qwhy)
        ch[1] = dict(file='MOV/M%03d [%s]' % (A2, mov['at']), rule='%s -> the arena panel movie MOV/M<A2> (no bit test) (%s)' % (why, note106), at='sub_8232B608 +140 (sub_8230FC60(arena, 1))',
                     mark=qmark if E and b2 else 'C')
    else:
        ch[1] = dict(file='nothing: no MOV/M%03d -> the shown keys draw the grab' % A2, rule='no wrestler MVSW and no arena MOV (%s%s)' % (qwhy, note106), at='sub_8232B608 +140; sub_8276A928 fallback',
                     mark=qmark if E and b2 else 'C')
    ch[1].update(loop=1, set2=b2, frame=_frame(ch[1].get('file'), mvsw, mov))
    # ---- channel 2 (wall)
    V = BANK_IDS.get(bank, minitron)
    b1 = set_bit(m, 1, V)
    cena = mode == 2 and V == 139 and A2 != 15
    b4 = set_bit(m, 4, A2)
    mvsb = ev.get(('MVSB', V))
    mvab = ev.get(('MVAB', A2))
    if not media:
        ch[2] = dict(file='nothing (no stage media)', rule='the stage media gate is closed', at='sub_8232B608 +10..+30')
    elif E and b1 and not cena and mvsb:
        ch[2] = dict(file='MVSB/M%03d [%s]' % (V, mvsb['at']), rule='E and set1[%d] and not the 139 gate and MVSB/M%03d resolves' % (V, V), at='sub_8232B608 +184..+1F8; sub_82314990; sub_82311670')
    elif b4 and mvab:
        ch[2] = dict(file='MVAB/M%03d [%s]' % (A2, mvab['at']), rule='set4[%d] (arena bit) and MVAB/M%03d resolves' % (A2, A2), at='sub_8232B608 +194 / +1FC')
    else:
        ch[2] = dict(file='nothing -> the shown keys draw the grab', rule='no wrestler MVSB (E %s, set1[%d] %d%s) and no arena MVAB (set4[%d] %d, file %s)' % (
            E, V, b1, ', Cena gate' if cena else '', A2, b4, 'yes' if mvab else 'no'), at='sub_8232B608 +194..+230; sub_822C31A8 +48 (set 4 = 8 bytes: ids 0..63)')
    ch[2].update(loop=1, set1=b1, set4=b4, frame=_frame(ch[2].get('file'), mvsb, mvab))
    keys = entrance_keys(m, A, T, P, V, flags, ch, ev, bank)
    return dict(lines=L, channels=ch, keys=keys, inputs=dict(arena=A, movie=movie, minitron=minitron, bank=bank, mode=mode, flags=flags, set0=s0))


def _frame(file_text, a, b):
    for r in (a, b):
        if r and file_text and r['name'].split('/')[-1] in file_text and r.get('width'):
            return (r['width'], r['height'])
    return None


def entrance_keys(m, A, T, P, V, flags, ch, ev, bank=None):
    """the entrance pick of the stage keys (sub_8234B180 +70..+248 [C]): {key: dict(on, why, at)}. flags = the entrance flag bits b0..b3 (sub_82316CE8; all 1 unless
    sub_82310118 == 2 [C]), as r27 / r26 / r24 / r28. A bank in 800..859 (sub_82310EF8) takes the early branch +18..+5C: the look reset, the art slots off
    (sub_824EA7F8), the big screen off and 800 on (sub_824EA8B8(stage, 0, 0): 803 in both tables) [C]."""
    from qmovie_data import set0_byte, set_bit
    created = 200 <= A <= 249
    if bank is not None and in_800_859(bank):
        at = 'sub_8234B180 +18..+5C -> sub_824EC268, sub_824EA7F8, sub_824EA8B8(stage, 0, 0)'
        return {800: dict(on=True, why='bank %d in 800..859: the entrance pick shows only 800' % bank, at=at),
                803: dict(on=False, why='bank %d in 800..859: big screen off (every other key off by the look reset)' % bank, at=at)}
    r27, r26, r24, r28 = (flags >> 0) & 1, (flags >> 1) & 1, (flags >> 2) & 1, (flags >> 3) & 1
    out = {}
    on = not is_event_tron(T)
    why_on = 'not an event tron' if on else 'event tron: the tron screens go off'
    if A == 54:
        on = T == 600
        why_on = 'arena 54: on only for tron id 600 (sub_8234B180 +A0..+B0)'
    sheet = set0_byte(m, T) != 0
    big = (808 if sheet else 803) if created else (804 if sheet else 803)
    out[big] = dict(on=on, why='big screen: set0[%d] = %d -> key %d; %s' % (T, set0_byte(m, T), big, why_on), at='sub_8234B180 +8C..+184 -> sub_824EA8B8 +20..+B8')
    out[800] = dict(on=not on, why='key 800 is shown exactly when the big screen is off', at='sub_824EA8B8 +54..+7C')
    # wall (sub_824EA980: r4 = r28, r5 = set1[V] when sub_82314990 != -1)
    w5 = set_bit(m, 1, V)
    wk = (806 + (0 if w5 else 1)) if created else 805
    sw = '; the part switch sub_824E43E0 is taken as 0 (when 1 with the flag on, the key is turned off instead) [L]'
    out[wk] = dict(on=bool(r28), why='wall: entrance flag b3 = %d%s' % (r28, ' (created arena: 806 when set1[%d] else 807%s)' % (V, sw) if created else ''),
                   at='sub_8234B180 +18C..+1B4 -> sub_824EA980', mark='L' if created else 'C')
    # panels: pick_a (r26, r5 = set2[T] && MVSW id != -1), pick_b (r27, same), pick_c (r24, set3[T]) skipped when set3 == 0 and r5 and r24
    s2 = set_bit(m, 2, T)
    s3 = set_bit(m, 3, T)
    r5 = 1 if s2 else 0     # sub_82314AD0 != -1 is assumed when set2 is set (its fallbacks are not modelled) [L]
    if created:
        for k in ((812, 814) if r5 else (811, 813)):
            out[k] = dict(on=bool(r26), why='panels (created): set2[%d] = %d -> %s; entrance flag b1 = %d%s' % (T, s2, '812 / 814' if r5 else '811 / 813', r26, sw),
                          at='sub_824EAA90 +7C..+A4', mark='L')
        kb = 804 if r5 else 801
        out[kb] = dict(on=bool(r27), why='panels (created): pick_b key %d (set2[%d] = %d: subfic / subfe -> 804 when set, 801 when clear); entrance flag b0 = %d%s' % (
            kb, T, s2, r27, sw), at='sub_824EABC0 +44..+5C, +84', mark='L')
    else:
        ka = 802 if r5 else 801
        out[ka] = dict(on=bool(r26), why='panels: set2[%d] = %d -> %d; entrance flag b1 = %d' % (T, s2, ka, r26), at='sub_8234B180 +1D0..+204 -> sub_824EAA90 +B4..+E4')
        kb = 809 if r5 else 808
        out[kb] = dict(on=bool(r27), why='panels: set2[%d] = %d -> %d; entrance flag b0 = %d' % (T, s2, kb, r27), at='sub_8234B180 +214 -> sub_824EABC0 +AC..+D4')
        if not (s3 == 0 and r5 and r24):
            kc = 807 if s3 else 806
            out[kc] = dict(on=bool(r24), why='banner / header: set3[%d] = %d -> %d; entrance flag b2 = %d' % (T, s3, kc, r24), at='sub_8234B180 +21C..+23C -> sub_824EACE0 +54..+7C')
    return out


def look_rows(A, key, ch):
    """per look (idle / entrance / match) the rule that shows the key and what it draws [C unless marked]"""
    created = 200 <= A <= 249
    src = 'the grab' if ch < 0 else 'channel %d (the grab when no movie plays)' % ch
    idle = dict(on=key == 800, why='look reset: every screen node off but 800', at='sub_824EC268 -> sub_824EA678(stage, 0)')
    ent = dict(on=None, why='per the entrant: `q movie pick` (sub_8234B180, then sub_824EA678(stage, 1) and the stage show sub_824EBF48)', at='sub_8234B180 +248; sub_824EBF48')
    # the match look sub_82337190: the look reset (+20 -> sub_824EC268: every key's show bit off but 800 / 810), sub_824EA8B8(stage, 0, 0) (800 on, 803 off), then
    # when sub_82310080 is not in 800..859 (sub_82310EF8) and sub_82310118 != 10: the wall / pick_a / pick_b / pick_c setters with on 1 and set bit 0 -> shipped
    # 805 / 801 / 808 / 806, created 807 / 811 + 813 / 801 / none (each created one unless the part switch sub_824E43E0 is 1) [C]
    on_by_words = (807, 811, 813, 801) if created else (801, 805, 806, 808)
    if key == 800:
        mt = dict(on=True, why='800 on (the grab)', at='sub_82337190 +20..+30')
    elif key in on_by_words:
        mt = dict(on=None, why='on only by sub_82337190\'s two words (sub_82310080 outside 800..859, sub_82310118 != 10; their meaning [U])%s; with no movie playing it '
                  'draws the grab' % (' and the part switch sub_824E43E0 = 0' if created else ''), at='sub_82337190 +34..+8C; sub_8276A928 fallback', mark='U')
    else:
        mt = dict(on=False, why='%d off in the match: the look reset clears its show bit and nothing in the match look sets it again' % key,
                  at='sub_82337190 +20 -> sub_824EC268; +30 sub_824EA8B8(stage, 0, 0)')
    return dict(idle=idle, entrance=ent, match=mt, source=src)


# ------------------------------------------------------------------------------------------------------------------------------------ ids (titantron_ids.md)

CODE_NAMED = {600: 'story tron (sub_8234AED8 +9C)', 756: 'MVSW fallback (sub_82314AD0 +40)', 322: 'MVSW fallback (sub_82314AD0 +54)',
              909: 'MVSW last fallback (sub_82314AD0 +19C)', 999: 'the clamp value (sub_822C3350)', 100: 'MVSW model-key fallback (sub_82314AD0)',
              107: 'MVSW model-key fallback (sub_82314AD0)', 139: 'MVSW model-key fallback / the Cena wall gate (sub_82314AD0, sub_82311670)',
              102: 'MVSW model-key fallback (sub_82314AD0)', 343: 'MVSW model-key fallback (sub_82314AD0)'}
CODE_NAMED_AT = 'titantron_ids.md "Every place a movie id is used" (constants row) [C]'


# ------------------------------------------------------------------------------------------------------------------------------------ screen material (S115 QMOVIE2)

# the stage slot letters -> the slot record byte +8 (record = stage + 1220 + 12 x slot): parser sub_824E8628, jump table 0x824E8948 [C]
# (docs\formats\arena_slot_flags.md "The letter -> record bit map"); a screen key's slot is its key number in the arena's 50001 text
SLOT_BITS8 = (('a', 0x40), ('s', 0x20), ('k', 0x10), ('z', 0x08), ('n', 0x04), ('r', 0x02), ('y', 0x01))


def slot_blend(tokens):
    """the screen slot's blend / depth word: the slot record byte +8 from its 50001 tokens and the draw rule of the stage groups
    (sub_825B9860 group begin = blend, sub_824E7190 = group, sub_824E9E10 = z write) [C, arena_slot_flags.md table]. The mesh record carries no blend /
    depth word: the effect files do not either (effect_techniques.md: set per pass by code)."""
    toks = set((tokens or '').split())
    b8 = 0
    for t, bit in SLOT_BITS8:
        if t in toks:
            b8 |= bit
    mark = 'C'
    if b8 & 0x40:
        group, blend = 2, 'SRC_ALPHA / ONE (code 1), alpha ref 1 GEQUAL'
        if b8 & 0x20:
            mark = 'L'      # both a and s: which group sub_824E7190 takes is not read
    elif b8 & 0x20:
        group, blend = 1, 'SRC_ALPHA / INV_SRC_ALPHA, alpha test GEQUAL 1/255'
    else:
        group, blend = 0, 'SRC_ALPHA / INV_SRC_ALPHA (the group begin sets it for all groups), alpha test GEQUAL 1/255'
    zw = 0 if b8 & 0x08 else 1
    return dict(tokens=' '.join(sorted(toks)), byte8=b8, group=group, blend=blend, zwrite=zw, mark=mark,
                at='slot record +8 (sub_824E8628, letters a 0x40 / s 0x20 / z 0x08); sub_825B9860 (blend), sub_824E7190 (group), '
                   'sub_824E9E10 0x824EA154 (z write 0 for z) [C]')


def mesh_words(me):
    """the screen mesh's material words as read: record +0x8C cull word (bit 0x2 = one-sided: sub_82C04DF0 0x82C0A880), +0x90 technique word
    (sub_82C04DF0 0x82C05AF8), and the vertex ALPHA byte = S0 vertex byte 24 (fetched 25, 26, 27, 24 = R, G, B, A: src\\assets\\vertex_decode.h GameColour) [C]"""
    cmin, cmax = me.get('cmin'), me.get('cmax')
    alpha = [cmin[0], cmax[0]] if cmin and cmax else None
    cull = me.get('cull')
    return dict(cull_word=cull, one_sided=bool(cull & 2) if cull is not None else None, technique=me.get('tech'), alpha=alpha,
                alpha_blends=alpha is not None and alpha[0] < 255,
                at='mesh record (model body +0x14 table, 0xB8 each) +0x8C cull word, +0x90 technique word; S0 vertex +24 = the alpha byte '
                   '(colour bytes 24..27 = A, R, G, B) [C]')
