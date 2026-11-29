#!/usr/bin/env python3
"""Lint: XSUCCEEDED / XFAILED applied to a Win32-style X_RESULT (X_ERROR_*) value (S111 XSUCCEEDED; the cause of LISTUNIT's lost save list).

  py -I tools\\lint\\xresult_lint.py [--root DIR] [--sdk-report] [--selftest-only]

XSUCCEEDED(s) in the SDK's xtypes.h is the NTSTATUS severity test ((s & 0xC0000000) == 0). An X_ERROR_* code is a plain Win32 number (2, 3, 0x48F,
0x10D2 ...), so XSUCCEEDED is TRUE for every one of them and XFAILED never fires: an X_RESULT is tested `== X_ERROR_SUCCESS`. X_STATUS and X_RESULT are
both `uint32_t`, so the compiler cannot refuse the mix; this lint does.

The producers (functions whose value is an X_ERROR_* code): every function declared `X_RESULT name(` and every function with a `return X_ERROR_*`
line in its body, in the SDK (thirdparty\\rexglue-sdk-src of this checkout or of the main one) and in our src\\ and tools\\, plus
xeRtlNtStatusToDosError (NTSTATUS -> Win32). A use is flagged when the macro's argument
  - holds an X_ERROR_* literal, or calls a producer, or
  - is a bare name whose last assignment above the use (in the same function) calls a producer or holds an X_ERROR_* literal, or that is declared
    `X_RESULT name` there and was not last set from an X_STATUS-declared call (the value decides before the type).
Comments and string literals are stripped first. A line may carry `// xresult-ok: <why>` to accept a use. Our src\\ and tools\\ are checked (exit 1
with file:line per hit); the SDK's own hits are counted on an INFO line (it is not ours to edit: the carried patch is in
docs\\research\\s111\\XSUCCEEDED.md), and --sdk-report lists them (exit 1 when there are any).
The planted twins run first: the ListContent header test before the fix must be caught, the same line after the fix must not."""
import argparse
import os
import re
import subprocess
import sys

EXTS = ('.h', '.hpp', '.cpp', '.cc', '.inc', '.inl')
OURS = ('src', 'tools')
SKIP_DIRS = {'__pycache__', 'node_modules', '.git'}
WIN32_PRODUCERS = {'xeRtlNtStatusToDosError'}   # declared uint32_t; its job is NTSTATUS -> Win32 error

_TOK = re.compile(r'//[^\n]*|/\*.*?(?:\*/|\Z)|"(?:\\.|[^"\\\n])*"|' + r"'(?:\\.|[^'\\\n])*'", re.S)
DECL = re.compile(r'\bX_RESULT\s+(?:\w+::)*(\w+)\s*\(')
STATUS_DECL = re.compile(r'\bX_STATUS\s+(?:\w+::)*(\w+)\s*\(')
DEF_LINE = re.compile(r'^(?!(?:return|if|for|while|switch|else|namespace|using|typedef|struct|class|enum|union|template|case|default)\b)[A-Za-z_][^;(]*?\b(\w+)\s*\(')
RET_ERR = re.compile(r'\breturn\s+X_ERROR_\w+')
USE = re.compile(r'\b(XSUCCEEDED|XFAILED)\s*\(')
CALL = re.compile(r'\b(\w+)\s*\(')
BARE = re.compile(r'^\s*!?\s*(\w+)\s*$')
OK_MARK = 'XRESULTOK'


def _sub(m):
    t = m.group(0)
    if t.startswith('//'):
        return ' %s ' % OK_MARK if 'xresult-ok' in t else ''
    if t.startswith('/*'):
        return re.sub(r'[^\n]', ' ', t)
    return t[0] + t[0]


def strip(text):
    return _TOK.sub(_sub, text)


def producers_of(text):
    """-> names whose value is an X_ERROR_* code in this (stripped) text: `X_RESULT name(` declarations, and the column-0 function that holds a
    `return X_ERROR_*` line (the enclosing definition is the last column-0 line that opens a parameter list)."""
    names = set(DECL.findall(text))
    if 'return X_ERROR_' in text:
        cur = None
        for line in text.split('\n'):
            m = DEF_LINE.match(line)
            if m:
                cur = m.group(1)
            elif line.startswith('}'):
                cur = None
            if cur and RET_ERR.search(line):
                names.add(cur)
    return names


def statuses_of(text):
    """-> names declared `X_STATUS name(` in this (stripped) text."""
    return set(STATUS_DECL.findall(text))


def _arg(text, open_pos):
    """The text between the '(' at open_pos and its matching ')', or None."""
    depth = 0
    for i in range(open_pos, len(text)):
        c = text[i]
        if c == '(':
            depth += 1
        elif c == ')':
            depth -= 1
            if depth == 0:
                return text[open_pos + 1:i]
    return None


def _statement(lines, j):
    """Lines j.. joined up to the first ';' (an assignment spread over several lines)."""
    out = []
    for k in range(j, min(len(lines), j + 12)):
        out.append(lines[k])
        if ';' in lines[k]:
            break
    return ' '.join(out)


def _why_name(lines, i, name, producers, statuses):
    """Why the bare name used on line i holds an X_ERROR_* code, or None. Walks back inside the function (stops at a column-0 '}' or definition).
    The value decides before the type: a local declared X_RESULT whose last value is an X_STATUS call (xboxkrnl_threading LookupNamedObject holds
    GetObjectByName's NTSTATUS in an `X_RESULT result`) is tested right; a local declared X_RESULT whose last value is unknown is flagged."""
    assign = re.compile(r'(?<![\w.>])' + re.escape(name) + r'\s*=(?!=)')
    typed = re.compile(r'\bX_RESULT\s+' + re.escape(name) + r'\b')
    last = typed_at = None
    for j in range(i - 1, max(-1, i - 400), -1):
        line = lines[j]
        if line.startswith('}') or DEF_LINE.match(line):
            if typed.search(line) and typed_at is None:
                typed_at = j   # a parameter declared X_RESULT
            break
        if typed.search(line) and typed_at is None:
            typed_at = j
        if last is None and assign.search(line):
            last = j
    if last is not None:
        rhs = assign.split(_statement(lines, last), 1)[-1]
        if 'X_ERROR_' in rhs:
            return '%s was last set from an X_ERROR_* literal (line %d)' % (name, last + 1)
        calls = CALL.findall(rhs)
        for c in calls:
            if c in producers:
                return '%s was last set from %s(), an X_RESULT producer (line %d)' % (name, c, last + 1)
        if any(c in statuses for c in calls):
            return None   # an NTSTATUS value, whatever the local's declared type
    if typed_at is not None:
        return '%s is declared X_RESULT (line %d)' % (name, typed_at + 1)
    return None


def scan_text(text, producers, statuses=frozenset()):
    """-> [(line, macro, why)] for every XSUCCEEDED / XFAILED use on an X_ERROR_* value."""
    st = strip(text)
    if 'XSUCCEEDED' not in st and 'XFAILED' not in st:
        return []
    lines = st.split('\n')
    hits = []
    for m in USE.finditer(st):
        no = st.count('\n', 0, m.start())
        if OK_MARK in lines[no]:
            continue
        if lines[no].lstrip().startswith('#define'):
            continue   # the macros' own definitions
        arg = _arg(st, m.end() - 1)
        if arg is None:
            continue
        why = None
        if 'X_ERROR_' in arg:
            why = 'the argument holds an X_ERROR_* literal'
        if not why:
            for c in CALL.findall(arg):
                if c in producers:
                    why = 'the argument calls %s(), an X_RESULT producer' % c
                    break
        if not why:
            b = BARE.match(arg)
            if b:
                why = _why_name(lines, no, b.group(1), producers, statuses)
        if why:
            hits.append((no + 1, m.group(1), why))
    return hits


def walk(base):
    for dp, dns, fs in os.walk(base):
        dns[:] = [d for d in dns if d not in SKIP_DIRS]
        for f in fs:
            if f.endswith(EXTS):
                yield os.path.join(dp, f)


def read(p):
    try:
        with open(p, 'rb') as f:
            return f.read().decode('utf-8', errors='replace')
    except OSError:
        return ''


def sdk_root(root):
    p = os.path.join(root, 'thirdparty', 'rexglue-sdk-src')
    if os.path.isdir(p):
        return p
    try:   # a worktree has no thirdparty\: the main checkout's
        r = subprocess.run(['git', '-C', root, 'rev-parse', '--path-format=absolute', '--git-common-dir'], capture_output=True, text=True, timeout=20)
        if r.returncode == 0 and r.stdout.strip():
            p = os.path.join(os.path.dirname(r.stdout.strip()), 'thirdparty', 'rexglue-sdk-src')
            if os.path.isdir(p):
                return p
    except (OSError, subprocess.SubprocessError):
        pass
    return None


def load(files):
    """-> {path: text} for the files that mention X_RESULT / X_STATUS / X_ERROR_ / XSUCCEEDED / XFAILED (the rest cannot matter)."""
    out = {}
    for p in files:
        raw = read(p)
        if 'X_RESULT' in raw or 'X_STATUS' in raw or 'X_ERROR_' in raw or 'XSUCCEEDED' in raw or 'XFAILED' in raw:
            out[p] = raw
    return out


PLANT_DECL = '''X_RESULT ContentManager::ReadContentHeaderFile(const std::string_view file_name, uint64_t xuid,
                                               uint32_t title_id, XContentType content_type,
                                               XCONTENT_AGGREGATE_DATA& data) const {
  if (!std::filesystem::exists(header_file_path)) {
    return X_ERROR_FILE_NOT_FOUND;
  }
  return X_ERROR_SUCCESS;
}
'''
PLANT_BEFORE = '''std::vector<XCONTENT_AGGREGATE_DATA> ContentManager::ListContent(uint32_t device_id, uint64_t xuid,
                                                                XContentType content_type,
                                                                uint32_t title_id) {
  for (const auto& file_info : file_infos) {
    XCONTENT_AGGREGATE_DATA content_data;
    if (XSUCCEEDED(ReadContentHeaderFile(rex::path_to_utf8(file_info.name), xuid, title_id,
                                         content_type, content_data))) {
      result.emplace_back(std::move(content_data));
    }
  }
}
'''
PLANT_AFTER = PLANT_BEFORE.replace('''    if (XSUCCEEDED(ReadContentHeaderFile(rex::path_to_utf8(file_info.name), xuid, title_id,
                                         content_type, content_data))) {''', '''    if (ReadContentHeaderFile(rex::path_to_utf8(file_info.name), xuid, title_id, content_type,
                              content_data) == X_ERROR_SUCCESS) {''')
PLANT_BAD = {
    'keystroke (auto from a producer)': '''X_RESULT InputSystem::GetKeystroke(uint32_t user_index, uint32_t flags, X_INPUT_KEYSTROKE* out);
u32 XamInputGetKeystrokeEx_entry(mapped_u32 user_index_ptr, u32 flags, ppc_ptr_t<X_INPUT_KEYSTROKE> keystroke) {
  auto result = is->GetKeystroke(user_index, flags, keystroke);
  if (XSUCCEEDED(result)) {
    *user_index_ptr = keystroke->user_index;
  }
  return result;
}
''',
    'typed X_RESULT local': '''void f() {
  X_RESULT result = X_ERROR_INVALID_PARAMETER;
  result = Other();
  if (license_mask_ptr && XSUCCEEDED(result)) {
  }
}
''',
    'literal': '''void g() {
  if (XFAILED(X_ERROR_FILE_NOT_FOUND)) {
  }
}
''',
    'multi-line auto': '''X_RESULT ContentManager::GetContentThumbnail(uint64_t xuid, const XCONTENT_AGGREGATE_DATA& data, std::vector<uint8_t>* buffer);
u32 XamContentGetThumbnail_entry(u32 user_index) {
  auto result =
      REX_KERNEL_STATE()->content_manager()->GetContentThumbnail(xuid, content_data, &buffer);
  if (XSUCCEEDED(result)) {
  }
}
''',
    'last set from NTSTATUS -> Win32': '''u32 XamGetOverlappedResult_entry(ppc_ptr_t<XAM_OVERLAPPED> overlapped_ptr, mapped_u32 length_ptr, u32 unknown) {
  uint32_t result;
  if (overlapped_ptr->result != X_ERROR_IO_PENDING) {
    result = overlapped_ptr->result;
  } else {
    result = ev->Wait(3, 1, 0, nullptr);
    if (XSUCCEEDED(result)) {
      result = overlapped_ptr->result;
    } else {
      result = xboxkrnl::xeRtlNtStatusToDosError(result);
    }
  }
  if (XSUCCEEDED(result) && length_ptr) {
  }
  return result;
}
''',
}
PLANT_CLEAN = '''X_STATUS Runtime::Setup(RuntimeConfig config);
X_STATUS ObjectTable::GetObjectByName(const std::string_view name, X_HANDLE* out_handle);
int main() {
  if (const rex::X_STATUS s = runtime->Setup(std::move(config)); XFAILED(s)) return 1;
  if (XFAILED(entry->Open(rex::filesystem::FileAccess::kGenericRead, &file)) || !file) return 0;
  // if (XSUCCEEDED(ReadContentHeaderFile(name, xuid, title_id, type, data))) is the bug
  const char* s = "XSUCCEEDED(X_ERROR_SUCCESS)";
  X_STATUS status = socket->SetOption(level, optname, optval_ptr, optlen);
  return XSUCCEEDED(status) ? 0 : -1;
}
void h() {
  auto result = GetKeystroke(0, 0, nullptr);
  if (XSUCCEEDED(result)) {}  // xresult-ok: planted acceptance marker
}
object_ref<T> LookupNamedObject(KernelState* kernel_state, uint32_t obj_attributes_ptr) {
  X_HANDLE handle = X_INVALID_HANDLE_VALUE;
  X_RESULT result = kernel_state->object_table()->GetObjectByName(name, &handle);
  if (XSUCCEEDED(result)) {
  }
}
#define XSUCCEEDED(s) ((s & 0xC0000000) == 0)
#define XFAILED(s) (!XSUCCEEDED(s))
'''


def selftest():
    prod = producers_of(strip(PLANT_DECL)) | WIN32_PRODUCERS
    if 'ReadContentHeaderFile' not in prod:
        print('FAIL: the planted X_RESULT declaration of ReadContentHeaderFile was not read as a producer (%r)' % sorted(prod))
        return False
    before = scan_text(PLANT_DECL + PLANT_BEFORE, prod)
    if not any(h[1] == 'XSUCCEEDED' and 'ReadContentHeaderFile' in h[2] for h in before):
        print('FAIL: the ListContent header test before the fix (XSUCCEEDED(ReadContentHeaderFile(...))) was not caught: %r' % (before,))
        return False
    after = scan_text(PLANT_DECL + PLANT_AFTER, prod)
    if after or PLANT_AFTER == PLANT_BEFORE:
        print('FAIL: the ListContent header test after the fix (== X_ERROR_SUCCESS) was flagged: %r' % (after,))
        return False
    for name, src in PLANT_BAD.items():
        st = strip(src)
        got = scan_text(src, producers_of(st) | WIN32_PRODUCERS, statuses_of(st))
        if not got:
            print('FAIL: the planted twin %r was not caught' % name)
            return False
        if name.startswith('last set') and [h[0] for h in got] != [13]:
            print('FAIL: the planted twin %r: only the use after the Win32 conversion (line 13) must be caught, got %r' % (name, got))
            return False
    st = strip(PLANT_CLEAN)
    got = scan_text(PLANT_CLEAN, producers_of(st) | WIN32_PRODUCERS | {'GetKeystroke'}, statuses_of(st))
    if got:
        print('FAIL: the clean twin was flagged: %r' % (got,))
        return False
    return True


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--root', default='.')
    ap.add_argument('--sdk-report', action='store_true', help='list the SDK\'s own hits (exit 1 when there are any)')
    ap.add_argument('--selftest-only', action='store_true')
    a = ap.parse_args()
    root = os.path.abspath(a.root)
    if not selftest():
        return 1
    print('PASS: the planted twins (ListContent before the fix, keystroke, typed local, literal, thumbnail, overlapped) are caught; the fixed line and the clean twin (an X_RESULT local holding an X_STATUS call among them) are not')
    if a.selftest_only:
        return 0
    sdk = sdk_root(root)
    if not sdk:
        print('could not run: the SDK source was not found (thirdparty\\rexglue-sdk-src in this checkout or the main one): the producers come from it')
        return 2
    sdk_files = load(p for t in ('include', 'src') for p in walk(os.path.join(sdk, t)))
    our_files = load(p for t in OURS if os.path.isdir(os.path.join(root, t)) for p in walk(os.path.join(root, t)))
    producers, statuses = set(WIN32_PRODUCERS), set()
    for text in list(sdk_files.values()) + list(our_files.values()):
        st = strip(text)
        producers |= producers_of(st)
        statuses |= statuses_of(st)
    if len(producers) < 20:
        print('FAIL: only %d X_RESULT producers read from %s (a lint that reads nothing proves nothing)' % (len(producers), sdk))
        return 1
    sdk_hits = []
    for p, text in sorted(sdk_files.items()):
        for no, mac, why in scan_text(text, producers, statuses):
            sdk_hits.append('%s:%d: %s: %s' % (os.path.relpath(p, sdk).replace(chr(92), '/'), no, mac, why))
    our_hits = []
    for p, text in sorted(our_files.items()):
        for no, mac, why in scan_text(text, producers, statuses):
            our_hits.append('%s:%d: %s: %s' % (os.path.relpath(p, root).replace(chr(92), '/'), no, mac, why))
    if a.sdk_report:
        for h in sdk_hits:
            print('SDK ' + h)
        print('%s: %d XSUCCEEDED / XFAILED use(s) on an X_ERROR_* value (%d producers, %d SDK files read)' % ('FAIL' if sdk_hits else 'PASS', len(sdk_hits), len(producers), len(sdk_files)))
        return 1 if sdk_hits else 0
    print('INFO sdk: %d XSUCCEEDED / XFAILED use(s) on an X_ERROR_* value in the SDK (not ours to edit; list: py -I tools\\lint\\xresult_lint.py --sdk-report)' % len(sdk_hits))
    for h in our_hits:
        print('FAIL ' + h)
    if our_hits:
        print('FAIL: %d XSUCCEEDED / XFAILED use(s) on an X_ERROR_* value in src\\ / tools\\ (test an X_RESULT `== X_ERROR_SUCCESS`; `// xresult-ok: <why>` only if meant)' % len(our_hits))
        return 1
    print('PASS: %d files of src\\ / tools\\ that mention the codes: 0 XSUCCEEDED / XFAILED on an X_ERROR_* value (%d producers, %d X_STATUS functions)' % (len(our_files), len(producers), len(statuses)))
    return 0


if __name__ == '__main__':
    sys.exit(main())
