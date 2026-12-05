#version 450
// S112 CROWDCULL-GPU: the cull unit's read-back draw (tools\renderer\crowd_cull_unit.cpp): a float's four bytes as an RGBA8 texel (n / 255 stores n exactly).
layout(location = 0) flat in uvec4 bytes;
layout(location = 0) out vec4 color;

void main() {
  color = vec4(bytes) / 255.0;
}
