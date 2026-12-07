#version 450
// S115 V6PICK (docs\research\s115\V6PICK.md): the Arena Viewer's click-to-inspect ID pass on our renderer (src\renderer_scene\pick_pass.cpp PickPass). Our own shader; it
// replaces the viewer's HLSL vs_id (viewer_hlsl.h kPick IdTransform): the mesh's position through its placed copy's row-vector matrix (per-instance rows, binding 1),
// then the model's place and the camera (one combined row-vector matrix, the CPU's world x view-projection), the renderer's clip step (the y flip) last.
// A skinned mesh arrives already posed on the CPU (pick_own.cpp PickModel::EnsurePosed): no palette here.
layout(set = 0, binding = 0, std140) uniform VertexConstants {
  vec4 mvp[4];   // the columns of (world x view-projection): clip.j = dot(mvp[j], p)
} vc;
layout(push_constant) uniform FxSystem { vec4 ndc_scale; vec4 ndc_offset; vec4 alpha; uvec4 options; } fx_sys;

layout(location = 0) in vec3 inPosition;
layout(location = 1) in vec2 inUv;
layout(location = 2) in float inAlpha;   // the vertex colour's alpha (0..1)
layout(location = 3) in vec4 inInst0;    // the placed copy's matrix, rows 0..3 (row vectors: p' = p * M)
layout(location = 4) in vec4 inInst1;
layout(location = 5) in vec4 inInst2;
layout(location = 6) in vec4 inInst3;

layout(location = 0) out vec2 outUv;
layout(location = 1) out float outAlpha;
layout(location = 2) flat out uint outInstance;

void main() {
  const vec4 p = vec4((inPosition.x * inInst0 + inPosition.y * inInst1 + inPosition.z * inInst2 + inInst3).xyz, 1.0);
  const vec4 clip = vec4(dot(vc.mvp[0], p), dot(vc.mvp[1], p), dot(vc.mvp[2], p), dot(vc.mvp[3], p));
  gl_Position = vec4(clip.xyz * fx_sys.ndc_scale.xyz + fx_sys.ndc_offset.xyz * clip.w, clip.w);
  outUv = inUv;
  outAlpha = inAlpha;
  outInstance = uint(gl_InstanceIndex);
}
