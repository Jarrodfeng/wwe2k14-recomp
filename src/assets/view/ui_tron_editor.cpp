// S115 TEVIEW: the TRON EDITOR mode's UI (see ui_tron_editor.h). Pure Dear ImGui + std; the fonts and the command channel come from
// ui.cpp (ImporterCtx). A pick only queues a {"cmd":"tron_editor",...} line: the viewer loads outside the frame (Ui::Pump).
#include "ui_tron_editor.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

#include "../id_names.h"

namespace view {
namespace ui {

namespace {

constexpr ImU32 kRed = IM_COL32(214, 22, 30, 255);
constexpr ImU32 kDim = IM_COL32(160, 161, 168, 255);
constexpr ImU32 kBox = IM_COL32(255, 214, 40, 235);  // a UV island's outline

std::string TronName(int t) { return t < 0 ? std::string("Match look (the arena's own videos)") : "Tron " + std::to_string(t); }

// A slanted tab (the launcher's tab look): the selected one a black bar with red text. Returns true when clicked.
bool Tab(const ImporterCtx& cx, ImDrawList* dl, const char* id, const std::string& text, ImVec2 pos, float h, bool on) {
  const float d = cx.d, px = 15 * d, pad = 14 * d, sk = 8 * d;
  const ImVec2 ts = cx.size(px, text.c_str()), size(ts.x + pad * 2, h);
  ImGui::SetCursorScreenPos(pos);
  const bool pressed = ImGui::InvisibleButton(id, size);
  const bool hover = ImGui::IsItemHovered();
  const ImVec2 q[4] = {{pos.x + sk, pos.y}, {pos.x + size.x, pos.y}, {pos.x + size.x - sk, pos.y + h}, {pos.x, pos.y + h}};
  dl->AddConvexPolyFilled(q, 4, on ? IM_COL32(0, 0, 0, 255) : hover ? IM_COL32(0, 0, 0, 120) : IM_COL32(255, 255, 255, 22));
  const ImVec2 tp(pos.x + pad, pos.y + (h - ts.y) / 2);
  if (on) cx.text_raw(dl, tp, px, kRed, text.c_str());
  else cx.text(dl, tp, px, hover ? IM_COL32_WHITE : IM_COL32(215, 215, 220, 255), text.c_str());
  return pressed;
}

}  // namespace

bool TronEditorPanel::Pump(const ImporterCtx& cx) {
  if (!h_ || h_->pic_key == tex_key_) return false;
  tex_key_ = h_->pic_key;
  const TronEditorHost& h = *h_;
  const bool have = h.pic_w > 0 && h.pic_h > 0 && h.pic.size() >= size_t(h.pic_w) * size_t(h.pic_h) * 4;
  // S115 TEFIX: the next picture of the same size goes into the texture in place (ui::Backend::UpdateTexture: no device-wide wait on
  // Vulkan); only a new size re-makes it (tron_editor::PlanPicture)
  const tron_editor::PicStep step = tron_editor::PlanPicture(tex_ != 0, tex_w_, tex_h_, have ? h.pic_w : 0, have ? h.pic_h : 0);
  if (step == tron_editor::PicStep::kUpdate && cx.update_tex && cx.update_tex(tex_, h.pic.data(), h.pic_w, h.pic_h)) return true;
  if (tex_ && cx.free_tex) cx.free_tex(tex_);  // (outside the frame: no draw list holds it any more)
  tex_ = 0, tex_w_ = tex_h_ = 0;
  if (step != tron_editor::PicStep::kFree && cx.make_tex) {
    tex_ = cx.make_tex(h.pic.data(), h.pic_w, h.pic_h);
    if (tex_) tex_w_ = h.pic_w, tex_h_ = h.pic_h;
  }
  return true;
}

void TronEditorPanel::Draw(const ImporterCtx& cx) {
  if (!h_) return;
  TronEditorHost& h = *h_;
  const float d = cx.d;
  const ImVec2 disp = ImGui::GetIO().DisplaySize;
  const ImGuiWindowFlags fixed = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing;
  auto pick = [&](int arena, int tron) {
    const std::string line = "{\"cmd\":\"tron_editor\",\"arena\":" + std::to_string(arena) + ",\"tron\":" + std::to_string(tron) + "}";
    auto exec = cx.exec;
    if (cx.queued && exec) cx.queued->push_back([exec, line] { exec(line); });
  };

  // ---- the pickers (top left)
  ImGui::SetNextWindowPos(ImVec2(12 * d, 12 * d));
  ImGui::SetNextWindowSize(ImVec2(330 * d, 0));
  ImGui::SetNextWindowBgAlpha(0.78f);
  ImGui::Begin("##ted_pick", nullptr, fixed | ImGuiWindowFlags_AlwaysAutoResize);
  {
    ImDrawList* dl = ImGui::GetWindowDrawList();
    cx.text_raw(dl, ImGui::GetCursorScreenPos(), 22 * d, kRed, "TRON EDITOR");
    ImGui::Dummy(ImVec2(0, 26 * d));
    ImGui::PushItemWidth(-1);
    auto arena_label = [&h](int a) {  // a created arena by its name in the save (S115 TECAA), a shipped one by db\ids
      const auto it = h.arena_names.find(a);
      return (it != h.arena_names.end() ? it->second : assets::ArenaLabel(a)) + "  (" + std::to_string(a) + ")";
    };
    const std::string an = h.arena >= 0 ? arena_label(h.arena) : "(no arena)";
    if (ImGui::BeginCombo("##ted_arena", an.c_str())) {
      for (int a : h.arenas)
        if (ImGui::Selectable((arena_label(a) + "##ta" + std::to_string(a)).c_str(), a == h.arena) && a != h.arena) pick(a, h.tron);
      ImGui::EndCombo();
    }
    std::string tn = TronName(h.tron);
    for (int m : h.mod_trons)
      if (m == h.tron) tn += "  (mod)";
    if (ImGui::BeginCombo("##ted_tron", tn.c_str())) {
      if (ImGui::Selectable(TronName(-1).c_str(), h.tron < 0) && h.tron >= 0) pick(h.arena, -1);
      if (!h.trons.empty()) ImGui::SeparatorText("STOCK (TRON PREVIEWS)");
      for (int t : h.trons)
        if (ImGui::Selectable((TronName(t) + "##tt" + std::to_string(t)).c_str(), t == h.tron) && t != h.tron) pick(h.arena, t);
      if (!h.mod_trons.empty()) ImGui::SeparatorText("MODS");
      for (int t : h.mod_trons)
        if (ImGui::Selectable((TronName(t) + "  (mod)##tm" + std::to_string(t)).c_str(), t == h.tron) && t != h.tron) pick(h.arena, t);
      ImGui::EndCombo();
    }
    ImGui::PopItemWidth();
    for (const std::string* n : {&h.lists_note, &h.note})
      if (!n->empty()) {
        ImGui::PushTextWrapPos(0);
        ImGui::TextColored(ImVec4(1, 0.55f, 0.4f, 1), "%s", n->c_str());
        ImGui::PopTextWrapPos();
      }
  }
  ImGui::End();

  // ---- the UV bar (bottom strip; the stage stays visible above it)
  const float bar = tron_editor::BarPx(disp.y, d);  // (S115 TECAM review: the rule Frame frames above)
  h.bar_px = bar;
  ImGui::SetNextWindowPos(ImVec2(0, disp.y - bar));
  ImGui::SetNextWindowSize(ImVec2(disp.x, bar));
  ImGui::SetNextWindowBgAlpha(0.86f);
  ImGui::Begin("##ted_bar", nullptr, fixed | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
  {
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 o = ImGui::GetWindowPos();
    const auto& sheets = h.stage.sheets;
    if (h.tab < 0 || size_t(h.tab) >= sheets.size()) h.tab = 0;
    const float tab_h = 28 * d;
    float x = o.x + 12 * d;
    const std::vector<std::string> tabs = tron_editor::TabLabels(h.stage);  // (the friendly names: TITANTRON, WALL, MINITRON ...)
    for (size_t i = 0; i < sheets.size(); ++i) {
      const std::string id = "##ted_tab" + std::to_string(i);
      const ImVec2 at(x, o.y + 8 * d);
      if (Tab(cx, dl, id.c_str(), tabs[i], at, tab_h, int(i) == h.tab)) h.tab = int(i);
      x += cx.size(15 * d, tabs[i].c_str()).x + 28 * d + 3 * d;
    }
    const float top = o.y + 8 * d + tab_h + 8 * d, bottom = o.y + bar - 10 * d, ih = std::max(16.f, bottom - top);
    if (sheets.empty()) {
      const char* msg = h.arena < 0 ? "Pick an arena." : !h.stage.ok ? "This arena has no tron screens (no pac keys 800-814)." : "No UV sheet found on the screens.";
      cx.text(dl, ImVec2(o.x + 16 * d, top + 4 * d), 18 * d, kDim, msg);
    } else {
      const tron_editor::Sheet& sh = sheets[size_t(h.tab)];
      const ImTextureID tex = tex_;  // (Pump uploaded the selected sheet's picture: TronEditorHost::pic)
      const unsigned tw = unsigned(tex_w_), th = unsigned(tex_h_);
      const float aspect = tw && th ? float(tw) / float(th) : 1.f;
      const float iw = std::min(ih * aspect, disp.x * 0.6f), ihh = iw / aspect;
      const ImVec2 p0(o.x + 16 * d, top), p1(p0.x + iw, p0.y + ihh);
      dl->AddRectFilled(p0, p1, IM_COL32(8, 8, 10, 255));
      if (tex) dl->AddImage(ImTextureRef(tex), p0, p1);
      else cx.text(dl, ImVec2(p0.x + 8 * d, p0.y + 8 * d), 14 * d, kDim, "no picture loaded");
      dl->PushClipRect(p0, p1, true);
      for (const tron_editor::UvBox& b : sh.boxes) {
        const ImVec2 a(p0.x + std::clamp(b.u0, 0.f, 1.f) * iw, p0.y + std::clamp(b.v0, 0.f, 1.f) * ihh);
        const ImVec2 c(p0.x + std::clamp(b.u1, 0.f, 1.f) * iw, p0.y + std::clamp(b.v1, 0.f, 1.f) * ihh);
        dl->AddRect(a, ImVec2(std::max(c.x, a.x + 1), std::max(c.y, a.y + 1)), kBox, 0.f, 0, 1.f * d);
      }
      dl->PopClipRect();
      dl->AddRect(p0, p1, IM_COL32(255, 255, 255, 90));
      // the text: what this sheet is, then where it comes from
      const float tx = p1.x + 22 * d;
      float ty = top;
      const std::string label = tron_editor::SheetLabel(sh);
      cx.text(dl, ImVec2(tx, ty), 30 * d, IM_COL32_WHITE, label.c_str());
      ty += 38 * d;
      std::string keys;
      for (int k : sh.keys) keys += (keys.empty() ? "" : ", ") + std::to_string(k);
      char line[256];
      std::snprintf(line, sizeof line, "sheet \"%s\"  %u x %u", sh.sampler.c_str(), tw, th);
      cx.text(dl, ImVec2(tx, ty), 15 * d, kDim, line);
      ty += 21 * d;
      std::snprintf(line, sizeof line, "screens: keys %s (%d meshes), %zu UV regions outlined", keys.c_str(), sh.meshes, sh.boxes.size());
      cx.text(dl, ImVec2(tx, ty), 15 * d, kDim, line);
      ty += 21 * d;
      std::string f = size_t(h.tab) < h.files.size() ? h.files[size_t(h.tab)] : std::string();
      const size_t slash = f.find_last_of("/\\");
      if (slash != std::string::npos) f = f.substr(slash + 1);
      const std::string playing = !f.empty() ? "playing: " + f
                                  : tex     ? std::string("showing: the stage's still (no video for this sheet)")
                                            : std::string("no video and no still for this sheet");
      cx.text(dl, ImVec2(tx, ty), 15 * d, kDim, playing.c_str());
    }
  }
  ImGui::End();
}

}  // namespace ui
}  // namespace view
