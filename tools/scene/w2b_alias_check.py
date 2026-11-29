"""S103 W2B / S111 NODENAMES: src\\assets\\node_alias.h's kNodeAliasSources (each slot's source string addresses; no name is in the repo) must equal what
tools\\scene\\w2b_alias_table.py --addresses decodes from the player's own image (sub_82BD24C8's table fill), and the C++ reader (out\\tools\\w2b_unit.exe
--dump-aliases, when it is built) must read the same names the decoder reads (tools\\assets\\image_names.py). Needs the MAIN checkout's generated\\ and
out\\harness\\index\\image.bin:
  py -I tools\\scene\\w2b_alias_check.py [--plant swap]     (the plant swaps two `to` addresses of the header text and must fail)
Exit 1 on any difference, an unresolved slot, or a tool failure. A name difference prints its slot numbers only (no name of the game on the console log)."""
import pathlib
import re
import subprocess
import sys

root = pathlib.Path(__file__).resolve().parents[2]
tool = root / 'tools' / 'scene' / 'w2b_alias_table.py'
main = root.parents[2] if root.parent.name in ('worktrees', 'wt') else root   # generated\ and out\ live in the main checkout
ADDR = re.compile(r'\{0x([0-9A-Fa-f]{8})u, 0x([0-9A-Fa-f]{8})u\}')
PAIR = re.compile(r'\{"([^"]*)", "([^"]*)"\}')


def run(args, what):
    r = subprocess.run(args, capture_output=True, text=True, cwd=str(main))
    if r.returncode != 0:
        print('FAIL: %s failed (exit %d): %s %s' % (what, r.returncode, r.stdout[-400:], r.stderr[-400:]))
        sys.exit(1)
    return r.stdout


tool_addr = ADDR.findall(run([sys.executable, '-I', str(tool), '--addresses'], 'the table tool (--addresses)'))
head = (root / 'src' / 'assets' / 'node_alias.h').read_text(encoding='utf-8')
head_addr = ADDR.findall(head)
if '--plant' in sys.argv and len(head_addr) > 12:
    head_addr[0], head_addr[11] = (head_addr[0][0], head_addr[11][1]), (head_addr[11][0], head_addr[0][1])
if tool_addr != head_addr or len(tool_addr) != 42:
    diff = [k for k, (a, b) in enumerate(zip(tool_addr, head_addr)) if a != b]
    print(f'FAIL: node_alias.h kNodeAliasSources differs from the decoded fill ({len(tool_addr)} vs {len(head_addr)} slots; slots {diff[:8]})')
    sys.exit(1)
print(f'ok: node_alias.h kNodeAliasSources equals the decoded fill ({len(tool_addr)} slots)')

exe = next((p for p in (root / 'out' / 'tools' / 'w2b_unit.exe', main / 'out' / 'tools' / 'w2b_unit.exe') if p.exists()), None)
if exe is None:
    print('note: out\\tools\\w2b_unit.exe is not built (tools\\scene\\build_w2b_unit.ps1): the C++ reader was not compared')
    sys.exit(0)
tool_names = PAIR.findall(run([sys.executable, '-I', str(tool)], 'the table tool'))
cpp_names = PAIR.findall(run([str(exe), '--dump-aliases'], 'w2b_unit.exe --dump-aliases'))
if tool_names != cpp_names or len(cpp_names) != 42:
    diff = [k for k, (a, b) in enumerate(zip(tool_names, cpp_names)) if a != b]
    print(f'FAIL: the C++ reader ({exe.name}) read other names than the decoder ({len(cpp_names)} vs {len(tool_names)} pairs; slots {diff[:8]})')
    sys.exit(1)
print(f'ok: the C++ reader ({exe}) reads the decoder\'s {len(cpp_names)} pairs')
