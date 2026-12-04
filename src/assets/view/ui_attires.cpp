// S112 ATTUI: the ATTIRES panel of the SUPERSTAR IMPORTER window (see ui_attires.h). Pure Dear ImGui + std.
#include "ui_attires.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace view {
namespace ui {
namespace {

constexpr ImU32 kCell = IM_COL32(36, 37, 44, 255);
constexpr ImU32 kCellHover = IM_COL32(52, 53, 62, 255);
constexpr ImU32 kShown = IM_COL32(214, 22, 30, 255);  // the importer's red: the cell the preview shows
constexpr ImU32 kText = IM_COL32(230, 231, 236, 255);
constexpr ImU32 kMark = IM_COL32(150, 151, 158, 255);

// One pickable cell: a dark box with one line of text (cut at the box), framed in red when the preview shows it. True = pressed.
bool Cell(const char* id, const std::string& text, ImVec2 size, bool shown, bool dim, float d) {
  const ImVec2 a = ImGui::GetCursorScreenPos();
  const bool pressed = ImGui::InvisibleButton(id, size);
  const bool hover = ImGui::IsItemHovered();
  ImDrawList* dl = ImGui::GetWindowDrawList();
  const ImVec2 b(a.x + size.x, a.y + size.y);
  dl->AddRectFilled(a, b, hover ? kCellHover : kCell, 3 * d);
  dl->AddRect(a, b, shown ? kShown : IM_COL32(255, 255, 255, 40), 3 * d, 0, (shown ? 2.5f : 1.f) * d);
  const float fs = ImGui::GetFontSize();
  dl->PushClipRect(ImVec2(a.x + 8 * d, a.y), ImVec2(b.x - 6 * d, b.y), true);
  dl->AddText(ImVec2(a.x + 10 * d, a.y + (size.y - fs) / 2), dim ? kMark : kText, text.c_str());
  dl->PopClipRect();
  return pressed;
}

void Tip(const char* t) {
  if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) ImGui::SetTooltip("%s", t);
}

// S112 ATTIRENAME: a name takes printable ASCII only (the game's font; importer::attires::CleanName keeps the same)
int NameFilter(ImGuiInputTextCallbackData* data) { return data->EventChar >= 0x20 && data->EventChar < 0x7F ? 0 : 1; }

}  // namespace

std::string AttireCellName(const std::string& path) {
  const size_t s = path.find_last_of("\\/");
  return s == std::string::npos ? path : path.substr(s + 1);
}

std::string AttireCapWhy() {
  char b[128];
  std::snprintf(b, sizeof b, "%d attires is the most one superstar can have: remove one to add another.", importer::kMaxAttires);
  return b;
}

AttireAsk DrawAttires(const AttireLook& lk, float w, const importer::AttireList& list, int shown_row, bool shown_entrance, bool busy, AttireEdit& edit) {
  AttireAsk ask;
  auto set = [&ask](AttireAsk::Kind k, int row, bool entrance) { ask.kind = k, ask.row = row, ask.entrance = entrance; };
  const float d = lk.d, inner = std::floor(w - 2 * ImGui::GetStyle().WindowPadding.x);
  const float gap = 6 * d, row_h = (lk.phone ? 48 : 34) * d, num_w = 24 * d;
  const float rm_w = (lk.phone ? 48 : 36) * d, small_w = (lk.phone ? 76 : 62) * d;
  const float ren_w = (lk.phone ? 96 : 78) * d, side = ren_w + gap + rm_w;  // S112 ATTIRENAME: the row's buttons at its right end (RENAME, X)
  if (edit.row >= int(list.size())) edit = AttireEdit();  // (its row went: the edit with it)
  // too narrow for the two columns side by side (the phone's right column at its large UI scale; the viewer is landscape only, never
  // upright): the entrance cell goes under the ring cell
  const bool stack = (inner - num_w - side - 3 * gap) / 2 < 150 * d;
  const float col_w = std::max(48 * d, std::floor(stack ? inner - num_w - side - 2 * gap : (inner - num_w - side - 3 * gap) / 2));
  const float cell_e = std::max(24 * d, col_w - small_w - gap);  // an entrance cell that has a small button beside it

  ImGui::Dummy(ImVec2(0, 4 * d));
  lk.head("ATTIRES");
  ImGui::PushTextWrapPos(0.f);
  ImGui::TextDisabled("Up to %d attires. Each row is one: its ring attire, and its entrance attire beside it. Pick a name to see it in the preview.",
                      importer::kMaxAttires);
  ImGui::PopTextWrapPos();
  ImGui::Dummy(ImVec2(0, 4 * d));
  {  // the column heads
    const float x0 = ImGui::GetCursorPosX() + num_w + gap;
    ImGui::SetCursorPosX(x0);
    ImGui::TextDisabled("%s", stack ? "RING  /  ENTRANCE" : "RING");
    if (!stack) {
      ImGui::SameLine(x0 + col_w + gap);
      ImGui::TextDisabled("ENTRANCE");
    }
  }

  const float fs = ImGui::GetFontSize();
  for (int i = 0; i < int(list.size()); ++i) {
    const importer::AttireSource& a = list[size_t(i)];
    ImGui::PushID(i);
    // S112 ATTIRENAME: the row's name line (what the game's attire select shows: rows 1.. their own name or "Attire N", row 0 the game's own), or,
    // while RENAME is open, its text field with OK / CANCEL (Enter = OK, Esc = CANCEL)
    const ImVec2 p0 = ImGui::GetCursorScreenPos();
    float name_h = fs + 6 * d;
    if (edit.row == i) {
      const float fh = ImGui::GetFrameHeight(), bh = std::max(fh, row_h * 0.8f);
      ImGui::SetCursorScreenPos(ImVec2(p0.x + num_w + gap, p0.y + (bh - fh) / 2));
      ImGui::SetNextItemWidth(std::max(80 * d, inner - num_w - gap - 2 * (small_w + gap)));
      if (edit.focus) ImGui::SetKeyboardFocusHere(), edit.focus = false;
      const bool enter = ImGui::InputText("##name", edit.buf, sizeof edit.buf, ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_CallbackCharFilter, NameFilter);
      Tip("The attire's name in the game's attire select (empty = its default)");
      ImGui::SetCursorScreenPos(ImVec2(p0.x + inner - 2 * small_w - gap, p0.y));
      const bool ok = lk.button("OK##nm", ImVec2(small_w, bh), true, !busy);
      ImGui::SetCursorScreenPos(ImVec2(p0.x + inner - small_w, p0.y));
      const bool cancel = lk.button("CANCEL##nm", ImVec2(small_w, bh), false, true);
      if ((enter || ok) && !busy) {
        set(AttireAsk::kRename, i, false);
        ask.name = edit.buf;
        edit = AttireEdit();
      } else if (cancel || ImGui::IsKeyPressed(ImGuiKey_Escape, false)) {
        edit = AttireEdit();
      }
      name_h = bh + gap;
    } else {
      const bool own = i > 0 && !a.name.empty();
      const std::string nm = own ? a.name : importer::attires::DefaultName(i);
      ImGui::GetWindowDrawList()->AddText(ImVec2(p0.x + num_w + gap, p0.y + 2 * d), own ? kText : kMark, nm.c_str());
    }
    const ImVec2 p(p0.x, p0.y + name_h);
    ImGui::SetCursorScreenPos(p);
    char num[8];
    std::snprintf(num, sizeof num, "%d", i + 1);
    ImGui::GetWindowDrawList()->AddText(ImVec2(p.x, p.y + (row_h - fs) / 2), kMark, num);
    // column 1: the ring attire
    ImGui::SetCursorScreenPos(ImVec2(p.x + num_w + gap, p.y));
    const std::string ring = a.ring.empty() ? std::string("(choose a .zip or .pac first)") : AttireCellName(a.ring);
    if (Cell("##ring", ring, ImVec2(col_w, row_h), shown_row == i && !shown_entrance, a.ring.empty(), d) && !a.ring.empty()) set(AttireAsk::kShow, i, false);
    // column 2: the entrance attire (its own pac, else the ring pac's own entrance attire, else a button to give it one)
    ImGui::SetCursorScreenPos(stack ? ImVec2(p.x + num_w + gap, p.y + row_h + gap) : ImVec2(p.x + num_w + gap + col_w + gap, p.y));
    const bool shown_e = shown_row == i && shown_entrance;
    if (!a.entrance.empty()) {
      if (Cell("##ent", AttireCellName(a.entrance), ImVec2(cell_e, row_h), shown_e, false, d)) set(AttireAsk::kShow, i, true);
      ImGui::SameLine(0, gap);
      if (lk.button("CLEAR##ent", ImVec2(small_w, row_h), false, !busy)) set(AttireAsk::kClearEntrance, i, true);
      Tip(a.ring_has_entrance ? "Forget this pac: the attire uses its own entrance attire again" : "Forget this pac: the attire has no entrance attire then");
    } else if (a.ring_has_entrance) {
      if (Cell("##own", "uses its own entrance attire", ImVec2(cell_e, row_h), shown_e, true, d)) set(AttireAsk::kShow, i, true);
      ImGui::SameLine(0, gap);
      if (lk.button(".PAC##ent", ImVec2(small_w, row_h), false, !busy)) set(AttireAsk::kPickEntrance, i, true);
      Tip("Use another .pac's model as this attire's entrance attire");
    } else {
      if (lk.button("UPLOAD .PAC##ent", ImVec2(col_w, row_h), false, !busy && !a.ring.empty())) set(AttireAsk::kPickEntrance, i, true);
      Tip("This attire has no entrance attire: give it one from a .pac");
    }
    // S112 ATTIRENAME: RENAME (rows 1.. only: row 0's name is the game's own), at the row's right end beside X
    ImGui::SetCursorScreenPos(ImVec2(p.x + inner - side, p.y));
    if (i > 0) {
      if (lk.button("RENAME##nm", ImVec2(ren_w, row_h), false, !busy && edit.row < 0)) {
        edit = AttireEdit();
        edit.row = i, edit.focus = true;
        std::snprintf(edit.buf, sizeof edit.buf, "%s", (a.name.empty() ? importer::attires::DefaultName(i) : a.name).c_str());
      }
      Tip("Rename this attire: the game's attire select shows the name");
    } else {
      ImGui::Dummy(ImVec2(ren_w, row_h));
    }
    // remove (rows 1.. only: row 0 is the superstar's own pac, changed with CHOOSE .ZIP OR .PAC)
    ImGui::SetCursorScreenPos(ImVec2(p.x + inner - rm_w, p.y));
    if (i > 0) {
      if (lk.button("X##rm", ImVec2(rm_w, row_h), false, !busy)) set(AttireAsk::kRemove, i, false);
      Tip("Remove this attire");
    } else {
      ImGui::Dummy(ImVec2(rm_w, row_h));
    }
    ImGui::SetCursorScreenPos(ImVec2(p.x, p.y + (stack ? 2 * row_h + 2 * gap : row_h + gap)));
    ImGui::Dummy(ImVec2(0, 0));
    ImGui::PopID();
  }

  // the add row, under the rows
  ImGui::Dummy(ImVec2(0, 4 * d));
  const bool room = importer::CanAddAttire(list);
  const bool can = room && !busy && !list.empty() && !list.front().ring.empty();
  char al[64];
  std::snprintf(al, sizeof al, "+ ADD ATTIRE (.PAC)   %d / %d##add", int(list.size()), importer::kMaxAttires);
  if (lk.button(al, ImVec2(inner, row_h), false, can)) set(AttireAsk::kAddRing, int(list.size()), false);
  Tip("Another attire from a .pac (or a .zip holding one)");
  if (!room) {
    ImGui::PushTextWrapPos(0.f);
    ImGui::TextColored(ImVec4(1, 0.8f, 0.35f, 1), "%s", AttireCapWhy().c_str());
    ImGui::PopTextWrapPos();
  }
  ImGui::Dummy(ImVec2(0, 10 * d));
  if (lk.button("DONE##att", ImVec2(std::min(inner, 360 * d), 44 * d), true, true)) set(AttireAsk::kClose, 0, false);
  return ask;
}

}  // namespace ui
}  // namespace view
