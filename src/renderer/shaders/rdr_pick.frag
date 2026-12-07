#version 450
// S115 V6PICK (docs\research\s115\V6PICK.md): the ID pass's pixel stage (src\renderer_scene\pick_pass.cpp PickPass). It writes which mesh (target 0) and which placed copy
// (target 1) covers the pixel, each a 32-bit word spread over the four bytes of an RGBA8 target (unpackUnorm4x8: byte k = bits 8k..8k+7, an exact k / 255 per byte, so the
// read-back bytes ARE the word). 0 = background (both words are written + 1). A cut-out or see-through material is clipped where texture alpha x vertex alpha < 0.5,
// as the viewer's old ps_id (viewer_hlsl.h kPick IdClip) did, so a click through a fence or a crowd card's empty part reaches what is behind it.
layout(set = 0, binding = 1, std140) uniform FragmentConstants {
  uvec4 ids;   // x = the mesh's id word ((model << 20 | mesh) + 1), y = 1: clip by alpha
} fc;
layout(set = 1, binding = 0) uniform sampler2D alpha_map;   // pixel slot 0: the material's diffuse (white when it has none)

layout(location = 0) in vec2 inUv;
layout(location = 1) in float inAlpha;
layout(location = 2) flat in uint inInstance;
layout(location = 0) out vec4 out_id;
layout(location = 1) out vec4 out_instance;

void main() {
  if (fc.ids.y != 0u && texture(alpha_map, inUv).a * inAlpha < 0.5) discard;
  out_id = unpackUnorm4x8(fc.ids.x);
  out_instance = unpackUnorm4x8(inInstance + 1u);
}
