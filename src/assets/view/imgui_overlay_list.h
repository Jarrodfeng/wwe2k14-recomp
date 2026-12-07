// S115 V1WINDOW (VIEWRDR V1): Dear ImGui's draw data -> rdr::OverlayList (src\renderer\overlay.h), the list our renderer draws over the picture in its
// present pass (rdr::Renderer::SetOverlay). Header only; std + Dear ImGui + overlay.h (std only).
#pragma once
#include <cstdint>

#include "imgui.h"
#include "../../renderer/overlay.h"

namespace view {
namespace ui {

static_assert(sizeof(ImDrawVert) == sizeof(rdr::OverlayVertex), "rdr::OverlayVertex is ImDrawVert's layout (pos, uv, packed RGBA colour)");
static_assert(sizeof(ImDrawIdx) == sizeof(uint16_t), "rdr::OverlayList takes 16-bit indices");

// The lists in Dear ImGui's order, one OverlayDraw per draw command. Coordinates are made relative to DisplayPos, so the list's space is
// 0..DisplaySize (the renderer stretches that over the whole window: a high-density SDL window's framebuffer scale needs nothing more).
// Texture ids are the ImTextureIDs as given (the own backend's overlay ids, which fit 32 bits). A user-callback command is left out (the
// viewer's UI sets none). Returns false when a command named an id over 32 bits (that draw is left out).
inline bool BuildOverlayList(const ImDrawData* dd, rdr::OverlayList& out) {
  out.vertices.clear(), out.indices.clear(), out.draws.clear();
  out.width = dd ? dd->DisplaySize.x : 0.f, out.height = dd ? dd->DisplaySize.y : 0.f;
  if (!dd) return true;
  const ImVec2 off = dd->DisplayPos;
  bool ok = true;
  for (int n = 0; n < dd->CmdListsCount; ++n) {
    const ImDrawList* dl = dd->CmdLists[n];
    const uint32_t vbase = uint32_t(out.vertices.size()), ibase = uint32_t(out.indices.size());
    out.vertices.resize(size_t(vbase) + size_t(dl->VtxBuffer.Size));
    for (int i = 0; i < dl->VtxBuffer.Size; ++i) {
      const ImDrawVert& s = dl->VtxBuffer[i];
      rdr::OverlayVertex& d = out.vertices[size_t(vbase) + size_t(i)];
      d.x = s.pos.x - off.x, d.y = s.pos.y - off.y, d.u = s.uv.x, d.v = s.uv.y, d.color = s.col;
    }
    out.indices.insert(out.indices.end(), dl->IdxBuffer.Data, dl->IdxBuffer.Data + dl->IdxBuffer.Size);
    for (const ImDrawCmd& c : dl->CmdBuffer) {
      if (c.UserCallback || !c.ElemCount) continue;
      const ImTextureID id = c.GetTexID();
      if (uint64_t(id) > 0xFFFFFFFFull) { ok = false; continue; }
      rdr::OverlayDraw d;
      d.texture = uint32_t(id);
      d.first_index = ibase + c.IdxOffset, d.count = c.ElemCount;
      d.base_vertex = int32_t(vbase + c.VtxOffset);
      d.clipped = true;
      d.clip[0] = c.ClipRect.x - off.x, d.clip[1] = c.ClipRect.y - off.y, d.clip[2] = c.ClipRect.z - off.x, d.clip[3] = c.ClipRect.w - off.y;
      out.draws.push_back(d);
    }
  }
  return ok;
}

// The bytes the list takes in the renderer's overlay room (rdr::Renderer RecordOverlay: the vertices, aligned to 16, then the indices); a list over
// kOverlayRoomBytes (renderer.cpp kOverlayRange, 1 MB) is not drawn at all (the renderer logs overlay_too_big).
constexpr uint64_t kOverlayRoomBytes = 1ull << 20;
inline uint64_t OverlayListBytes(const rdr::OverlayList& l) {
  const uint64_t v = uint64_t(l.vertices.size()) * sizeof(rdr::OverlayVertex);
  return ((v + 15) & ~uint64_t(15)) + uint64_t(l.indices.size()) * sizeof(uint16_t);
}

}  // namespace ui
}  // namespace view
