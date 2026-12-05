"""S112 CAMBLOCK-A (docs\\research\\s112\\CAMBLOCK.md): the per-view camera block, the build-time rule.

For the effects in CAMERA_PREFIXES (the stage / prop families: yBG_*, yProp_*) the vertex stage's ViewProj and EyePos leave the per-draw
`VertexConstants {..} vc` block and are read from ONE fixed block at set 0 binding 2 instead:

    layout(set = 0, binding = 2, std140) uniform CameraConstants { vec4 ViewProj[4]; vec4 EyePos; } fx_cam;   (80 bytes: ViewProj at 0, EyePos at 64)

A draw carries the offset of its VIEW's block (rdr::DrawOp::cam_constants): the producer of the view pushes it once (the scene front end per
Record call, the stream binder per draw from the game's own rows through the registry's kCam_ table). Every other effect is untouched.

Used by tools\\renderer\\compile_shaders.py (wrapped_source, block_layout, compile_effect, write_registry), tools\\scene\\gen_fx_tables.py (the
field tables), tools\\fview\\reload_effect.py (the live reload's layout json) and tools\\renderer\\camblock_lint.py (the check).
"""
import re

CAMERA_PREFIXES = ('yBG_', 'yProp_')
CAMERA_FIELDS = ('ViewProj', 'EyePos')
CAMERA_SHAPES = {'ViewProj': 4, 'EyePos': 1}       # vec4 count of each member, in the per-draw block and in the camera block
CAMERA_OFFSETS = {'ViewProj': 0, 'EyePos': 64}     # bytes into CameraConstants (std140, vec4 members)
CAMERA_BITS = {'ViewProj': 1, 'EyePos': 2}         # rdr::fx::Variant::camera
CAMERA_BYTES = 80
CAMERA_BLOCK = 'layout(set = 0, binding = 2, std140) uniform CameraConstants { vec4 ViewProj[4]; vec4 EyePos; } fx_cam;'

_VC_BLOCK = re.compile(r'(layout\s*\([^)]*\)\s*uniform\s+VertexConstants\s*\{)(.*?)(\}\s*vc\s*;)', re.S)
_MEMBER = re.compile(r'\bvec4\s+(ViewProj|EyePos)\s*(?:\[\s*(\d+)\s*\])?\s*;')
_USE = re.compile(r'\bvc\s*\.\s*(ViewProj|EyePos)\b')


def opted(effect):
    """True for an effect whose vertex variants read the camera from the per-view block."""
    return effect.startswith(CAMERA_PREFIXES)


def _check_shape(name, count):
    want = CAMERA_SHAPES[name]
    got = int(count) if count else 1
    if got != want:
        raise RuntimeError(f'CAMBLOCK: {name} is declared with {got} vec4s in VertexConstants (the camera block holds {want})')


def rewrite(body):
    """The wrapped vertex text (includes pasted in, comments gone) with ViewProj / EyePos moved out of every `VertexConstants {..} vc` block
    into CameraConstants and every `vc.ViewProj` / `vc.EyePos` read from `fx_cam`. CameraConstants is declared right before EACH such block:
    a family may declare its block in several #if branches (fx_bg.glsl), only one of which is live in a variant."""
    if not _VC_BLOCK.search(body):
        raise RuntimeError('CAMBLOCK: no VertexConstants block named vc')

    def strip(match):
        def drop(member):
            _check_shape(member.group(1), member.group(2))
            return ''
        return CAMERA_BLOCK + '\n' + match.group(1) + _MEMBER.sub(drop, match.group(2)) + match.group(3)
    body = _VC_BLOCK.sub(strip, body)
    return _USE.sub(r'fx_cam.\1', body)


def split_members(members):
    """members = [(name, offset, vec4s)] of a VertexConstants block in declaration order (std140, vec4 members). Returns (the per-draw block's
    members with the camera fields taken out and the rest moved down, its size in bytes, {camera field: camera block offset} of the fields that
    were there)."""
    kept, camera, size = [], {}, 0
    for name, _offset, vec4s in members:
        if name in CAMERA_SHAPES:
            _check_shape(name, vec4s)
            camera[name] = CAMERA_OFFSETS[name]
            continue
        kept.append((name, size, vec4s))
        size += 16 * vec4s
    return kept, size, camera


def split_offsets(offsets, size):
    """compile_shaders.block_layout's (offsets {name: byte offset} in declaration order, size) -> (offsets without the camera fields, the
    smaller size, {camera field: camera block offset})."""
    order = sorted(offsets.items(), key=lambda kv: kv[1])
    members = [(name, off, ((order[i + 1][1] if i + 1 < len(order) else size) - off) // 16) for i, (name, off) in enumerate(order)]
    kept, new_size, camera = split_members(members)
    return {name: off for name, off, _ in kept}, new_size, camera


def bits(camera):
    """The Variant::camera bits of {field: offset}."""
    out = 0
    for name in camera:
        out |= CAMERA_BITS[name]
    return out
