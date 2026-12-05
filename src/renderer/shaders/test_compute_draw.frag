#version 450
// S112 RCOMPUTE: the compute unit's draw (tools\renderer\compute_unit.cpp): every drawn cell is white.
layout(location = 0) out vec4 color;

void main() {
  color = vec4(1.0);
}
