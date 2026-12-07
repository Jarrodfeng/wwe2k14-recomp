// S115 V6PICK (docs\research\s115\V6PICK.md; VIEWRDR.md section 5 lane V6): click-to-inspect on our renderer. The Arena Viewer's ID pass, its no-drain 1x1 read-back
// and the selection outline + hover glow, as a StageHook (stage_hook.h) that records at Stage::AfterPost onto StageCtx::color: the outline lands on the finished picture,
// before the UI (the old D3D11 / Vulkan backends' HighlightPass, src\assets\view\pick.cpp, did the same after their post chain).
// It knows nothing of the viewer: its owner (src\assets\view\pick_own.cpp OwnPick) hands it the frame's draws (geometry it uploaded itself, one id word per mesh) and the
// two highlighted copies; ids are 32-bit words the owner chooses (0 = background).
//   ID pass  : every draw into two RGBA8 targets (the mesh word, the copy's instance word + 1; rdr_pick.vert / rdr_pick.frag) with its own depth, cleared each time.
//              Only the pixel under the cursor is shaded (a scissor) when just a hover answer is wanted; the whole picture when an outline is drawn (the outline reads it).
//   hover    : that pixel of both targets copied into a 2x1 image (one of three in turn) and read back with rdr::Renderer::QueueReadback (no wait); PollHover takes
//              the newest answer a frame or two later.
//   outline  : rdr_outline.frag over the whole picture (rdr_fullscreen.vert), premultiplied over StageCtx::color (alpha kept).
//   PickNow  : hidden mode (no window, the viewer's `pick` command): the ID pass alone in a frame of its own, waited for, the texel read with ReadTexelsRaw.
// Render thread (the one that calls rdr::Renderer::RenderFrame). Nothing is made or drawn until one of them is asked for.
#pragma once
#include <cstdint>
#include <string>
#include <vector>

#include "stage_hook.h"

namespace rdr_scene {

// One vertex of the ID pass's own geometry (binding 0, 24 bytes).
struct PickVertex {
  float pos[3];
  float uv[2];
  float alpha;   // the vertex colour's alpha, 0..1
};

// One mesh to draw into the ID targets.
struct PickDraw {
  rdr::BufferRange vertex;            // PickVertex
  rdr::BufferRange index;             // 32-bit indices
  uint32_t index_count = 0;
  rdr::BufferRange instance;          // per copy: a row-vector 4x4 (16 floats, translation in 12..14), applied before `world`
  uint32_t instances = 1;
  float world[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};   // row vectors: the model's place (after the copy's matrix, before the camera)
  uint32_t id = 0;                    // the mesh word written (never 0)
  bool clip = false;                  // clip where alpha_map alpha x vertex alpha < 0.5 (cut-out / see-through materials)
  rdr::ImageId alpha_map = rdr::kNoImage;   // kNoImage = white
};

// Which copy of which mesh: the two words the ID pass writes at a pixel (0, 0 = background).
struct PickKey {
  uint32_t id = 0, instance = 0;
  bool valid() const { return id != 0; }
};

// The outline's look (the old CompCB's colours and radii, src\assets\view\renderer.cpp Renderer::MakeCompCB).
struct OutlineLook {
  float sel[4] = {0, 0, 0, 0};   // rgb, a = strength (0 = none)
  float hov[4] = {0, 0, 0, 0};
  float glow_px = 11.f, outline_px = 1.2f;
};

class PickPass final : public StageHook {
 public:
  explicit PickPass(rdr::Renderer& renderer);
  ~PickPass() override;
  const char* Name() const override { return "pick"; }

  // The draws of the next Record / PickNow (the owner rebuilds them before each).
  std::vector<PickDraw>& Draws() { return draws_; }
  // The next Record answers the id under (x, y) of its picture (a read-back, a frame or two late). want = false: nothing asked.
  void SetHover(bool want, int x, int y) { hover_want_ = want, hover_x_ = x, hover_y_ = y; }
  // The copies the outline (sel) and the glow (hov) are drawn for; a key that is not valid = none.
  void SetHighlight(const PickKey& sel, const PickKey& hov, const OutlineLook& look) { sel_ = sel, hov_ = hov, look_ = look; }
  // Answers read back are dropped unless queued under the current epoch (the owner moves it when its set of models changes).
  void SetEpoch(uint32_t epoch) { epoch_ = epoch; }

  // Stage::AfterPost only: the ID pass when a hover answer or an outline is wanted, the hover copy + read-back, the outline onto ctx.color.
  void Record(Stage stage, const StageCtx& ctx, rdr::FrameBuilder& fb) override;

  // The newest hover answer that came back since the last call (true), never waiting. Render thread.
  bool PollHover(PickKey& out);
  bool HoverInFlight() const;
  void DropHover();   // forget every answer queued or in flight

  // Hidden: the ID pass alone at w x h with `view_proj` (16 floats, row vectors), waited for, and the words at pixel (x, y).
  bool PickNow(const float* view_proj, uint32_t w, uint32_t h, int x, int y, PickKey& out, std::string& err);

  static constexpr uint64_t kTagBase = 0x5049434B00000000ull;   // "PICK": the read-back tags of this pass (+ the slot)

 private:
  bool EnsurePrograms();
  // S112 OWNPIPES (docs\research\s112\OWNPIPES.md): the two draws' states. ONE function each: RecordIds / RecordOutline record with it and PreparePipelines declares it.
  rdr::DrawState IdState() const;
  rdr::DrawState OutlineState() const;
  void PreparePipelines();
  bool EnsureTargets(uint32_t w, uint32_t h);
  void RecordIds(rdr::FrameBuilder& fb, const float* view_proj, uint32_t w, uint32_t h, const rdr::Rect& scissor);
  void RecordOutline(rdr::FrameBuilder& fb, rdr::ImageId color, uint32_t w, uint32_t h);
  void QueueHover(rdr::FrameBuilder& fb, int x, int y);

  rdr::Renderer& r_;
  std::vector<PickDraw> draws_;
  bool hover_want_ = false;
  int hover_x_ = 0, hover_y_ = 0;
  PickKey sel_, hov_;
  OutlineLook look_;
  uint32_t epoch_ = 0;

  bool made_ = false, failed_ = false;
  uint16_t id_program_ = 0, id_layout_ = 0, outline_program_ = 0, empty_layout_ = 0;
  rdr::ImageId id_ = rdr::kNoImage, inst_ = rdr::kNoImage, depth_ = rdr::kNoImage, white_ = rdr::kNoImage;
  uint32_t tw_ = 0, th_ = 0;
  static constexpr int kSlots = 3;
  rdr::ImageId rb_[kSlots] = {rdr::kNoImage, rdr::kNoImage, rdr::kNoImage};
  bool pending_[kSlots] = {};
  bool dropped_[kSlots] = {};   // DropHover: this slot's answer is thrown away when it returns (an epoch mark could meet the next models_gen_)
  uint32_t pend_epoch_[kSlots] = {};
  uint64_t pend_seq_[kSlots] = {};
  uint64_t seq_ = 0;
};

}  // namespace rdr_scene
