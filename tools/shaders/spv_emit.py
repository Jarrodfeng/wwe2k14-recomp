"""The one embed form of our own SPIR-V arrays in a data unit (S110 SPIRVDATA, S115 SHADERSOUT; the S105 pattern of src\\renderer\\shaders\\spv).

tools\\renderer\\compile_shaders.py writes src\\renderer\\shaders\\spv\\fx_spv_data.cpp with `embed_lines` and `UNIT_PRAGMAS`: each array is the
#embed of its binary <symbol>.spv (the bytes glslang wrote, little-endian words; no hex text) under PREFIX + the symbol, the header's
symbol an alias of it, and a size check. The C++ compiler parses no word. (S115 DEADSWAP: the scene / post SPIR-V folders this module
also wrote, src\\scene\\spirv and src\\post\\spirv, were deleted with the SDK shader swap that read them.)
"""
import hashlib

PREFIX = 'wwe_spv_'   # the embedded bytes' own (extern "C") name; the header's symbol is an alias of it


def embed_lines(ident, count, rel, data):
    """The definition of one array in a data unit: the file's bytes (#embed) under PREFIX + ident, the header's symbol an alias of them, and a
    size check (a .spv that is not the header's count fails the compile). One form for the PC and the phone (clang 23 / NDK clang 21)."""
    return ['// %s words sha256: %s' % (ident, hashlib.sha256(data).hexdigest()),
            'extern "C" alignas(4) const unsigned char %s%s[] = {' % (PREFIX, ident),
            '#embed "%s"' % rel,
            '};',
            'extern const uint32_t %s[%d] __attribute__((alias("%s%s")));' % (ident, count, PREFIX, ident),
            'static_assert(sizeof(%s%s) == sizeof(%s), "%s: its size is not the header\'s word count");' % (PREFIX, ident, ident, rel)]


UNIT_PRAGMAS = ['#pragma clang diagnostic ignored "-Wunknown-warning-option"', '#pragma clang diagnostic ignored "-Wc23-extensions"',
                '#pragma clang diagnostic ignored "-Wc++26-extensions"']
