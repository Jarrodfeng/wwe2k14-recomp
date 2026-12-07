#version 450
// S115 V6PICK (docs\research\s115\V6PICK.md): the selection outline + hover glow, composited onto the finished picture after the post (src\renderer_scene\pick_pass.cpp
// PickPass, drawn with rdr_fullscreen.vert). A port of the viewer's old composite (viewer_hlsl.h kComp ps_comp: the same taps, radii, weights and colours), with one change of
// input: the old pass drew the chosen mesh into a mask, depth-tested against the scene; this one reads the ID pass's two words (which mesh, which copy) at each tap, so the
// mask is "the pixels where that copy is the nearest thing", the same visible area, with no second draw and no depth bias.
layout(set = 0, binding = 1, std140) uniform FragmentConstants {
  uvec4 sel;    // x = the selected copy's mesh word, y = its instance word (0xFFFFFFFF = none)
  uvec4 hov;    // the hovered copy's, the same way
  vec4 selc;    // rgb colour, a = strength (0 = nothing selected)
  vec4 hovc;
  vec4 misc;    // x = glow radius (px), y = outline radius (px)
} fc;
layout(set = 1, binding = 0) uniform sampler2D id_map;         // pixel slot 0: the ID pass's mesh words (RGBA8 bytes)
layout(set = 1, binding = 1) uniform sampler2D instance_map;   // pixel slot 1: its instance words

layout(location = 0) out vec4 out_colour;

vec2 M(ivec2 p, ivec2 sz) {
  p = clamp(p, ivec2(0), sz - ivec2(1));
  const uint id = packUnorm4x8(texelFetch(id_map, p, 0));
  const uint inst = packUnorm4x8(texelFetch(instance_map, p, 0));
  return vec2(id == fc.sel.x && inst == fc.sel.y ? 1.0 : 0.0, id == fc.hov.x && inst == fc.hov.y ? 1.0 : 0.0);
}

void main() {
  const ivec2 sz = textureSize(id_map, 0);
  const ivec2 p = ivec2(gl_FragCoord.xy);
  const vec2 c = M(p, sz);
  vec2 mx = c, mn = c;
  for (int k = 0; k < 8; ++k) {
    const float a = float(k) * 0.785398;
    const ivec2 d = ivec2(round(cos(a) * fc.misc.y), round(sin(a) * fc.misc.y));
    const vec2 m = M(p + d, sz);
    mx = max(mx, m);
    mn = min(mn, m);
  }
  const vec2 edge = clamp(mx - mn, 0.0, 1.0);   // a band about 3 px wide straddling the mask's border
  vec2 g = vec2(0.0);
  float ws = 0.0;
  for (int j = 0; j < 24; ++j) {   // a blurred copy of the mask: 24 taps on a spiral, falling off with distance
    const float t = (float(j) + 0.5) / 24.0;
    const float rad = fc.misc.x * sqrt(t);
    const float ang = float(j) * 2.39996;
    const ivec2 d = ivec2(round(cos(ang) * rad), round(sin(ang) * rad));
    const float w = 1.0 - 0.6 * t;
    g += M(p + d, sz) * w;
    ws += w;
  }
  g = g / ws * (1.0 - 0.45 * c);   // a little less glow on the part itself
  const float so = edge.x * fc.selc.a;
  const float ho = edge.y * fc.hovc.a * 0.55;
  vec3 rgb = fc.selc.rgb * (so + g.x * 0.95 * fc.selc.a * (1.0 - so));
  rgb += fc.hovc.rgb * (ho + g.y * 0.7 * fc.hovc.a * (1.0 - ho));
  out_colour = vec4(rgb, max(so, ho));   // premultiplied: the outline is solid, the glow only adds
}
