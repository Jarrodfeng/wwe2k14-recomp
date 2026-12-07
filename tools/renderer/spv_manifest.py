"""S115 SHADERSOUT: compile_shaders.py's hash manifest, src\\renderer\\shaders\\spv\\spv_manifest.txt.

One line per shader group and per generated file (two branches that change different shaders change different lines):
    tool <sha256>                  the tool identity (below)
    in effect:<name> <sha256>      fx\\<name>.fx.json + every variant's source + every file those include (transitively) + the tool identity
    in plain:<file><suffix> <sha256>   one plain / compute shader (+ its defines) + its includes + the tool identity
    in registry <sha256>           over every group's input hash (fx_registry.h, fx_spv_data.cpp and fx_own_shaders.cpp read them all)
    out <path> <sha256>            a generated file under spv\\ (a .spv: its bytes; text: LF-normalised)
Tool identity: compile_shaders.py, camera_block.py, this file and spv_emit.py (LF-normalised), `--version` of glslangValidator / spirv-opt /
spirv-val, and env FX_T16_DIVISOR (a plant that changes the words). Text inputs are hashed LF-normalised, so a CRLF checkout and an LF one agree.
An include is resolved in every folder glslang could take it from (the including file's own folder, then fx\\, then src\\renderer\\shaders\\):
each existing candidate is hashed (a superset is safe; a miss is not).

compile_shaders --check compares these hashes (no compile when they are equal); --check --full is the old recompile-and-compare of everything.
"""
import hashlib
import json
import os
import re
import subprocess

NAME = 'spv_manifest.txt'
INCLUDE_ANY = re.compile(r'^[ \t]*#[ \t]*include[ \t]+["<]([^">]+)[">]', re.M)
TOOLS = ('glslangValidator.exe', 'spirv-opt.exe', 'spirv-val.exe')


def norm(data):
    return data.replace(b'\r\n', b'\n')


class Inputs:
    def __init__(self, root, source, fx, sdk, tool_files):
        self.root, self.source, self.fx, self.sdk, self.tool_files = root, source, fx, sdk, tool_files
        self._files = {}
        self._identity = None

    def read(self, path):
        if path not in self._files:
            try:
                with open(path, 'rb') as f:
                    self._files[path] = norm(f.read())
            except OSError:
                self._files[path] = None
        return self._files[path]

    def identity(self):
        if self._identity is None:
            h = hashlib.sha256()
            for p in self.tool_files:
                h.update(os.path.basename(p).encode() + b'\x02' + (self.read(p) or b'<missing>') + b'\x01')
            for tool in TOOLS:
                done = subprocess.run([os.path.join(self.sdk, tool), '--version'], capture_output=True, text=True)
                h.update(('%s|%s%s' % (tool, done.stdout, done.stderr)).replace('\r\n', '\n').encode() + b'\x01')
            h.update(('FX_T16_DIVISOR=%s' % os.environ.get('FX_T16_DIVISOR', '')).encode())
            self._identity = h.hexdigest()
        return self._identity

    def closure(self, paths):
        """{path: bytes or None} of the paths and every file they include, transitively (every folder glslang could take an include from)."""
        seen, todo = {}, list(paths)
        while todo:
            p = todo.pop()
            if p in seen:
                continue
            seen[p] = self.read(p)
            if seen[p] is None:
                continue
            for name in INCLUDE_ANY.findall(seen[p].decode('utf-8', errors='replace')):
                for folder in (os.path.dirname(p), self.fx, self.source):
                    c = os.path.normpath(os.path.join(folder, name))
                    if os.path.exists(c) and c not in seen:
                        todo.append(c)
        return seen

    def group_hash(self, key, paths, extra=''):
        h = hashlib.sha256()
        h.update((self.identity() + '\x01' + key + '\x01' + extra + '\x01').encode())
        files = self.closure(paths)
        for p in sorted(files, key=lambda x: os.path.relpath(x, self.root).replace('\\', '/')):
            h.update(os.path.relpath(p, self.root).replace('\\', '/').encode() + b'\x02')
            h.update(files[p] if files[p] is not None else b'<missing>')
            h.update(b'\x01')
        return h.hexdigest()

    def effect(self, json_path):
        """('effect:<name>', hash): the fx.json and every source its variants name (a variant may reuse another effect's shader)."""
        raw = self.read(json_path)
        paths = [json_path]
        try:
            spec = json.loads(raw.decode('utf-8'))
            effect = spec['effect']
            for stage, ext in (('vertex', '.vert'), ('fragment', '.frag')):
                for v in spec.get(stage, []):
                    paths.append(os.path.join(self.fx, v.get('source', effect) + ext))
        except (ValueError, KeyError, AttributeError):
            pass   # an unreadable fx.json still hashes (its bytes): compile_effect reports it
        return effect_key(json_path), self.group_hash(effect_key(json_path), sorted(set(paths)))

    def plain(self, job):
        path, defines, suffix = job
        key = plain_key(job)
        return key, self.group_hash(key, [path], '\x00'.join(defines))

    def all(self, effects, plain_jobs):
        out = dict(self.effect(p) for p in effects)
        out.update(self.plain(j) for j in plain_jobs)
        h = hashlib.sha256()
        for k in sorted(out):
            h.update(('%s %s\n' % (k, out[k])).encode())
        out['registry'] = h.hexdigest()
        return out


def effect_key(json_path):
    return 'effect:' + os.path.basename(json_path)[:-len('.fx.json')]


def plain_key(job):
    return 'plain:' + os.path.basename(job[0]) + job[2]


def out_hash(out_dir, rel):
    try:
        with open(os.path.join(out_dir, *rel.split('/')), 'rb') as f:
            data = f.read()
    except OSError:
        return None
    return hashlib.sha256(data if rel.endswith('.spv') else norm(data)).hexdigest()


def embedded_on_disk(out_dir):
    """Every fx_<effect>/<symbol>.spv under spv\\ (repo-relative to spv\\, forward slashes)."""
    out = []
    for d in sorted(os.listdir(out_dir)):
        full = os.path.join(out_dir, d)
        if d.startswith('fx_') and os.path.isdir(full):
            out += ['%s/%s' % (d, f) for f in sorted(os.listdir(full)) if f.endswith('.spv')]
    return out


def read(out_dir):
    """(tool, {group: hash}, {path: hash}) of the committed manifest; empty when there is none."""
    ins, outs, tool = {}, {}, None
    try:
        lines = open(os.path.join(out_dir, NAME), encoding='utf-8').read().splitlines()
    except OSError:
        return None, ins, outs
    for line in lines:
        parts = line.split()
        if len(parts) == 2 and parts[0] == 'tool':
            tool = parts[1]
        elif len(parts) == 3 and parts[0] == 'in':
            ins[parts[1]] = parts[2]
        elif len(parts) == 3 and parts[0] == 'out':
            outs[parts[1]] = parts[2]
    return tool, ins, outs


def text(identity, ins, out_dir, out_paths):
    lines = ['# Generated by tools\\renderer\\compile_shaders.py (S115 SHADERSOUT; tools\\renderer\\spv_manifest.py says what each line hashes). Do not edit: run compile_shaders.',
             'tool %s' % identity]
    lines += ['in %s %s' % (k, ins[k]) for k in sorted(ins)]
    lines += ['out %s %s' % (p, out_hash(out_dir, p)) for p in sorted(set(out_paths))]
    return '\n'.join(lines) + '\n'
