## G0001
unit: 1
purpose: Full-screen quad vertex shader: reads two vertex fetches from fc95 and writes one interpolator (position/uv pass-through). | confidence: medium | because: 24 dwords, 2 vertex fetches on fc95, no constants; bound by yPostBase fill depth / fill colour-depth passes
look: a screen-covering quad for post fill passes
inputs: vertex fetch constant 95 only
system: unknown
missing: what the interpolator carries (position vs uv)
listing needed: no

## G0002
unit: 2
purpose: Pixel shader that samples three planes (Y, U, V) and converts them to a colour; likely video frame YUV to RGB. | confidence: medium | because: samplers YSampler/USampler/VSampler on tf0-tf2; reads c253-255 only; one colour output; no pass binds it
look: a video frame shown as RGB
inputs: three plane textures; no named constants
system: unknown
missing: a consumer / bind; the constants are literal-only
listing needed: no

## G0003
unit: 3
purpose: Trivial pixel shader with no inputs, one ALU op, writes colour: a constant-colour fill. | confidence: medium | because: 9 dwords, no samplers, no constants, colour output only
look: flat colour
inputs: none
system: unknown
missing: which colour and who uses it
listing needed: no

## G0004
unit: 4
purpose: Video-decode vertex shader that fetches four 1-D samples of inResiduals, applies a YUV constant and dimension, and memory-exports 4 components; a compute-by-vertex pass. | confidence: medium | because: samplers inResiduals; ctab cDim, cYUV, outBuffer; memexport mask 0xf; no interpolator writes
look: Part of the video-decoder family in the executable image (names like inResiduals, cYUV, outTiles, memory export, no pass binds it). Writes decoded residual data to a buffer.
inputs: residual texture, dimensions, YUV constants, output buffer base (c0)
system: unknown
missing: the video library that owns it
listing needed: no

## G0005
unit: 5
purpose: Video-decode vertex shader that fetches vertex stream 95 and four 1-D inResiduals samples, converts using cYUV, and memory-exports to outBuffer. | confidence: medium | because: inResiduals sampler, cYUV and outBuffer constants, memexport 0xf, no interpolators
look: Part of the video-decoder family in the executable image (names like inResiduals, cYUV, outTiles, memory export, no pass binds it).
inputs: residual samples, vertex stream, YUV constants
system: unknown
missing: the code that consumes it, or a listing
listing needed: no

## G0006
unit: 6
purpose: Video-decode vertex shader that fetches vertex stream 95 and four 1-D inResiduals samples, converts using cYUV, and memory-exports to outBuffer. | confidence: medium | because: inResiduals sampler, cYUV and outBuffer constants, memexport 0xf, no interpolators
look: Part of the video-decoder family in the executable image (names like inResiduals, cYUV, outTiles, memory export, no pass binds it).
inputs: residual samples, vertex stream, YUV constants, dimensions
system: unknown
missing: the code that consumes it, or a listing
listing needed: no

## G0007
unit: 7
purpose: Video-decode vertex shader that fetches vertex stream 95 and four 1-D inResiduals samples, converts using cYUV, and memory-exports to outBuffer. | confidence: medium | because: inResiduals sampler, cYUV and outBuffer constants, memexport 0xf, no interpolators
look: Part of the video-decoder family in the executable image (names like inResiduals, cYUV, outTiles, memory export, no pass binds it).
inputs: residual samples, vertex stream, YUV constants
system: unknown
missing: the code that consumes it, or a listing
listing needed: no

## G0008
unit: 8
purpose: Video-decode vertex shader that gathers 16 1-D tile samples (inTiles), uses interlace and padding flags and the YUV constant, memory-exports into outImage; tiles to image assembly. | confidence: medium | because: 16 fetches of inTiles; ctab cInterlaced, cPad, cDim, outImage; memexport 0xf
look: Part of the video-decoder family in the executable image (names like inResiduals, cYUV, outTiles, memory export, no pass binds it).
inputs: tile texture, dimensions, interlace flag, pad, YUV, image base
system: unknown
missing: the code that consumes it, or a listing
listing needed: no

## G0009
unit: 9
purpose: Video-decode vertex shader gathering 8 tile samples with interlace and pad constants, memory-exporting two components into outImage (probably a narrower variant of G0008). | confidence: low | because: 8 fetches of inTiles, cInterlaced/cPad, memexport mask 0x3
look: tile to image export, narrower
inputs: as G0008
system: unknown
missing: the code that consumes it, or a listing
listing needed: no

## G0010
unit: 10
purpose: Tile-to-image video-decode vertex shader: 16 inTiles samples, cPad and cYUV, no interlace flag, memory export of 4 components to outImage. | confidence: medium | because: 16 inTiles fetches, ctab has cPad/cYUV but no cInterlaced, memexport 0xf
look: Part of the video-decoder family in the executable image (names like inResiduals, cYUV, outTiles, memory export, no pass binds it).
inputs: tile texture, dim, pad, YUV, image base
system: unknown
missing: the code that consumes it, or a listing
listing needed: no

## G0011
unit: 11
purpose: Tile-to-image video-decode vertex shader, 8 samples, 2-component export; narrower sibling of G0010. | confidence: low | because: 8 inTiles fetches, cPad, memexport mask 0x3
look: as G0010 but 2 components
inputs: as G0010
system: unknown
missing: the code that consumes it, or a listing
listing needed: no

## G0012
unit: 12
purpose: Video-decode vertex shader with no texture reads: reads four 4-component vertex fetches from stream 95 and memory-exports 4 components into outImage using cDim (a data rearrangement or format copy into the image buffer). | confidence: medium | because: 4 vertex fetches (4 components each); ctab cDim/outImage; memexport 0xf; no samplers
look: Part of the video-decoder family in the executable image (names like inResiduals, cYUV, outTiles, memory export, no pass binds it).
inputs: vertex stream 95, dimensions, image base
system: unknown
missing: the code that consumes it, or a listing
listing needed: no

## G0013
unit: 13
purpose: Video-decode vertex shader with no texture reads: reads four 4-component vertex fetches from stream 95 and memory-exports 4 components into outImage using cDim (a data rearrangement or format copy into the image buffer). | confidence: medium | because: 4 vertex fetches, longer arithmetic; ctab cDim/outImage; memexport 0xf; no samplers
look: Part of the video-decoder family in the executable image (names like inResiduals, cYUV, outTiles, memory export, no pass binds it).
inputs: vertex stream 95, dimensions, image base
system: unknown
missing: the code that consumes it, or a listing
listing needed: no

## G0014
unit: 14
purpose: Small video-decode vertex shader: one vertex fetch from stream 95, writes the result into outImage with a cDim-based address (1 component fetch, 2-component export). | confidence: low | because: single vertex fetch, cDim and outImage constants, memexport only (no interpolators), no samplers
look: narrow image-buffer copy
inputs: vertex stream 95, dimensions, image base
system: unknown
missing: the code that consumes it, or a listing
listing needed: no

## G0015
unit: 15
purpose: Small video-decode vertex shader: one vertex fetch from stream 95, writes the result into outImage with a cDim-based address (1 component fetch, 4-component export). | confidence: low | because: single vertex fetch, cDim and outImage constants, memexport only (no interpolators), no samplers
look: narrow image-buffer copy
inputs: vertex stream 95, dimensions, image base
system: unknown
missing: the code that consumes it, or a listing
listing needed: no

## G0016
unit: 16
purpose: Small video-decode vertex shader: one vertex fetch from stream 95, writes the result into outImage with a cDim-based address (1 component fetch, 1-component export). | confidence: low | because: single vertex fetch, cDim and outImage constants, memexport only (no interpolators), no samplers
look: narrow image-buffer copy
inputs: vertex stream 95, dimensions, image base
system: unknown
missing: the code that consumes it, or a listing
listing needed: no

## G0017
unit: 17
purpose: Video-decode vertex shader without samplers: several vertex-stream fetches from 95 turned into memory writes to outImage, addressed by cDim (buffer copy/format conversion). | confidence: low | because: vertex fetch(es) only, cDim/outImage constants, memexport; arithmetic count varies
look: image-buffer copy
inputs: vertex stream 95, dim, image base
system: unknown
missing: the code that consumes it, or a listing
listing needed: no

## G0018
unit: 18
purpose: Video-decode vertex shader without samplers: several vertex-stream fetches from 95 turned into memory writes to outImage, addressed by cDim (buffer copy/format conversion). | confidence: low | because: vertex fetch(es) only, cDim/outImage constants, memexport; arithmetic count varies
look: image-buffer copy
inputs: vertex stream 95, dim, image base
system: unknown
missing: the code that consumes it, or a listing
listing needed: no

## G0019
unit: 19
purpose: Video-decode vertex shader without samplers: several vertex-stream fetches from 95 turned into memory writes to outImage, addressed by cDim (buffer copy/format conversion). | confidence: low | because: vertex fetch(es) only, cDim/outImage constants, memexport; arithmetic count varies
look: image-buffer copy
inputs: vertex stream 95, dim, image base
system: unknown
missing: the code that consumes it, or a listing
listing needed: no

## G0020
unit: 20
purpose: Video-decode vertex shader without samplers: several vertex-stream fetches from 95 turned into memory writes to outImage, addressed by cDim (buffer copy/format conversion). | confidence: low | because: vertex fetch(es) only, cDim/outImage constants, memexport; arithmetic count varies
look: image-buffer copy
inputs: vertex stream 95, dim, image base
system: unknown
missing: the code that consumes it, or a listing
listing needed: no

## G0021
unit: 21
purpose: Video-decode vertex shader without samplers: several vertex-stream fetches from 95 turned into memory writes to outImage, addressed by cDim (buffer copy/format conversion). | confidence: low | because: vertex fetch(es) only, cDim/outImage constants, memexport; arithmetic count varies
look: image-buffer copy
inputs: vertex stream 95, dim, image base
system: unknown
missing: the code that consumes it, or a listing
listing needed: no

## G0022
unit: 22
purpose: Video-decode vertex shader reading 8 tile samples with quantisation (cPQuant) and YUV constants, memory-exporting into outTiles; tile transform / dequantise step. | confidence: low | because: inTiles 8 fetches; cPQuant, cYUV, cDim; heavy arithmetic (81-88 ops); memexport
look: tile to tile transform
inputs: tiles, quant param, dims, YUV
system: unknown
missing: the code that consumes it, or a listing
listing needed: no

## G0024
unit: 24
purpose: Video-decode vertex shader reading 8 tile samples with quantisation (cPQuant) and YUV constants, memory-exporting into outTiles; tile transform / dequantise step. | confidence: low | because: inTiles 8 fetches; cPQuant, cYUV, cDim; heavy arithmetic (81-88 ops); memexport
look: tile to tile transform
inputs: tiles, quant param, dims, YUV
system: unknown
missing: the code that consumes it, or a listing
listing needed: no

## G0023
unit: 23
purpose: Video-decode vertex shader: 8 inTiles samples plus an inFlags sample, quantiser, shift table (cShiftTable x8) and YUV, memory-exported into outTiles; dequantise/transform with per-block flags. | confidence: low | because: inFlags and inTiles samplers; cShiftTable, cPQuant; dynamic indexing over all constants; memexport
look: tile to tile transform
inputs: tiles, flags, quant, shift table, dims, YUV
system: unknown
missing: the code that consumes it, or a listing
listing needed: no

## G0025
unit: 25
purpose: Video-decode vertex shader: 8 inTiles samples plus an inFlags sample, quantiser, shift table (cShiftTable x8) and YUV, memory-exported into outTiles; dequantise/transform with per-block flags. | confidence: low | because: inFlags and inTiles samplers; cShiftTable, cPQuant; dynamic indexing over all constants; memexport
look: tile to tile transform
inputs: tiles, flags, quant, shift table, dims, YUV
system: unknown
missing: the code that consumes it, or a listing
listing needed: no

## G0026
unit: 26
purpose: Video-decode vertex shader: 8 inTiles samples plus an inFlags sample, quantiser, shift table (cShiftTable x8) and YUV, memory-exported into outTiles; dequantise/transform with per-block flags. | confidence: low | because: inFlags and inTiles samplers; cShiftTable, cPQuant; dynamic indexing over all constants; memexport
look: tile to tile transform
inputs: tiles, flags, quant, shift table, dims, YUV
system: unknown
missing: the code that consumes it, or a listing
listing needed: no

## G0027
unit: 27
purpose: Video-decode vertex shader: 8 inTiles samples plus an inFlags sample, quantiser, shift table (cShiftTable x8) and YUV, memory-exported into outTiles; dequantise/transform with per-block flags. | confidence: low | because: inFlags and inTiles samplers; cShiftTable, cPQuant; dynamic indexing over all constants; memexport
look: tile to tile transform
inputs: tiles, flags, quant, shift table, dims, YUV
system: unknown
missing: the code that consumes it, or a listing
listing needed: no

## G0028
unit: 28
purpose: Large video-decode vertex shader: 12 tile samples plus a vertex fetch, quant and YUV, ~190 arithmetic ops, memory-exported to outTiles. | confidence: low | because: 12 inTiles fetches, cPQuant, cYUV, vfetch 95, memexport 0xf
look: tile transform
inputs: tiles, quant, YUV
system: unknown
missing: the code that consumes it, or a listing
listing needed: no

## G0029
unit: 29
purpose: Video-decode vertex shader: four 1-D inResiduals samples (sampler slot 1) and a vertex fetch, YUV conversion, memory export to outTiles. | confidence: medium | because: inResiduals, cYUV, outTiles, memexport
look: Part of the video-decoder family in the executable image (names like inResiduals, cYUV, outTiles, memory export, no pass binds it).
inputs: residuals, YUV
system: unknown
missing: the code that consumes it, or a listing
listing needed: no

## G0045
unit: 45
purpose: Video-decode vertex shader: four 1-D inResiduals samples (sampler slot 1) and a vertex fetch, YUV conversion, memory export to outTiles. | confidence: medium | because: inResiduals, cYUV, outTiles, memexport
look: Part of the video-decoder family in the executable image (names like inResiduals, cYUV, outTiles, memory export, no pass binds it).
inputs: residuals, YUV
system: unknown
missing: the code that consumes it, or a listing
listing needed: no

