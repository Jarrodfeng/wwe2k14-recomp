#version 450
// S112 CROWDSKIN: crowd_pose_unit's read-back draw (tools\renderer\crowd_pose_unit.cpp): a float's bits as the four bytes of one RGBA8 pixel (byte 0 = red).
layout(location = 0) flat in uint bits;
layout(location = 0) out vec4 color;

void main() {
  color = unpackUnorm4x8(bits);
}
