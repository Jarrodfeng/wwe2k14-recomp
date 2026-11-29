r"""Selftest of the class store (S111 OURS100 lane C): py -I tools\q\qoursclass_selftest.py   (exit 0 = every case held; 0 game runs)

A fixture tree in a temp folder (src/renderer_scene, src/renderer, a view/ folder, a .glsl), one function per class, each with its PLANTED TWIN
(the same text with the one thing removed that makes it that class):
  TOOL        a function in view/ ................... twin: the same text in a normal folder = DECIDES-NOSOURCE
  SHADER      a .glsl `main` ........................ (a stage is told by its extension: no twin)
  MIRRORS     a comment `ports sub_82000010` ........ twin: no comment = NOSOURCE
  WATCHES     a body that calls sub_82000020( ....... twin: calls another function = NOSOURCE
  CONSUMES    a guest read (mem.u32) and no signal .. twin: the read inside a signal statement = DECIDES-DATA; with no `mem` = NOSOURCE
  DECIDES-CITED  a comment naming sub_82000030 ...... twin: no comment = NOSOURCE
  PLUMB       no signal, and the twin of a signal-bearing function of the same size
  PREDICATE   a bool helper called inside `if (...)` of a deciding function inherits its class; the twin helper called outside a condition does not
  SAMPLER GUARD  Vulkan sampler setup in src/renderer/ with no literal / compare is PLUMB; the same text outside src/renderer/ is NOSOURCE;
                 the same with a compare (`== 2`) in src/renderer/ counts
Then each rule is switched off with WWE_QOURSCLASS_PLANT (no_cite, no_root, no_predicate, no_guard) in a child run, and the case that rule
guards must FAIL there (the planted twin seen failing). Also: the sites (kinds, roots, cites), the edges (in_cond), the incremental refresh.
"""
import os
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
if HERE not in sys.path:
    sys.path.insert(0, HERE)

FILES = {
    'src/renderer_scene/cases.cpp': '''namespace fxt {
// Ports sub_82000010: the game's own rule.
float PortsRule(float x) {
  float y = x * 0.35f;
  y = y + 1.7f;
  return y;
}
float PortsTwin(float x) {
  float y = x * 0.35f;
  y = y + 1.7f;
  return y;
}
void HookIt(void* ctx) {
  sub_82000020(ctx);
  float k = 0.35f;
  k += 1.5f;
  Log(k);
}
void NoHook(void* ctx) {
  Other(ctx);
  float k = 0.35f;
  k += 1.5f;
  Log(k);
}
unsigned Rd(const unsigned char* base) {
  unsigned a = mem.u32(base);
  unsigned b = mem.u32(base + 4);
  Use(a);
  return a + b;
}
float RdData(const unsigned char* base) {
  float a = mem.f32(base) * 0.35f;
  Use(a);
  Use(a);
  return a;
}
float RdNoRoot(float v) {
  float a = v * 0.35f;
  Use(a);
  Use(a);
  return a;
}
// sub_82000030 hooks the pick and ports its rule.
float Cited(float v) {
  float k = v * 0.35f;
  Use(k);
  Use(k);
  return k;
}
float NotCited(float v) {
  float k = v * 0.35f;
  Use(k);
  Use(k);
  return k;
}
int Add(int a, int b) {
  int c = a + b;
  c += a;
  Use(c);
  return c;
}
bool IsCube(int t) { return t == 3; }
bool IsFlat(int t) { return t == 4; }
float Decide(int t) {
  float s = 0.35f;
  if (IsCube(t)) {
    s += 1.7f;
  }
  return s;
}
float Decide2(int t) {
  float s = 0.35f;
  bool b = IsFlat(t);
  if (b) s += 1.7f;
  return s;
}
bool PickDefine(const Table& vt, const Want& w) {
  if (HasDefine(vt, "FX_SKINNED") != w.skinned) return false;
  Use(w);
  Use(vt);
  return true;
}
bool NameIs(const std::string& effect) {
  if (effect == "yAudience") return true;
  Use(effect);
  Use(effect);
  return false;
}
}  // namespace fxt
''',
    'src/renderer_scene/view/viewer.cpp': '''namespace fxt {
float ViewPick(float x) {
  float k = x * 0.35f;
  k += 1.5f;
  return k;
}
}
''',
    'src/renderer_scene/plainview.cpp': '''namespace fxt {
float ViewPick(float x) {
  float k = x * 0.35f;
  k += 1.5f;
  return k;
}
}
''',
    'src/renderer/shaders/s.glsl': '''void main() {
  gl_Position = vec4(0.35);
  gl_Position.x += 1.5;
  other();
}
''',
    'src/renderer/tex.cpp': '''namespace rdrx {
void MakeSampler(VkDevice dev, int mode) {
  VkSamplerCreateInfo ci{};
  ci.minFilter = mode;
  ci.magFilter = mode;
  vkCreateSampler(dev, &ci, nullptr, &g_s);
}
void MakeSamplerCmp(VkDevice dev, desc d) {
  VkSamplerCreateInfo ci{};
  if (d.min_filter == 2) ci.minFilter = d.min_filter;
  ci.magFilter = d.min_filter;
  vkCreateSampler(dev, &ci, nullptr, &g_s);
}
}
''',
    # S111 OURSCLASSFIX: the guards, with their planted twins (the same text where the guard does not reach)
    'src/renderer_scene/cache.cpp': '''namespace fxt {
void ApplyLast(State& last, const State& s, Sink& sink) {
  if (last.cull != s.cull) sink.CullMode(s.cull), last.cull = s.cull;
  Use(sink);
  Use(s);
}
void ApplyCur(State& cur, const State& s, Sink& sink) {
  if (cur.cull != s.cull) sink.CullMode(s.cull), cur.cull = s.cull;
  Use(sink);
  Use(s);
}
}
''',
    'src/renderer_scene/choose.cpp': '''namespace fxt {
int ChooseEffect(int f, int want) {
  const rdr::fx::Variant& fv = kVariants[f];
  if (fv.skinned != want) return -1;
  Use(fv);
  return f;
}
void LogPick(int f, int g) {
  rdr::Log("[x] picked %s", kVariants[f].name);
  rdr::Log("[x] and %s", kVariants[g].name);
  Use(f);
  Use(g);
}
}
''',
    'src/renderer_scene/switches.cpp': '''namespace fxt {
bool DebugOn() { static const bool on = std::getenv("D3_DEBUG") != nullptr; return on; }
bool PlantOn() { static const bool on = std::getenv("WWE_L10_PLANT") != nullptr; return on; }
float UseSwitches(float s) {
  float k = 0.35f;
  if (DebugOn()) k += 1.7f;
  if (PlantOn()) k += 1.5f;
  return k;
}
}
''',
    'src/renderer_scene/sampler_out.cpp': '''namespace fxt {
void MakeSampler(VkDevice dev, int mode) {
  VkSamplerCreateInfo ci{};
  ci.minFilter = mode;
  ci.magFilter = mode;
  vkCreateSampler(dev, &ci, nullptr, &g_s);
}
}
''',
}

FAILS = []
IN_CHILD = len(sys.argv) > 1 and sys.argv[1] == '--child'


def check(ok, what):
    if not ok:
        FAILS.append(what)
        print('  FAIL %s' % what)


def build(root):
    for rel, text in FILES.items():
        p = os.path.join(root, rel)
        os.makedirs(os.path.dirname(p), exist_ok=True)
        with open(p, 'w', encoding='utf-8', newline='\n') as f:
            f.write(text)


def cls(con, file_part, name):
    rows = [r for r in con.execute('SELECT * FROM fn WHERE name LIKE ? AND file LIKE ?', ('%' + name, '%' + file_part))]
    return (rows[0]['class'], rows[0]['why']) if rows else (None, 'no such function %s' % name)


def cases(con):
    got = lambda f, n: cls(con, f, n)
    check(got('view/viewer.cpp', 'ViewPick')[0] == 'TOOL', 'TOOL: a function in view/ -> %s' % (got('view/viewer.cpp', 'ViewPick'),))
    check(got('plainview.cpp', 'ViewPick')[0] == 'DECIDES-NOSOURCE', 'TOOL twin: the same text outside view/ -> %s' % (got('plainview.cpp', 'ViewPick'),))
    check(got('s.glsl', 'main')[0] == 'SHADER', 'SHADER: a .glsl main -> %s' % (got('s.glsl', 'main'),))
    check(got('cases.cpp', 'PortsRule')[0] == 'MIRRORS', 'MIRRORS: a comment that ports sub_82000010 -> %s' % (got('cases.cpp', 'PortsRule'),))
    check(got('cases.cpp', 'PortsTwin')[0] == 'DECIDES-NOSOURCE', 'MIRRORS twin: no comment -> %s' % (got('cases.cpp', 'PortsTwin'),))
    check(got('cases.cpp', 'HookIt')[0] == 'WATCHES', 'WATCHES: a body that calls sub_82000020 -> %s' % (got('cases.cpp', 'HookIt'),))
    check(got('cases.cpp', 'NoHook')[0] == 'DECIDES-NOSOURCE', 'WATCHES twin: calls another function -> %s' % (got('cases.cpp', 'NoHook'),))
    check(got('cases.cpp', 'Rd')[0] == 'CONSUMES', 'CONSUMES: a guest read, no signal -> %s' % (got('cases.cpp', 'Rd'),))
    check(got('cases.cpp', 'RdData')[0] == 'DECIDES-DATA', 'DATA: the read inside a signal statement -> %s' % (got('cases.cpp', 'RdData'),))
    check(got('cases.cpp', 'RdNoRoot')[0] == 'DECIDES-NOSOURCE', 'DATA twin: no read -> %s' % (got('cases.cpp', 'RdNoRoot'),))
    check(got('cases.cpp', 'Cited')[0] == 'DECIDES-CITED', 'CITED: a comment naming sub_82000030 -> %s' % (got('cases.cpp', 'Cited'),))
    check(got('cases.cpp', 'NotCited')[0] == 'DECIDES-NOSOURCE', 'CITED twin: no comment -> %s' % (got('cases.cpp', 'NotCited'),))
    check(got('cases.cpp', 'Add')[0] == 'PLUMB', 'PLUMB: no signal -> %s' % (got('cases.cpp', 'Add'),))
    check(got('cases.cpp', 'IsCube')[0] == 'DECIDES-NOSOURCE' and got('cases.cpp', 'IsCube')[1].startswith('predicate'),
          'PREDICATE: a bool helper called inside if() inherits -> %s' % (got('cases.cpp', 'IsCube'),))
    check(got('cases.cpp', 'IsFlat')[0] == 'PLUMB', 'PREDICATE twin: called outside a condition stays PLUMB -> %s' % (got('cases.cpp', 'IsFlat'),))
    check(got('src/renderer/tex.cpp', 'MakeSampler')[0] == 'PLUMB', 'SAMPLER GUARD: Vulkan sampler words alone in src/renderer/ -> %s' % (got('src/renderer/tex.cpp', 'MakeSampler'),))
    check(got('sampler_out.cpp', 'MakeSampler')[0] == 'DECIDES-NOSOURCE', 'SAMPLER GUARD twin: same text outside src/renderer/ -> %s' % (got('sampler_out.cpp', 'MakeSampler'),))
    check(got('src/renderer/tex.cpp', 'MakeSamplerCmp')[0] == 'DECIDES-NOSOURCE', 'SAMPLER GUARD twin: a compare in src/renderer/ counts -> %s' % (got('src/renderer/tex.cpp', 'MakeSamplerCmp'),))
    # S111 OURSCLASSFIX: the guards from the labelled readings
    check(got('cache.cpp', 'ApplyLast')[0] == 'PLUMB', 'GUARD last: a last-set-state cache compare and refresh is not a state decision -> %s' % (got('cache.cpp', 'ApplyLast'),))
    check(got('cache.cpp', 'ApplyCur')[0] == 'DECIDES-NOSOURCE', 'GUARD last twin: the same text on a state that is not `last.` is DECIDES-NOSOURCE -> %s' % (got('cache.cpp', 'ApplyCur'),))
    check(got('choose.cpp', 'ChooseEffect')[0] == 'DECIDES-NOSOURCE', 'PAST BUG ChooseEffect: a kVariants[f] table pick stays DECIDES-NOSOURCE -> %s' % (got('choose.cpp', 'ChooseEffect'),))
    ce = [r for r in con.execute("SELECT * FROM site WHERE name LIKE '%ChooseEffect' AND kind = 'pick'")]
    check(ce and 'kVariants[f]' in ce[0]['text'], 'PAST BUG ChooseEffect: its pick site is listed -> %s' % [r['text'] for r in ce])
    check(got('choose.cpp', 'LogPick')[0] == 'PLUMB', 'GUARD log: a Log line that names a variant is not a pick -> %s' % (got('choose.cpp', 'LogPick'),))
    check(got('switches.cpp', 'DebugOn')[0] == 'PLUMB', 'SWITCH: a bool helper that reads a DEBUG env switch does not inherit the predicate rule -> %s' % (got('switches.cpp', 'DebugOn'),))
    check(got('switches.cpp', 'PlantOn')[0] == 'DECIDES-NOSOURCE' and got('switches.cpp', 'PlantOn')[1].startswith('predicate'),
          'SWITCH twin: a planted-twin env switch still inherits -> %s' % (got('switches.cpp', 'PlantOn'),))
    # sites
    kinds = lambda name: {r['kind'] for r in con.execute('SELECT kind FROM site WHERE name LIKE ?', ('%' + name,))}
    check('pick' in kinds('PickDefine'), 'site: a HasDefine test is a pick site -> %s' % kinds('PickDefine'))
    check('namecmp' in kinds('NameIs'), 'site: a compare against a string literal is a namecmp site -> %s' % kinds('NameIs'))
    check('const' in kinds('PortsTwin'), 'site: a float literal is a const site -> %s' % kinds('PortsTwin'))
    rr = [r for r in con.execute("SELECT * FROM site WHERE name LIKE '%RdData' AND kind = 'const'")]
    check(rr and 'mem' in rr[0]['roots'], 'site: the guest read is named as the root -> %s' % [r['roots'] for r in rr])
    cs = [r for r in con.execute("SELECT * FROM site WHERE name LIKE '%Cited' AND kind = 'const'")]
    check(cs and '82000030' in cs[0]['cites'], 'site: the cited site carries the address -> %s' % [r['cites'] for r in cs])
    nc = [r for r in con.execute("SELECT * FROM site WHERE name LIKE '%NotCited' AND kind = 'const'")]
    check(nc and nc[0]['cites'] == '[]', 'site: the twin carries none -> %s' % [r['cites'] for r in nc])
    ed = {(r['callee'], r['in_cond']) for r in con.execute("SELECT * FROM edge WHERE name LIKE '%Decide' OR name LIKE '%Decide2'")}
    check(('IsCube', 1) in ed and ('IsFlat', 0) in ed, 'edge: a call inside if() is in_cond, a call in an initialiser is not -> %s' % sorted(ed))


def main():
    import qoursdb
    root = tempfile.mkdtemp(prefix='qoursclass_selftest_')
    try:
        build(root)
        with qoursdb.opened(root) as (con, info):
            cases(con)
            check(info['scanned'] == len(FILES), 'first build scans every file (%s of %d)' % (info['scanned'], len(FILES)))
        if not IN_CHILD:
            with qoursdb.opened(root) as (con, info):
                check(info['scanned'] == 0, 'second open scans nothing (%s)' % info['scanned'])
            with open(os.path.join(root, 'src/renderer_scene/sampler_out.cpp'), 'a', encoding='utf-8') as f:
                f.write('// touched\n')
            with qoursdb.opened(root) as (con, info):
                check(info['scanned'] == 1, 'one touched file rescans one file (%s)' % info['scanned'])
    finally:
        shutil.rmtree(root, ignore_errors=True)
    return 1 if FAILS else 0


PLANTS = {
    'no_cite': ('CITED', 'CITED: a comment naming sub_82000030'),
    'no_root': ('DATA', 'DATA: the read inside a signal statement'),
    'no_predicate': ('PREDICATE', 'PREDICATE: a bool helper called inside if()'),
    'no_guard': ('SAMPLER GUARD', 'SAMPLER GUARD: Vulkan sampler words alone'),
    'no_unless': ('GUARD', 'GUARD last: a last-set-state cache'),
    'no_switch': ('SWITCH', 'SWITCH: a bool helper that reads a DEBUG env switch'),
}

if __name__ == '__main__':
    if IN_CHILD:
        sys.exit(main())
    rc = main()
    for plant, (_what, marker) in PLANTS.items():
        env = dict(os.environ, WWE_QOURSCLASS_PLANT=plant)
        p = subprocess.run([sys.executable, '-I', os.path.abspath(__file__), '--child'], env=env, capture_output=True, text=True, timeout=300)
        seen = marker in p.stdout and p.returncode != 0
        print('  plant %-13s %s' % (plant, 'seen failing (%s)' % marker if seen else 'NOT SEEN FAILING: the case does not guard that rule'))
        if not seen:
            FAILS.append('plant %s not seen failing' % plant)
    print('qoursclass_selftest: %s' % ('%d case(s) failed' % len(FAILS) if FAILS else 'every case held (classes with their twins, sites, edges, the predicate rule, the sampler guard, the six planted twins seen failing)'))
    sys.exit(1 if FAILS else 0)
