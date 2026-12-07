// S115 V1WINDOW (VIEWRDR V1, docs\research\s115\VIEWRDR.md section 5): the Arena Viewer's "own" backend: view::Renderer on OUR renderer (src\renderer)
// WITH A WINDOW. Each DrawFrame records the frame's content into an image of ours (DrawContent: lane V2 WRITER fills it with the scene record's draw;
// until then the clear colour), presents it, and the UI (ui_backend_rdr.*: Dear ImGui -> rdr::OverlayList) is drawn over it by the renderer's present
// pass. Shots (ShotPixels), models, live textures and the rest started as a copy of renderer_rdr.cpp (the S101 front-end path) and stay that until V2.
// Selected by --backend own (own_sdl: the same in an SDL3 window); built by tools\assets\build_viewer.ps1 -Backend rdr.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <map>
#include <unordered_map>

#include "../../renderer/breadcrumbs.h"     // S115 V1WINDOW: rdr::DeviceLost
#include "../../renderer/frame_builder.h"   // S115 V1WINDOW: the windowed frame
#include "../../renderer/problem.h"
#include "../../renderer/renderer.h"
#include "../../renderer_scene/front_end.h"
#include "../../renderer_scene/shader_reload.h"  // S101 lane24
#include "renderer.h"
#include "viewer_switches.h"  // S115 GETENVARGS: --rdr-validation, --plant-no-textures, --plant-no-palette
#include "loader_seam.h"   // S111 OLDCHAIN: ViewerGameFiles (the viewer's own --game files)
#include "stb_image.h"     // (declarations only: pac.h's zlib; the implementation is the seam's)
#include "ui_backend_rdr.h"  // S115 V1WINDOW: OwnUiHost
#include "pick_own.h"        // S115 V6PICK: click-to-inspect (PickModel, OwnPick)
#include "../../renderer_scene/effect_table_build.h"   // S111 OLDCHAIN: the game's effect tables, published from those files

namespace view {
namespace {

bool EnvOn(const char* name) {  // S101 lane 15: a planted-fault switch is on only when set to a non-zero number
  const char* v = std::getenv(name);
  return v && std::atoi(v) != 0;
}

// S101 lane 34: the game's display-gamma curve (BT.709 encode of the sRGB decode: viewer_hlsl.h Bt709Encode / SrgbDecode, run 6814). The vk and d3d11
// backends apply it as the post chain's last pass (renderer.cpp: pp.gamma = gamma_ && look_lit_); the rdr backend wrote the scene pass's colour as it came,
// so the same scene read 1.4-1.8x brighter (lane 33, LIGHT_MATCH.md: Bryan entrance game 44, vk 54, rdr 79). Applied here on the read-back picture until
// the rdr post pass (src\renderer_scene\post_pass.*) owns it as its last stage.
float DisplayCurve(float v) {
  const float l = v <= 0.04045f ? v / 12.92f : std::pow((v + 0.055f) / 1.055f, 2.4f);
  return l < 0.018f ? 4.5f * l : 1.099f * std::pow(l, 0.45f) - 0.099f;
}
// The inverse (renderer_vk.cpp Scene(): the clear colour is chosen so that it comes out as asked after the curve).
float DisplayCurveInverse(float v) {
  const float l = v < 0.081f ? v / 4.5f : std::pow((v + 0.099f) / 1.099f, 1.f / 0.45f);
  return l <= 0.0031308f ? 12.92f * l : 1.055f * std::pow(l, 1.f / 2.4f) - 0.055f;
}

// S101 lane 13: the light set a wrestler's draws use (lighting edits and the entrance rig included), rebuilt from the viewer's own draw constants.
assets::LightSet LightSetFromDraw(const DrawCB& d) {
  assets::LightSet ls;
  for (int k = 0; k < 4; ++k)
    for (int c = 0; c < 3; ++c) {
      ls.dir[k][c] = d.ldir[k][c], ls.col[k][c] = d.lcol[k][c], ls.pcol[k][c] = d.plcol[k][c];
    }
  for (int k = 0; k < 4; ++k) ls.wt[k] = d.lcol[k][3], ls.fall[k] = d.plcol[k][3];
  for (int c = 0; c < 3; ++c) ls.sky[c] = d.sky[c], ls.ground[c] = d.ground[c], ls.hl_dir[c] = d.hl_dir[c], ls.hl_col[c] = d.hl_col[c];
  ls.has_pcol = true;
  if (EnvOn("WWE_RDR_FLIP_LIGHT_DIR")) {  // S101 lane 15: the entrance selftest's planted fault (the S98 "entrant too dark again" class: the shared light-direction code)
    for (int k = 0; k < 4; ++k)
      for (int c = 0; c < 3; ++c) ls.dir[k][c] = -ls.dir[k][c];
    for (int c = 0; c < 3; ++c) ls.hl_dir[c] = -ls.hl_dir[c];
  }
  return ls;
}

// S115 V1WINDOW: a texture of the UI read back for GrabBackBuffer's composite (RGBA8, w x h); empty = not readable (drawn white).
struct CpuTex {
  std::vector<uint8_t> rgba;
  uint32_t w = 0, h = 0;
};

// S115 V1WINDOW: the UI's overlay list onto an RGBA8 picture of W x H on the CPU, the way the renderer's present pass draws it (rdr::Renderer RecordOverlay):
// the list's space stretched over the picture, each draw cut to its clip rectangle (truncated to whole pixels, as the scissor is), colour = vertex colour
// x texel, colour blended src-alpha / one-minus-src-alpha and alpha one / one-minus-src-alpha. A pixel is drawn when its centre is inside the triangle
// (a centre on an edge two triangles share goes to one of them). The texel is the nearest one: the GPU filters, so the two pictures agree up to the
// filter on scaled textures (the UI's own sheets are drawn 1:1). Only GrabBackBuffer (ui_shot) uses it.
void RasterOverlay(const rdr::OverlayList& l, uint8_t* px, uint32_t W, uint32_t H, const std::function<const CpuTex*(uint32_t)>& tex_of) {
  if (l.width <= 0.f || l.height <= 0.f || !W || !H) return;
  const float sx = float(W) / l.width, sy = float(H) / l.height;
  for (const rdr::OverlayDraw& d : l.draws) {
    if (!d.count) continue;
    int cl = 0, ct = 0, cr = int(W), cb = int(H);
    if (d.clipped) {
      cl = int(std::max(0.f, std::min(d.clip[0], d.clip[2]) * sx)), ct = int(std::max(0.f, std::min(d.clip[1], d.clip[3]) * sy));
      cr = int(std::min(float(W), std::max(d.clip[0], d.clip[2]) * sx)), cb = int(std::min(float(H), std::max(d.clip[1], d.clip[3]) * sy));
    }
    if (cr <= cl || cb <= ct) continue;
    const CpuTex* tex = tex_of(d.texture);
    const bool has_tex = tex && tex->w && tex->h && tex->rgba.size() >= size_t(tex->w) * tex->h * 4;
    for (uint32_t i = 0; i + 2 < d.count; i += 3) {
      const rdr::OverlayVertex* v[3];
      for (int k = 0; k < 3; ++k) {
        const size_t ii = size_t(d.first_index) + i + size_t(k);
        if (ii >= l.indices.size()) return;
        const int64_t vi = int64_t(d.base_vertex) + int64_t(l.indices[ii]);
        if (vi < 0 || size_t(vi) >= l.vertices.size()) return;
        v[k] = &l.vertices[size_t(vi)];
      }
      float x[3], y[3];
      for (int k = 0; k < 3; ++k) x[k] = v[k]->x * sx, y[k] = v[k]->y * sy;
      float area = (x[1] - x[0]) * (y[2] - y[0]) - (y[1] - y[0]) * (x[2] - x[0]);
      if (area == 0.f) continue;
      if (area < 0.f) std::swap(v[1], v[2]), std::swap(x[1], x[2]), std::swap(y[1], y[2]), area = -area;
      // edge k runs from vertex (k+1)%3 to (k+2)%3; its function is the weight of vertex k (times the area)
      auto owns = [&](int k) {  // a centre exactly on edge k: drawn by the triangle whose edge points down (or right when flat), so a shared edge goes to one side
        const float dx = x[(k + 2) % 3] - x[(k + 1) % 3], dy = y[(k + 2) % 3] - y[(k + 1) % 3];
        return dy > 0.f || (dy == 0.f && dx > 0.f);
      };
      const int x0 = std::max(cl, int(std::floor(std::min({x[0], x[1], x[2]})))), x1 = std::min(cr - 1, int(std::ceil(std::max({x[0], x[1], x[2]}))));
      const int y0 = std::max(ct, int(std::floor(std::min({y[0], y[1], y[2]})))), y1 = std::min(cb - 1, int(std::ceil(std::max({y[0], y[1], y[2]}))));
      float col[3][4];
      for (int k = 0; k < 3; ++k)
        for (int c = 0; c < 4; ++c) col[k][c] = float((v[k]->color >> (8 * c)) & 0xFF) / 255.f;
      for (int py = y0; py <= y1; ++py)
        for (int pxl = x0; pxl <= x1; ++pxl) {
          const float qx = float(pxl) + 0.5f, qy = float(py) + 0.5f;
          float b[3];
          bool in = true;
          for (int k = 0; k < 3 && in; ++k) {
            const int a = (k + 1) % 3, c2 = (k + 2) % 3;
            const float e = (x[c2] - x[a]) * (qy - y[a]) - (y[c2] - y[a]) * (qx - x[a]);
            in = e > 0.f || (e == 0.f && owns(k));
            b[k] = e / area;
          }
          if (!in) continue;
          const float u = b[0] * v[0]->u + b[1] * v[1]->u + b[2] * v[2]->u, vv = b[0] * v[0]->v + b[1] * v[1]->v + b[2] * v[2]->v;
          float t[4] = {1.f, 1.f, 1.f, 1.f};
          if (has_tex) {
            const int tx = std::min(int(tex->w) - 1, std::max(0, int(std::floor(u * float(tex->w))))), ty = std::min(int(tex->h) - 1, std::max(0, int(std::floor(vv * float(tex->h)))));
            const uint8_t* s = &tex->rgba[(size_t(ty) * tex->w + size_t(tx)) * 4];
            for (int c = 0; c < 4; ++c) t[c] = float(s[c]) / 255.f;
          }
          float src[4];
          for (int c = 0; c < 4; ++c) src[c] = (b[0] * col[0][c] + b[1] * col[1][c] + b[2] * col[2][c]) * t[c];
          uint8_t* dst = &px[(size_t(py) * W + size_t(pxl)) * 4];
          const float a = std::min(1.f, std::max(0.f, src[3]));
          for (int c = 0; c < 3; ++c) dst[c] = uint8_t(std::lround(std::min(1.f, std::max(0.f, src[c] * a + float(dst[c]) / 255.f * (1.f - a))) * 255.f));
          dst[3] = uint8_t(std::lround(std::min(1.f, a + float(dst[3]) / 255.f * (1.f - a)) * 255.f));
        }
    }
  }
}

struct RdrModel : GpuModelData {
  rdr_scene::FrontEnd* fe = nullptr;
  int id = -1;
  std::vector<uint8_t> cube;  // S115 V1WINDOW: per texture, 1 = a cube map (never lent to the UI: the overlay samples 2D)
  PickModel pick;             // S115 V6PICK: the ID pass's own geometry of this model (pick_own.h)
  ~RdrModel() override {
    if (fe && id >= 0) fe->ReleaseModel(id);
  }
};

class RendererOwn final : public Renderer, public ui::OwnUiHost {
 public:
  ~RendererOwn() override {
    if (r_) r_->WaitIdle();  // S115 V1WINDOW: the windowed frames in flight are done before the models (ReleaseModel needs an idle GPU) and the frame image go
    models_.clear();  // releases the front-end's models while it is alive
    rdr_scene::ShaderReload::Shutdown();  // S101 lane24: the watcher thread stops before anything it reads is torn down
    if (fe_) std::fprintf(stderr, "[own] validation errors: %llu\n", static_cast<unsigned long long>(fe_->validation_errors()));
  }
  const char* BackendName() const override { return "own"; }

  // S115 V1WINDOW: a window = the renderer's swapchain on Surface::native_window (an HWND, or an ANativeWindow* asked again each frame through
  // native_current); no window = hidden (shots only, as renderer_rdr.cpp).
  bool Init(const Surface& s, int w, int h, std::string& err) override {
    rdr::RendererOptions o;
    o.validation = Switches().rdr_validation;   // S115 GETENVARGS: --rdr-validation N (viewer_switches.h)
    if (s.Windowed()) {
      if (!s.native_window) {
        err = "own backend: this window gives no native handle (Surface::native_window)";
        return false;
      }
      o.window.instance = s.native_instance, o.window.window = s.native_window;
      if (s.native_current) {
        native_current_ = s.native_current;
        o.window.current = [](void* user) -> void* { return static_cast<RendererOwn*>(user)->native_current_(); };
        o.window.current_user = this;
      }
      windowed_ = true;
    }
    r_ = rdr::Renderer::Create(o, err);
    if (!r_) { err = "own backend: " + err; return false; }
    rdr_scene::FrontEndOptions fo;
    if (Switches().plant_no_textures) fo.textures = false;   // the selftest's planted fault (--plant-no-textures)
    no_palette_ = Switches().plant_no_palette;                // S101 lane 13: the wrestler selftest's planted fault, bind pose (--plant-no-palette)
    rdr_scene::ShaderReload::ConfigureFromEnvironment();  // S101 lane24: --shader_dir DIR (viewer_main sets WWE_SHADER_DIR); null in every normal run
    fe_ = std::make_unique<rdr_scene::FrontEnd>(*r_, fo);
    pick_ = std::make_unique<OwnPick>(*r_);   // S115 V6PICK
    adapter_ = r_->device_name();
    w_ = w, h_ = h;
    return true;
  }
  void Resize(int w, int h) override { w_ = w, h_ = h; }  // (the frame image follows at the next DrawFrame; the swapchain rebuilds itself)
  // S115 V1WINDOW: one windowed frame: the UI first (ui::Draw -> SetUiList: its list goes to this frame's present), the content into the frame image,
  // the present of that image with the UI over it. shown_ = the present was accepted (rdr::g_presented moved): a minimised window, a swapchain
  // being rebuilt or a lost device show nothing.
  void DrawFrame(const Camera& cam) override {
    shown_ = false;
    if (!r_ || !windowed_ || rdr::DeviceLost() || w_ <= 0 || h_ <= 0 || !EnsureFrameImage()) return;
    if (overlay_) overlay_();
    fb_.Begin(++tick_);
    DrawContent(cam, fb_, frame_, w_, h_);
    PickAfterContent(cam, fb_, frame_, w_, h_);   // S115 V6PICK: the hover read-back and the outline + glow, after the content, before the present draws the UI
    rdr::PresentOp p;
    p.source.image = frame_;
    p.source_rect = rdr::Rect{0, 0, uint32_t(w_), uint32_t(h_)};
    fb_.Present(p);
    const rdr::Frame f = fb_.Finish();
    const uint64_t before = rdr::g_presented.load(std::memory_order_relaxed);
    r_->RenderFrame(f);
    shown_ = rdr::g_presented.load(std::memory_order_relaxed) != before;
  }
  // S115 V1WINDOW: the presented picture with the UI: the frame image as the last DrawFrame left it (ReadImage waits for the GPU) with the UI's
  // current list drawn over it on the CPU (RasterOverlay; the swapchain's own images are never read). Called from the UI's Draw (ui_shot), after this
  // frame's list was set and before this frame renders: the picture is the last frame's content, the UI this frame's (ui_shot waits 4 frames).
  bool GrabBackBuffer(std::vector<uint8_t>& bgra, int& w, int& h, std::string& err) override {
    if (!r_ || !windowed_ || frame_ == rdr::kNoImage) { err = "own: no window frame drawn yet"; return false; }
    std::vector<uint8_t> rgba;
    uint32_t fw = 0, fh = 0;
    rdr::ImageRef ref;
    ref.image = frame_;
    if (!r_->ReadImage(ref, rgba, fw, fh) || rgba.size() < size_t(fw) * fh * 4) { err = "own: the frame image could not be read back"; return false; }
    if (ui_list_) {
      std::map<uint32_t, CpuTex> read;
      RasterOverlay(*ui_list_, rgba.data(), fw, fh, [&](uint32_t id) -> const CpuTex* {
        if (id == 0) return nullptr;  // (the renderer's plain white)
        auto it = read.find(id);
        if (it == read.end()) {
          CpuTex t;
          const auto ut = ui_tex_.find(id);
          if (ut != ui_tex_.end()) {
            rdr::ImageRef tr;
            tr.image = ut->second.image;
            if (!r_->ReadImage(tr, t.rgba, t.w, t.h)) t = CpuTex();  // (a block-compressed scene texture may not read back: drawn white)
          }
          it = read.emplace(id, std::move(t)).first;
        }
        return &it->second;
      });
    }
    w = int(fw), h = int(fh);
    bgra.resize(size_t(fw) * fh * 4);
    for (size_t i = 0; i + 3 < bgra.size(); i += 4) bgra[i] = rgba[i + 2], bgra[i + 1] = rgba[i + 1], bgra[i + 2] = rgba[i], bgra[i + 3] = 255;
    return true;
  }
  std::string Timing(const Camera&, int, int, int, std::string& err, bool) override { err = "own: timing is not implemented"; return ""; }
  bool DeviceLost() const override { return rdr::DeviceLost(); }  // S115 V1WINDOW: the renderer's own lost-device mark (breadcrumbs.h)
  // S115 V1WINDOW: the ASSETS tab's picture of texture `tex` of model `model`: the front-end's own image, LENT to the overlay (never copied, never
  // destroyed by it: rdr::Renderer::SetOverlayImage borrowed); the ids are taken back before any model is released (BeforeModelsDrop). A live texture
  // (tron video, the light-map page) is not lent: the screen pool may move it to another image.
  uint64_t UiTexture(size_t model, size_t tex) override {
    if (!r_ || !fe_ || !windowed_ || model >= models_.size()) return 0;
    const GpuModel& gm = models_[model];
    if (tex >= gm.tex_info.size() || gm.tex_info[tex].live) return 0;
    const auto key = std::make_pair(model, tex);
    if (const auto it = lent_.find(key); it != lent_.end()) return it->second;
    const RdrModel* rm = static_cast<const RdrModel*>(gm.gpu.get());
    if (!rm || rm->id < 0 || (tex < rm->cube.size() && rm->cube[tex])) return 0;
    const uint64_t image = fe_->TextureImage(rm->id, tex);  // (the front-end's image id; 0 = none)
    if (!image) return 0;
    const rdr::ImageId im = rdr::ImageId(image);
    const uint32_t id = kLentIds | (next_lent_++ & ~kLentIds);
    r_->SetOverlayImage(id, im, true);
    lent_[key] = id;
    ui_tex_[id] = UiTex{im, true};
    return id;
  }
  int AddSpriteTexture(const assets::Texture&) override { return -1; }

  // ---- ui::OwnUiHost (S115 V1WINDOW: ui_backend_rdr.cpp) ----
  void SetUiList(std::shared_ptr<const rdr::OverlayList> list) override {
    ui_list_ = list;
    if (r_) r_->SetOverlay(std::move(list));
  }
  uint32_t MakeUiTexture(const uint8_t* rgba, int w, int h) override {
    if (!r_ || !rgba || w <= 0 || h <= 0 || w > 16384 || h > 16384 || next_ui_ >= kLentIds) return 0;
    const rdr::ImageId im = r_->MakeOverlayTexture(uint32_t(w), uint32_t(h), rgba);
    if (im == rdr::kNoImage) return 0;
    const uint32_t id = next_ui_++;
    r_->SetOverlayImage(id, im);
    ui_tex_[id] = UiTex{im, false, w, h};
    return id;
  }
  bool UpdateUiTexture(uint32_t id, const uint8_t* rgba, int w, int h) override {
    const auto it = ui_tex_.find(id);
    if (!r_ || !rgba || it == ui_tex_.end() || it->second.lent || it->second.w != w || it->second.h != h) return false;
    r_->UpdateImage(it->second.image, 0, 0, rgba, size_t(w) * size_t(h) * 4);  // (staged; the next frame's upload writes it, ordered after the frames that read it)
    return true;
  }
  void FreeUiTexture(uint32_t id) override {
    const auto it = ui_tex_.find(id);
    if (!r_ || it == ui_tex_.end() || it->second.lent) return;
    r_->RemoveOverlayTexture(id);  // (the image is destroyed after the frames in flight; a list still naming the id draws white)
    ui_tex_.erase(it);
  }

  bool ShotPixels(const Camera& cam, int w, int h, std::vector<uint8_t>& px, std::string& err) override {
    if (!fe_) { err = "own: not initialised"; return false; }
    if (!table_tried_) {   // S111 OLDCHAIN: the game's effect tables from the viewer's own game files, once, before the first draw: a wrestler is drawn only with its table row (a failure = one loud line, every wrestler draw a counted hole)
      table_tried_ = true;
      rdr_scene::read_rule::PublishFromViewerFiles(ViewerGameFiles(), [](const std::string& s) { rdr::Log("%s", s.c_str()); });
    }
    const FrameCB fcb = MakeFrameCB(cam, w, h);
    rdr_scene::SceneFrame f;
    f.width = uint32_t(w), f.height = uint32_t(h);
    // The viewer's matrices are D3D-style row vectors (clip = p * VP): the same layout as the scene record's Mat4. `view` holds the combined
    // matrix and `proj` the identity (SCENE_RECORD.md proposal: Camera gains a combined option).
    std::memset(&f.camera.view, 0, sizeof f.camera.view);  // (Mat4 has no initialiser: zero both before filling)
    std::memset(&f.camera.proj, 0, sizeof f.camera.proj);
    std::memcpy(f.camera.view.m, fcb.viewProj.m, sizeof f.camera.view.m);
    for (int i = 0; i < 4; ++i) f.camera.proj.m[i * 5] = 1.f;
    f.camera.flags = rdr_scene::kCamViewIsViewProj;   // S111 VIEWROWS review: declared (as scene_record_out.cpp does), so View (c52-c54) takes the axes from the product, never this `view` as a world -> view
    f.camera.eye[0] = fcb.cam[0], f.camera.eye[1] = fcb.cam[1], f.camera.eye[2] = fcb.cam[2];
    // S101 lane 34: the display curve, as vk does (WWE_RDR_NO_GAMMA=1 is the planted fault: the old washed-out picture)
    const bool curve = gamma_ && look_lit_ && debug_ == 0 && !EnvOn("WWE_RDR_NO_GAMMA");  // (review F: debug views show the raw scene, as vk's renderer.cpp)
    for (int k = 0; k < 3; ++k) f.clear[k] = curve ? DisplayCurveInverse(clear_rgb_[k]) : clear_rgb_[k];
    // S101 lane 15 (entrances): the entrance rule (LM variants on the ring / prop classes) and each model's light sets as the entrance rig rewrote them this frame
    // (GpuModel::lights, the lighting editor's edits applied as MakeDrawCB does). WWE_RDR_NO_ENT_LIGHTS=1: the sets the models were added with (the selftest's planted fault).
    f.entrance = entrance_ && fx_.ent_lm;
    f.entrance_bg = fx_.ent_lm_bg;
    const bool no_ent_lights = EnvOn("WWE_RDR_NO_ENT_LIGHTS");
    for (size_t mi = 0; mi < models_.size() && !no_ent_lights; ++mi) {
      const GpuModel& gm = models_[mi];
      const RdrModel* rm = static_cast<const RdrModel*>(gm.gpu.get());
      if (!rm || rm->id < 0 || gm.lights.empty()) continue;
      rdr_scene::ModelLights ml;
      ml.asset = uint32_t(rm->id);
      ml.sets = gm.lights;
      if (!EnvOn("WWE_RDR_NO_MESH_SETS"))  // (the planted fault: the belt / carried-prop meshes keep the file's set choice: the S98 dull-belt class)
        for (const GpuMesh& me : gm.meshes) ml.mesh_set.push_back(int16_t(me.light));  // (gm.meshes is in the front-end's source-mesh order: both skip the same meshes)
      if (!set_edits_.empty())
        for (size_t k = 0; k + 1 < ml.sets.size(); ++k) {
          const int eid = ml.sets[k].edit_id == -2 ? ml.sets[k].id : ml.sets[k].edit_id;
          const auto ed = eid >= 0 ? set_edits_.find(eid) : set_edits_.end();
          if (ed != set_edits_.end()) ml.sets[k] = ed->second;
        }
      f.model_lights.push_back(std::move(ml));
    }
    for (const GpuModel& gm : models_) {
      const RdrModel* rm = static_cast<const RdrModel*>(gm.gpu.get());
      if (!rm || rm->id < 0) continue;
      rdr_scene::Object o;
      o.asset = uint32_t(rm->id);
      o.klass = rdr_adapter::DrawClass::ModelPart;
      // The model's place: turned about Y (x' = x cos + z sin, z' = -x sin + z cos), then moved by its offset.
      float* m = o.world.m;
      std::memset(m, 0, sizeof o.world.m);
      m[0] = gm.rot_cos, m[2] = -gm.rot_sin, m[5] = 1.f, m[8] = gm.rot_sin, m[10] = gm.rot_cos, m[15] = 1.f;
      m[12] = gm.offset[0], m[13] = gm.offset[1], m[14] = gm.offset[2];
      // S101 lane 13 (wrestlers): the pose (the viewer's skin palette, one matrix per skeleton node), the light set of the wrestler's draws, and the
      // meshes the viewer does not draw (the eyelid layer) switched off through the mesh mask.
      if (gm.has_bones && !no_palette_ && !gm.skin_cpu.empty()) {
        o.flags |= rdr_scene::kObjSkinned;
        o.bones_first = uint32_t(f.bones.size()), o.bones_count = uint32_t(gm.skin_cpu.size());
        for (const assets::Matrix& mtx : gm.skin_cpu) {
          rdr_scene::Mat4 m4;
          std::memcpy(m4.m, mtx.data(), sizeof m4.m);
          f.bones.push_back(m4);
        }
      }
      for (size_t k = 0; k < gm.meshes.size() && k < 64; ++k)
        if (gm.meshes[k].lid_layer && !lid_layer_on_) (k < 32 ? o.mesh_mask_lo : o.mesh_mask_hi) &= ~(1u << (k & 31));
      if (gm.has_wrestler) {
        for (const GpuMesh& me : gm.meshes) {
          DrawCB dcb;
          DrawTex dt;
          if (me.material < 0 || !gm.materials[size_t(me.material)].wrestler || !MakeDrawCB(gm, me, false, false, dcb, dt)) continue;
          o.light_set = uint32_t(f.light_sets.size());
          f.light_sets.push_back(LightSetFromDraw(dcb));
          break;
        }
      }
      f.objects.push_back(o);
    }
    std::vector<uint8_t> rgba;
    fe_->ResetCoverage();
    // S101 lane 34: the post pass, with the viewer's look settings (the same PostParams / BuildPostPlan the vk backend runs on: depth of field, haze, and in
    // entrances bloom + glare). The display curve below stays the last step. WWE_RDR_NO_POST=1: off (the A/B).
    rdr_scene::PostParams rp;
    const bool post_wanted = look_lit_ && debug_ == 0 && !EnvOn("WWE_RDR_NO_POST") && (fx_.dof || (haze_ && look_lit_) || (entrance_ && (fx_.bloom || fx_.glare)));
    if (post_wanted) {
      const PostParams vp = MakePostParams(fcb);
      const std::vector<PostStep> plan = BuildPostPlan(vp, w, h);
      const PostCB* cb = nullptr;
      for (const PostStep& st : plan)
        if (!st.mark && st.ps == PostShader::kCombine) cb = &st.cb;
      rp = rdr_scene::DefaultPostParams(uint32_t(w), uint32_t(h), entrance_);
      rp.dof = vp.dof, rp.fog = vp.haze;
      rp.bloom = vp.entrance && vp.bloom != 0.f, rp.glare = vp.entrance && vp.glare != 0.f;
      if (rp.glare) rp.bloom = true;
      if (cb) {
        std::memcpy(rp.DOFParam, cb->c20, 16), std::memcpy(rp.DOFParam2, cb->c21, 16);
        std::memcpy(rp.RGB, cb->haze_col, 16);
        rp.Alpha[0] = cb->haze_p[0], rp.ZAdj[0] = cb->haze_p[1];
        rp.dof_param2_down[0] = cb->c21[0], rp.dof_param2_down[1] = cb->c21[1];
      }
      rp.BloomScale[0] = vp.bloom, rp.StarScale[0] = vp.glare;
      // review B: the bloom chain starts from the depth of field's blurred picture: with DoF off there is no bloom / glare on rdr (the shot must not fail)
      if (!rp.dof) rp.bloom = rp.glare = false;
      // review C: the near blur (the match's c21.x = 0.991855) is off in the viewer unless asked for (fx_.dof_near, like vk): x = 0 turns the near branch of the combine off
      if (!vp.dof_near) rp.DOFParam2[0] = 0.f, rp.dof_param2_down[0] = 0.f;
      rp.depth_from_viewer = true, rp.proj_q = vp.q, rp.proj_nq = vp.nq;
      f.post = &rp;
      std::fprintf(stderr, "[own][post] pass on: dof %d haze %d bloom %d glare %d near blur %d (c21.x %.6g) depth from viewer q %.6g nq %.6g\n", rp.dof, rp.fog, rp.bloom, rp.glare, vp.dof_near ? 1 : 0,
                   rp.DOFParam2[0], rp.proj_q, rp.proj_nq);
    }
    if (!fe_->RenderToPixels(f, rgba, err)) return false;
    if (curve) {  // S101 lane 34: the display-gamma curve, last (a 256-entry table: the colour target is RGBA8)
      uint8_t lut[256];
      for (int i = 0; i < 256; ++i) lut[i] = uint8_t(std::lround(std::min(std::max(DisplayCurve(float(i) / 255.f), 0.f), 1.f) * 255.f));
      for (size_t i = 0; i + 3 < rgba.size(); i += 4) rgba[i] = lut[rgba[i]], rgba[i + 1] = lut[rgba[i + 1]], rgba[i + 2] = lut[rgba[i + 2]];
    }
    px.resize(rgba.size());
    for (size_t i = 0; i + 3 < rgba.size(); i += 4) px[i] = rgba[i + 2], px[i + 1] = rgba[i + 1], px[i + 2] = rgba[i], px[i + 3] = 255;
    std::fprintf(stderr, "[own] shot %dx%d: validation errors so far: %llu\n%s", w, h, static_cast<unsigned long long>(fe_->validation_errors()), fe_->CoverageText().c_str());
    return true;
  }

 protected:
  std::unique_ptr<GpuModelData> NewModelData() override {
    auto d = std::make_unique<RdrModel>();
    d->fe = fe_.get();
    d->pick.Bind(r_.get());   // S115 V6PICK
    return d;
  }
  // S101 lane 6: the whole model, once (assets by name, our loaders' host formats).
  void OnModelAdded(GpuModelData& d, const assets::Model& m) override {
    auto& rm = static_cast<RdrModel&>(d);
    if (!fe_) return;
    std::vector<std::string> warnings;
    rm.id = fe_->AddModel(m, warnings);
    for (const assets::Texture& t : m.textures) rm.cube.push_back(t.faces != 1 ? 1 : 0);  // S115 V1WINDOW (UiTexture)
    for (const std::string& w : warnings) std::fprintf(stderr, "[own] %s\n", w.c_str());
  }
  bool UploadTexture(GpuModelData&, const assets::Texture&, std::vector<std::string>&) override { return true; }  // (done in OnModelAdded)
  // S115 V6PICK: the placements, meshes and palette also feed the ID pass's own geometry (pick_own.h PickModel); `buf` = the mesh's slot there (GpuMesh::buf).
  bool UploadPlacement(GpuModelData& d, const std::vector<assets::Matrix>& transforms, std::string&) override {
    static_cast<RdrModel&>(d).pick.AddPlacement(transforms);
    return true;
  }
  bool UploadMesh(GpuModelData& d, const assets::Mesh& m, int& buf, std::string&) override {
    buf = static_cast<RdrModel&>(d).pick.AddMesh(m);
    ++nbuf_;
    return true;
  }
  bool FinishModel(GpuModelData& d, std::string&) override {
    static_cast<RdrModel&>(d).pick.Upload();   // (a failed buffer leaves that model unpickable; the model itself is added)
    return true;
  }
  // S101 lane 13: the palette itself is read from GpuModel::skin_cpu at every shot (it is the viewer's posed skin); nothing to upload here.
  bool UploadBones(GpuModel& g, const std::vector<assets::Matrix>& full, std::string&) override {
    g.has_bones = true, g.bone_count = full.size();
    if (auto* rm = static_cast<RdrModel*>(g.gpu.get())) rm->pick.SetPalette(full);   // S115 V6PICK: posed on the CPU only when a pick / highlight needs it
    return true;
  }
  void DropBones(GpuModel& g) override {
    if (auto* rm = static_cast<RdrModel*>(g.gpu.get())) rm->pick.SetPalette({});   // S115 V6PICK
  }
  // S101 lane 15 (entrances): the tron video frames and the stage light-map page (the viewer's live textures) go up as new pictures.
  bool UpdateTexture(GpuModel& g, size_t slot, int w, int h, const uint8_t* rgba) override {
    const RdrModel* rm = static_cast<const RdrModel*>(g.gpu.get());
    if (!fe_ || !rm || rm->id < 0 || w <= 0 || h <= 0) return false;
    if (EnvOn("WWE_RDR_NO_LIVE")) return true;  // the entrance selftest's planted fault: a video surface that is never uploaded (a stale / black tron)
    return fe_->UpdateTexture(rm->id, slot, uint32_t(w), uint32_t(h), rgba);
  }
  void DropSpriteTextures() override {}
  // S115 V6PICK: PickAt (hidden or windowed): the ID pass alone at w x h in a frame of its own, waited for (pick_pass.h PickNow), the words at (x, y) decoded as the old
  // backends did (Renderer::DecodeId).
  PickHit PickRead(const Camera& cam, int w, int h, int x, int y, std::string& err) override {
    if (!pick_) { err = "own: not initialised"; return PickHit(); }
    pick_->Build(models_, PickSource());
    const FrameCB fcb = MakeFrameCB(cam, w, h);
    rdr_scene::PickKey k;
    if (!pick_->Pass().PickNow(fcb.viewProj.m, uint32_t(w), uint32_t(h), x, y, k, err)) return PickHit();
    return DecodeId(k.id, k.instance);
  }
  // S115 V6PICK: a hover answer is in flight (HoverPending keeps the loop drawing until PollHover takes it); ClearHover drops the ones in flight.
  bool ReadbackPending() const override { return pick_ && pick_->Pass().HoverInFlight(); }
  void DropPendingReadbacks() override {
    if (pick_) pick_->Pass().DropHover();
  }
  // S115 V1WINDOW: the lent ASSETS-tab ids are taken back before any model goes (their images are the front-end's: UiTexture), after the GPU is idle.
  void BeforeModelsDrop() override {
    if (!r_) return;
    r_->WaitIdle();
    for (const auto& kv : lent_) r_->RemoveOverlayTexture(kv.second), ui_tex_.erase(kv.second);
    lent_.clear();
  }

 private:
  // S115 V1WINDOW: THE call site of the frame's content (lane V2 WRITER fills it: the viewer's scene record drawn by the game's entry into `target`,
  // w x h RGBA8, presented as it is with the UI over it). Until then: the clear colour (display values; the present's display curve is the identity).
  void DrawContent(const Camera& cam, rdr::FrameBuilder& fb, rdr::ImageId target, int w, int h) {
    (void)cam, (void)w, (void)h;
    rdr::TargetsOp t;
    t.color[0].image = target;
    t.color_count = 1;
    fb.SetTargets(t);
    rdr::ClearOp c;
    c.flags = rdr::kClearColor;
    c.full = 1;
    c.color[0] = clear_rgb_[0], c.color[1] = clear_rgb_[1], c.color[2] = clear_rgb_[2], c.color[3] = 1.f;
    fb.Clear(c);
  }
  // S115 V1WINDOW: the frame image at the window's size (remade when it changes; the old one is destroyed after the frames in flight).
  bool EnsureFrameImage() {
    if (frame_ != rdr::kNoImage && frame_w_ == w_ && frame_h_ == h_) return true;
    if (frame_ != rdr::kNoImage) r_->DestroyImage(frame_), frame_ = rdr::kNoImage;
    rdr::ImageDesc d;
    d.width = uint16_t(std::min(w_, 16384)), d.height = uint16_t(std::min(h_, 16384));
    d.format = rdr::Format::RGBA8;
    d.usage = uint8_t(rdr::kUsageTarget | rdr::kUsageSampled);
    frame_ = r_->CreateImage(d);
    if (frame_ == rdr::kNoImage) {
      if (!said_frame_) said_frame_ = true, std::fprintf(stderr, "[own] the %dx%d frame image could not be made: nothing is drawn\n", w_, h_);
      return false;
    }
    r_->SetImageClass(frame_, rdr::kGpuFrame);
    frame_w_ = w_, frame_h_ = h_;
    return true;
  }
  // S115 V6PICK (pick_own.h, src\renderer_scene\pick_pass.h): click-to-inspect on the window's frame. The newest hover answer read back from an earlier frame becomes
  // HoverHit; then, only when a hover answer is asked (RequestHover) or a part is highlighted (SetHighlight), the ID pass, the hover read-back and the outline + glow are
  // recorded onto `target` after its content (the post output once the scene lanes draw it), before the present draws the UI over it.
  void PickAfterContent(const Camera& cam, rdr::FrameBuilder& fb, rdr::ImageId target, int w, int h) {
    if (!pick_) return;
    rdr_scene::PickPass& pp = pick_->Pass();
    pp.SetEpoch(models_gen_);
    rdr_scene::PickKey got;
    if (pp.PollHover(got)) hover_hit_ = DecodeId(got.id, got.instance);
    bool sel = false, hov = false;
    const bool lit = HighlightWanted(sel, hov);
    const bool ask = hover_req_;
    hover_req_ = false;
    pp.SetHighlight(sel ? OwnPick::KeyOf(hl_sel_) : rdr_scene::PickKey(), hov ? OwnPick::KeyOf(hl_hover_) : rdr_scene::PickKey(), OwnPick::LookOf(MakeCompCB(w, h, sel, hov)));
    pp.SetHover(ask, hover_x_, hover_y_);
    if (!lit && !ask) return;
    pick_->Build(models_, PickSource());
    const FrameCB fcb = MakeFrameCB(cam, w, h);
    rdr_scene::StageCtx ctx;
    ctx.view_proj = fcb.viewProj.m, ctx.eye = fcb.cam;
    ctx.color = target;
    ctx.width = uint32_t(w), ctx.height = uint32_t(h);
    ctx.renderer = r_.get();
    pp.Record(rdr_scene::Stage::AfterPost, ctx, fb);
  }
  // S115 V6PICK: how the pick reaches this backend's model data: the PickModel, the front-end's picture of a texture (2D only: the cut-out clip samples it), what is skipped.
  OwnPick::Source PickSource() {
    OwnPick::Source s;
    s.model = [](const GpuModel& g) -> PickModel* { return g.gpu ? &static_cast<RdrModel*>(g.gpu.get())->pick : nullptr; };
    s.texture = [this](const GpuModel& g, int tex) -> rdr::ImageId {
      const RdrModel* rm = static_cast<const RdrModel*>(g.gpu.get());
      if (!fe_ || !rm || rm->id < 0 || tex < 0 || (size_t(tex) < rm->cube.size() && rm->cube[size_t(tex)])) return rdr::kNoImage;
      return rdr::ImageId(fe_->TextureImage(rm->id, size_t(tex)));
    };
    s.skip = [this](const GpuModel& g, size_t k) { return PickSkip(g, k) || (g.meshes[k].lid_layer && !lid_layer_on_); };
    return s;
  }

  std::unique_ptr<rdr::Renderer> r_;
  std::unique_ptr<rdr_scene::FrontEnd> fe_;
  std::unique_ptr<OwnPick> pick_;   // S115 V6PICK (destroyed before fe_ and r_; the models' PickModels are cleared in the destructor's body, r_ still alive)
  int nbuf_ = 0;
  bool no_palette_ = false;
  bool table_tried_ = false;   // S111 OLDCHAIN: ShotPixels asked for the effect tables
  // S115 V1WINDOW: the window
  bool windowed_ = false, said_frame_ = false;
  std::function<void*()> native_current_;
  rdr::FrameBuilder fb_;
  rdr::ImageId frame_ = rdr::kNoImage;
  int frame_w_ = 0, frame_h_ = 0;
  uint64_t tick_ = 0;
  // S115 V1WINDOW: the UI's overlay textures by id: the backend's own (1..) and the lent scene textures (kLentIds and up)
  struct UiTex { rdr::ImageId image = rdr::kNoImage; bool lent = false; int w = 0, h = 0; };
  static constexpr uint32_t kLentIds = 0x80000000u;
  std::unordered_map<uint32_t, UiTex> ui_tex_;
  std::map<std::pair<size_t, size_t>, uint32_t> lent_;  // (model, texture) -> id
  uint32_t next_ui_ = 1, next_lent_ = 1;
  std::shared_ptr<const rdr::OverlayList> ui_list_;
};

}  // namespace

std::unique_ptr<Renderer> MakeRendererOwn() { return std::make_unique<RendererOwn>(); }

}  // namespace view
