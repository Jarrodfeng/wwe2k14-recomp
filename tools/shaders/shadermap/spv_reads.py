"""SHADERMAP, our side: what one fx.json variant's SPIR-V READS (offline, 0 game runs; our own shaders, nothing game-derived).

  reads(fx_json_path, stage, variant_name) -> {'floats': [register], 'samplers': {slot: {'kind', 'fetches'}}, 'inputs': [location], 'outputs': [location],
                                               'depth': bool, 'kill': bool, 'problems': [text]}
  walk(words, field_of_offset, fields)     the pure SPIR-V walker (what the selftest drives on hand-built modules)

The variant is compiled as compile_shaders.compile_effect does (wrapped_source with NO alpha test and no 16-bit store, then compile_text: glslang + spirv-opt -O,
whose aggressive dead-code elimination already removes what the source never uses), so the alpha test the wrapper adds is not counted as ours (an OpKill here is
the variant's own discard). A register is read when an OpAccessChain into the constant block names it: the block member's Offset decoration -> the field name by the
block layout of the source (compile_shaders.block_layout) -> the fx.json constant's register (+ the element index when it is a literal; the whole array
otherwise). A sampler is read when its OpVariable (set 1, binding = the game's fetch slot, a vertex shader's slot 16 + i) is loaded; `fetches` counts the
OpImageSample* / OpImageFetch / OpImageGather instructions that use it, `in_loop` says one of them sits inside a loop (between an OpLoopMerge and its
merge block: the count is then instructions, not samples made). Inputs / outputs are the Location-decorated variables the code loads / stores."""
import json
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(os.path.dirname(HERE)))
sys.path.insert(0, os.path.join(REPO, 'tools', 'renderer'))

DIMS = {0: '1d', 1: '2d', 2: '3d', 3: 'cube', 4: 'rect', 5: 'buffer'}
OP_LOAD, OP_STORE, OP_ACCESS, OP_INBOUNDS = 61, 62, 65, 66
SAMPLE_OPS = tuple(range(87, 98))            # OpImageSample* 87..94, OpImageFetch 95, OpImageGather 96, OpImageDrefGather 97
KILL_OPS = (252, 4416, 5380)                 # OpKill, OpTerminateInvocation, OpDemoteToHelperInvocation
BUILTIN_FRAG_DEPTH = 22


def instructions(words):
    i = 5
    while i < len(words):
        n = words[i] >> 16
        if n == 0:
            break
        yield words[i] & 0xFFFF, words[i + 1:i + n]
        i += n


def walk(words, field_of_offset, fields):
    """field_of_offset: {byte offset in the constant block: field name}; fields: {field name: (register, count)}."""
    types, consts, var_of, ptr_target = {}, {}, {}, {}
    deco, member_off, builtin, loc, binding, block = {}, {}, set(), {}, {}, set()
    variables = []
    chains = {}       # result id -> (base id, [index ids])
    loads = {}        # result id -> variable id
    reads, stores, samp_use = [], [], {}
    loops, loop_use = [], set()       # the merge blocks of the loops the walk is inside; the sampled images a sample op inside a loop uses
    kill = False
    for op, o in instructions(words):
        if op == 246:                                    # OpLoopMerge (merge block, continue target, control): the loop's blocks follow, its merge block ends it
            loops.append(o[0])                           # (glslang / spirv-opt emit a loop's blocks before its merge block)
        elif op == 248:                                  # OpLabel
            while o[0] in loops:
                loops.remove(o[0])
        elif op == 56:                                   # OpFunctionEnd
            loops = []
        elif op == 71 and o[1] == 11:                    # OpDecorate BuiltIn
            builtin.add((o[0], o[2]))
        elif op == 71 and o[1] == 30:
            loc[o[0]] = o[2]
        elif op == 71 and o[1] == 33:
            binding[o[0]] = o[2]
        elif op == 71 and o[1] == 2:
            block.add(o[0])
        elif op == 72 and o[2] == 35:                    # OpMemberDecorate Offset
            member_off[(o[0], o[1])] = o[3]
        elif op in (19, 22, 23, 24, 25, 26, 27, 28, 29, 30, 32):   # the types we read: struct / int / float / vector / ... / sampled image
            types[o[0]] = (op, o[1:])
        elif op == 43:                                   # OpConstant
            consts[o[1]] = o[2]
        elif op == 59:                                   # OpVariable
            variables.append((o[1], o[0], o[2]))         # (id, pointer type, storage class)
        elif op in (OP_ACCESS, OP_INBOUNDS):
            chains[o[1]] = (o[2], list(o[3:]))
        elif op == OP_LOAD:
            loads[o[1]] = o[2]
        elif op == OP_STORE:
            stores.append(o[0])
        elif op in SAMPLE_OPS:
            samp_use.setdefault(o[2], 0)
            samp_use[o[2]] += 1
            if loops:
                loop_use.add(o[2])
        elif op in KILL_OPS:
            kill = True
    # a type id's pointee: OpTypePointer is op 32: operands (storage class, pointee)
    def pointee(tid):
        t = types.get(tid)
        return t[1][1] if t and t[0] == 32 else None

    def root(i):
        while i in chains or i in loads:
            i = chains[i][0] if i in chains else loads[i]
        return i
    uses = {}
    for r, (base, idx) in chains.items():
        uses.setdefault(root(base), []).append(idx)
    loaded = set(loads.values())
    stored = set(root(s) for s in stores)
    fetch_of = {}
    for sid, n in samp_use.items():
        fetch_of[root(sid)] = fetch_of.get(root(sid), 0) + n
    in_loop = {root(sid) for sid in loop_use}
    floats, samplers, inputs, outputs, depth, unmapped = set(), {}, set(), set(), False, set()
    for vid, ptype, sc in variables:
        target = pointee(ptype)
        if sc == 2 and target in block:                   # the uniform block of constants (set 0)
            members = types.get(target)
            used_all = vid in loaded
            for idx in uses.get(vid, []):
                m = consts.get(idx[0]) if idx else None
                if m is None:
                    used_all = True
                    continue
                off = member_off.get((target, m))
                name = field_of_offset.get(off)
                if name is None or name not in fields:
                    unmapped.add('member %d @%s' % (m, off))
                    continue
                reg, count = fields[name]
                mtype = types.get(members[1][m]) if members and m < len(members[1]) else None
                if mtype and mtype[0] == 28 and len(idx) > 1 and idx[1] in consts:      # OpTypeArray of vec4: element = register + index
                    floats.add(reg + consts[idx[1]])
                elif mtype and mtype[0] == 28:
                    floats.update(range(reg, reg + count))
                else:
                    floats.add(reg)
            if used_all:
                floats.update(r for rg, c in fields.values() for r in range(rg, rg + c))
        elif sc == 0 and vid in binding:                   # a sampler / texture variable
            t = types.get(target)
            while t and t[0] == 28:                        # arrays of samplers
                t = types.get(t[1][0])
            if t and t[0] == 27:                           # OpTypeSampledImage -> its image type
                img = types.get(t[1][0])
                if img and img[0] == 25 and (vid in loaded or vid in uses):
                    samplers[binding[vid]] = {'kind': DIMS.get(img[1][1], '?'), 'fetches': fetch_of.get(vid, 0), 'in_loop': vid in in_loop}
        elif sc == 1 and vid in loc and (vid in loaded or vid in uses):
            inputs.add(loc[vid])
        elif sc == 3:
            if (vid, BUILTIN_FRAG_DEPTH) in builtin and (vid in stored or vid in uses):
                depth = True
            elif vid in loc and (vid in stored):
                outputs.add(loc[vid])
    return {'floats': sorted(floats), 'samplers': samplers, 'inputs': sorted(inputs), 'outputs': sorted(outputs), 'depth': depth, 'kill': kill,
            'problems': (['unmapped constant block members: ' + ', '.join(sorted(unmapped))] if unmapped else [])}


def variant_of(spec, stage, name):
    return next((v for v in spec.get(stage, []) if v.get('name') == name), None)


def reads(fx_json_path, stage, variant_name):
    import compile_shaders as cs
    spec = json.load(open(fx_json_path, encoding='utf-8'))
    v = variant_of(spec, stage, variant_name)
    if v is None:
        raise KeyError('%s has no %s variant %s' % (fx_json_path, stage, variant_name))
    effect = spec['effect']
    defines = list(v.get('defines', []))
    ext, short, block = ('.vert', 'vert', 'VertexConstants') if stage == 'vertex' else ('.frag', 'frag', 'FragmentConstants')
    path = os.path.join(cs.FX, v.get('source', effect) + ext)
    integer = {a['location'] for a in v.get('attributes', []) if a.get('integer')}
    text = cs.wrapped_source(path, short, False, None, integer, defines=defines) if stage == 'vertex' else cs.wrapped_source(path, short, False, v.get('target_16'), defines=defines)
    data = cs.compile_text(text, defines, short)
    words = [int.from_bytes(data[i:i + 4], 'little') for i in range(0, len(data), 4)] if isinstance(data, (bytes, bytearray)) else list(data)
    offsets, _size = cs.block_layout(path, defines, block)
    fields = {c['field']: (int(c['register']), int(c.get('count', 1))) for c in v.get('constants', [])}
    out = walk(words, {off: nm for nm, off in offsets.items()}, fields)
    out['attributes'] = [(a['fetch'], a['location']) for a in v.get('attributes', [])]
    return out
