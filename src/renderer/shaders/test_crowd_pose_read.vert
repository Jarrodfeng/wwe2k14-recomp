#version 450
// FLIP-EXEMPT: test shader (crowd_pose_unit only): each float lands on a fixed pixel of the offscreen target's own clip space, no FxSystem push constant bound; a flip would mirror the rows the unit reads back.
// S112 CROWDSKIN: crowd_pose_unit's read-back draw (tools\renderer\crowd_pose_unit.cpp). The posed buffer the pose pass wrote (rdr_crowd_pose.comp) is bound as vertex
// binding 0, exactly as the crowd's instanced draws bind it; instance k (0..7) of posed vertex v writes component k of that vertex, as its raw bits, to pixel
// v * 8 + k of a 256 x 256 RGBA8 target (one point each), so the read-back holds every float bit for bit.
layout(location = 0) in vec3 pos;
layout(location = 1) in vec3 nrm;
layout(location = 2) in vec2 uv;
layout(location = 0) flat out uint bits;

void main() {
  float v[8] = float[8](pos.x, pos.y, pos.z, nrm.x, nrm.y, nrm.z, uv.x, uv.y);
  uint k = uint(gl_InstanceIndex);
  bits = floatBitsToUint(v[k]);
  uint cell = uint(gl_VertexIndex) * 8u + k;
  gl_Position = vec4((float(cell % 256u) + 0.5) / 128.0 - 1.0, (float(cell / 256u) + 0.5) / 128.0 - 1.0, 0.0, 1.0);
  gl_PointSize = 1.0;
}
