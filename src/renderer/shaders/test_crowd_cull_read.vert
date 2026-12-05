#version 450
// S112 CROWDCULL-GPU: the cull unit's read-back draw (tools\renderer\crowd_cull_unit.cpp). Drawn INDIRECT from the cull pass's record, as the crowd's instanced draws are: each
// instance is one bucket row (3 vec4, the pass's Rows buffer bound as vertex binding 1), each of the draw's 12 points one of its floats; point (instance i, float f) lands on
// pixel base + 12 i + f of a 1024-wide target and carries the float's four bytes (RGBA8 = bit for bit). Binding 0 per vertex: {f, base}.
layout(location = 0) in vec2 fb;
layout(location = 1) in vec4 r0;
layout(location = 2) in vec4 r1;
layout(location = 3) in vec4 r2;
layout(location = 0) flat out uvec4 bytes;

void main() {
  uint f = uint(fb.x);
  uint p = uint(fb.y) + uint(gl_InstanceIndex) * 12u + f;
  float v = f < 4u ? r0[f] : (f < 8u ? r1[f - 4u] : r2[f - 8u]);
  uint b = floatBitsToUint(v);
  bytes = uvec4(b & 255u, (b >> 8u) & 255u, (b >> 16u) & 255u, b >> 24u);
  vec2 px = vec2(float(p % 1024u) + 0.5, float(p / 1024u) + 0.5);
  gl_Position = vec4(px / vec2(512.0, 256.0) - 1.0, 0.0, 1.0);   // (the target is 1024 x 512: x / 512 and y / 256 are its pixel -> clip scales)
  gl_PointSize = 1.0;
}
