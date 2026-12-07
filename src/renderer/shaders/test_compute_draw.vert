#version 450
// FLIP-EXEMPT: test shader (compute_unit only): the cell's quad in the offscreen target's own clip space, no FxSystem push constant bound; the unit reads the pixels back where this puts them.
// S112 RCOMPUTE: the compute unit's draw (tools\renderer\compute_unit.cpp): one cell's quad at the target's top-left, moved by its instance's offset (written by
// rdr_compute_selftest.comp into a storage buffer the draw binds as vertex binding 1, per instance).
layout(location = 0) in vec2 corner;
layout(location = 1) in vec2 offset;

void main() {
  gl_Position = vec4(corner + offset, 0.0, 1.0);
}
