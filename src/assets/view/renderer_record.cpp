// S115 V2WRITER: the "rdr_record" backend of the rdr build: hidden shots only, drawn through OwnScene (scene_draw_own.h: the viewer's scene written as
// a scene record and drawn by LiveSceneDraw::DrawLive, the game's own entry). It exists so the writer + draw path is proven and usable before lane V1's
// windowed "own" backend (renderer_own.cpp) calls OwnScene itself; once it does, this file and its MakeRenderer line go (V8's removal list at the latest).
#include <cstdio>
#include <cstdlib>
#include <memory>

#include "../../renderer/renderer.h"
#include "renderer.h"
#include "scene_draw_own.h"
#include "viewer_switches.h"  // S115 GETENVARGS: --rdr-validation

namespace view {
namespace {

struct RecordModel : GpuModelData {
  HeldRef hold;   // the model the drawer may load (released with the model)
};

class RendererRecord final : public Renderer {
 public:
  ~RendererRecord() override {
    if (r_) r_->WaitIdle();
    models_.clear();   // (their holds go before the OwnScene)
    scene_.reset();
  }
  const char* BackendName() const override { return "rdr_record"; }
  bool Init(const Surface& s, int w, int h, std::string& err) override {
    if (s.Windowed()) { err = "rdr_record backend: hidden shots only (run with --hidden); the window is the own backend's"; return false; }
    rdr::RendererOptions o;
    o.validation = Switches().rdr_validation;   // S115 GETENVARGS: --rdr-validation N (viewer_switches.h)
    r_ = rdr::Renderer::Create(o, err);
    if (!r_) { err = "rdr_record backend: " + err; return false; }
    scene_ = std::make_unique<OwnScene>(*r_);
    adapter_ = r_->device_name();
    w_ = w, h_ = h;
    return true;
  }
  void Resize(int w, int h) override { w_ = w, h_ = h; }
  void DrawFrame(const Camera&) override {}
  bool ShotPixels(const Camera& cam, int w, int h, std::vector<uint8_t>& px, std::string& err) override {
    if (!scene_) { err = "rdr_record: not initialised"; return false; }
    return scene_->ShotPixels(*this, cam, w, h, px, err);
  }
  bool GrabBackBuffer(std::vector<uint8_t>&, int&, int&, std::string& err) override { err = "rdr_record: no back buffer (hidden only)"; return false; }
  std::string Timing(const Camera&, int, int, int, std::string& err, bool) override { err = "rdr_record: timing is not implemented"; return ""; }
  bool DeviceLost() const override { return false; }
  uint64_t UiTexture(size_t, size_t) override { return 0; }
  int AddSpriteTexture(const assets::Texture&) override { return -1; }

 protected:
  std::unique_ptr<GpuModelData> NewModelData() override { return std::make_unique<RecordModel>(); }
  void OnModelAdded(GpuModelData& d, const assets::Model& m) override {
    if (scene_) static_cast<RecordModel&>(d).hold = scene_->Hold(m);
  }
  bool UploadTexture(GpuModelData&, const assets::Texture&, std::vector<std::string>&) override { return true; }  // (the drawer uploads the held model)
  bool UploadPlacement(GpuModelData&, const std::vector<assets::Matrix>&, std::string&) override { return true; }
  bool UploadMesh(GpuModelData&, const assets::Mesh&, int& buf, std::string&) override { buf = nbuf_++; return true; }
  bool UploadBones(GpuModel& g, const std::vector<assets::Matrix>& full, std::string&) override { g.has_bones = true, g.bone_count = full.size(); return true; }  // (the palette is GpuModel::skin_cpu, written into the record)
  void DropBones(GpuModel&) override {}
  bool UpdateTexture(GpuModel&, size_t, int, int, const uint8_t*) override { return false; }   // live textures (trons, the light-map page): lane V5's ScreenFeed
  void DropSpriteTextures() override {}
  PickHit PickRead(const Camera&, int, int, int, int, std::string& err) override { err = "rdr_record: picking is not implemented"; return PickHit(); }
  void BeforeModelsDrop() override { if (r_) r_->WaitIdle(); }

 private:
  std::unique_ptr<rdr::Renderer> r_;
  std::unique_ptr<OwnScene> scene_;
  int nbuf_ = 0;
};

}  // namespace

std::unique_ptr<Renderer> MakeRendererRecord() { return std::make_unique<RendererRecord>(); }

}  // namespace view
