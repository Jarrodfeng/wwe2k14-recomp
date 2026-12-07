// The renderer. Hand it images, buffers, programs and whole frames; it draws them.
// CreateImage / UpdateImage / CreateBuffer / UpdateBuffer / Destroy* may be called from any thread. RenderFrame belongs to one thread.
#pragma once
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "api.h"
#include "counts.h"  // S102 M1
#include "outside.h"  // S102 G5
#include "overlay.h"
#include "present_probe.h"  // S114 MALIDIAG (std only)
#include "rig_dump.h"  // S115 RIGTOOLS: the offline rigs' step dump and who box (std only)

namespace rdr {

struct RendererOptions {
  int validation = 0;             // 0 off; 1 core + synchronisation; 2 also best practices (the synchronisation part does NOT see shader accesses unless validation_shader_accesses)
  bool validation_shader_accesses = false;   // S112 RCOMPUTE review: synchronisation validation also sees the shaders' descriptor accesses (device.h DeviceOptions); offline units only (tools\renderer\compute_unit.cpp)
  int gpu_index = -1;
  bool instrument_stats = false;  // S102 G10 (review F11): rplay --draw-census 2 only: the device enables pipelineStatisticsQuery; the game never sets it
  NativeWindow window;            // window.window null: headless
  bool vsync = true;
  float render_scale = 1.0f;      // applied to images marked kUsageScaled
  // Settings parity S10b: DLSS. -1 off; 0 DLAA, 1 max performance, 2 balanced, 3 max quality, 4 ultra performance, 5 ultra quality (an
  // output no bigger than the render size is always DLAA). Needs streamline_dir (NVIDIA's runtime) and a device that runs DLSS.
  int dlss_mode = -1;
  std::string streamline_dir;
  bool present_sgsr = false;      // settings parity S10a: an upscaling present through SGSR 1 (rdr_present_sgsr.frag), else bilinear
  float sgsr_sharpness = 2.0f;    // SGSR's edge sharpness (the reference default)
  bool multiview = false;             // S102 C1 review F2: the start-time value of wwe2k14_rdr_prelight_layered (DeviceOptions::multiview)
  bool robust_buffers = false;  // S102 D1 (--wwe2k14_rdr_robust_buffers, StartOnly): the device enables robustBufferAccess (DeviceOptions::robust_buffers)
  bool exclusive_fullscreen = false;  // S102 G2b (--wwe2k14_rdr_exclusive_fullscreen, StartOnly, Windows): the window swapchain asks for VK_EXT_full_screen_exclusive at the panel's own mode (exclusive_policy.h)
  bool present_noclear = false;   // S102 G1 lever 2 (--wwe2k14_rdr_low_present_noclear under LOW): no full-panel clear, only the bars around the picture
  uint32_t present_offscreen_w = 0, present_offscreen_h = 0;  // S102 G2 (measurement, rplay --present-size WxH): no window, the present draws into images of this size (swapchain.h CreateOffscreen)
  bool present_fill = false;     // settings parity S5 (ultrawide / taller screens): the frame stretched to the window (anamorphic: the
                                  // reader squeezed the scene by the same factor), else fitted with bars
  uint32_t frames_in_flight = 2;
  // S100 phone 120 fix 2 (run s100ph4): the rate the display-timed presents are spaced at (the decoupled 120 sets 120). 0 = the swapchain's
  // reported refresh. Jarrod's phone reports 16.58 ms (60 Hz) even while it runs at 120 (the old renderer read the same while it presented
  // 120 a second in matches), so spacing by that reading held the 120 mode at 60.
  uint32_t present_hz = 0;
  // S101 lane22 (the replay farm): two timestamps around each frame's command buffer, read back with LastGpuNs(). Off by default (the game exe shares this file).
  bool gpu_timestamps = false;
  // S102 M1: per-frame, per-pass counts of the calls the renderer records (counts.h), read with LastFrameCounts(). Integer increments only; off in the game unless
  // --wwe2k14_rdr_counts, always on in rplay (--counts).
  bool counts = false;
  bool occlusion_precise = false;  // S102 G11 (F1): the device enables occlusionQueryPrecise and the frame trace's per-draw queries are precise (rplay --frame-trace only)
  // Lane 269: a test plant for the sanity check: 1 = the wrong tick period (x1000), 2 = results read straight after the submit. 0 = off.
  uint32_t gpu_timestamp_plant = 0;
  // S102 S0-3 (test only, needs gpu_timestamps): 3 = an EMPTY pass planted in the plane class, 4 = a SLOW pass (copies of a scratch buffer) planted in the rim class. 0 = off.
  uint32_t gpu_stamp_plant = 0;  // (S102 G5: 6 = an EXTRA queue submit of its own small buffer (a slow copy loop) before each frame's buffer: GPU work outside the stamped buffer, which the outside meter must show)
  // S101 lane 200 (dev only): pretend format features are missing so the fallbacks run on a full-feature GPU (format_caps.h bits). 0 = the device as it is.
  uint32_t format_caps_mask = 0;
  // S102 lane U1 (docs\renderer\TITLE_CARD_MALI.md): block-compressed textures (BC1-BC5) on a device that cannot sample them (Mali, Xclipse, Adreno 6xx) are made in
  // RGBA8 / R8 / RG8 and decoded on the CPU at upload (bc_decode.h). 0 = off (the old refusal by name), 1 = auto (only where the device lacks BC: nothing changes
  // on a device that has it), 2 = force (the offline proof on a PC).
  uint32_t bc_decode = 1;
  // 2026-11-18 (release entrance check): test-only. Every vkCreateGraphicsPipelines in BuildPipeline sleeps this many ms first (a slow driver compile simulated); 0 = off.
  uint32_t pipeline_delay_ms = 0;
  // S111 DYNSTATE (dyn_state.h, docs\renderer\DYNAMIC_STATE.md): which groups of draw state are set per draw instead of baked into each pipeline, where the device can
  // (bit 0 = cull / front face / depth test, write, compare; bit 1 = blend enable, equation, colour write mask). 0 = none: the pipeline key is the whole DrawState,
  // as before (what a harvest of the pipeline seed and the census run with: the seed holds full states).
  uint32_t dynamic_state = ~0u;
  // S102 U1 (dev builds only, tests): staging_cap_mb shrinks the 256 MB staged-bytes cap; staging_wait_plant brings back the pre-fix wait on the render thread (the planted fault).
  uint32_t staging_cap_mb = 0;
  bool staging_wait_plant = false;
  std::string gpu_name;  // S102 U1: part of the graphics card's name the player chose in the launcher (--wwe2k14_gpu); empty = the best card (discrete first)
  // Lane 276 (SKIP_GAME_WORK_MAP 19.10): the pipeline store. A folder (UTF-8) for pipelines.bin (the list of pipelines built, keys only) and pipeline_cache.bin (the
  // driver's VkPipelineCache, header-checked); empty = off (the default: the cache starts empty and dies with the process, as before).
  std::string pipeline_store_dir;
  std::string pipeline_seed_path;  // S106 PSEED: the shader_list.txt whose R lines seed the store (hashes only, shipped); empty = no seed
  uint32_t pipeline_prebuild_slice_us = 2000;  // the listed pipelines are built in slices of about this long at the start of each RenderFrame (at least one a slice); 0 = only PrebuildPipelines() builds them
  uint32_t pipeline_store_plant = 0;           // test plants: 1 = the list's checksum is not checked, 2 = the cache's device/driver/checksum is not checked
  uint32_t pipeline_save_interval_ms = 30000;  // how often new pipelines are saved while the game runs (the save runs on one worker; tests use a short one)
};

// True for a VkFormat whose vertex input arrives as an integer (UINT / SINT): the shader must declare that location as an integer type.
bool VertexFormatIsInteger(uint16_t vk_format);

// Full: everything. PersistentOnly: a frame that will not be shown still does its work that carries state. DisplayOnly: an in-between redraw, no state work.
// S102 lane KO: NoPasses (test only, wwe2k14_rdr_ko_draw_none): no pass and no copy is recorded, uploads and the present still run.
enum class RenderMode : uint8_t { Full, PersistentOnly, DisplayOnly, NoPasses };

// S112 MOVIEYUV: a movie frame's decoded planes (8 bits each: Y, the blue difference Cb and the red difference Cr at half size both ways, an optional alpha plane at full size)
// and the conversion's three rows (a, b, c, offset) over (Y, Cb, Cr) read as 0..1. UpdateImageYuv stages the planes as they are and turns them to RGBA on the GPU (rdr_yuv_rgba.comp)
// into a live, unscaled, 1-level RGBA8 image of exactly w x h; the bytes equal the CPU reference's (src\renderer_scene\yuv_rgba.h YuvaToRgba).
struct YuvImageSource {
  uint32_t w = 0, h = 0;
  const uint8_t* y = nullptr;  uint32_t y_pitch = 0;    // bytes per row (>= w)
  const uint8_t* cb = nullptr; uint32_t cb_pitch = 0;   // (w + 1) / 2 x (h + 1) / 2
  const uint8_t* cr = nullptr; uint32_t cr_pitch = 0;
  const uint8_t* a = nullptr;  uint32_t a_pitch = 0;    // optional: null = opaque
  float matrix[3][4] = {};
};

class Renderer {
 public:
  static std::unique_ptr<Renderer> Create(const RendererOptions& options, std::string& error);
  ~Renderer();

  ImageId CreateImage(const ImageDesc& desc);
  // `data` is tightly packed for that mip and layer, in the image's own format.
  // S112 LMPAGE: with `rects` (rect_count > 0) only those parts of the level are written and the rest is KEPT; `data` then holds the rects' texels one rect after another, each tightly packed
  // (bytes = the sum of width x height x the texel size). Plain-format, unscaled colour images only (refused with a Problem line otherwise); the rects lie inside the level and do not overlap.
  void UpdateImage(ImageId image, uint32_t mip, uint32_t layer, const void* data, size_t bytes, const Rect* rects = nullptr, uint32_t rect_count = 0);
  // S112 MOVIEYUV: a movie frame as its planes (YuvImageSource above); any thread, like UpdateImage. Returns the bytes staged (0 = refused, a Problem line names why).
  size_t UpdateImageYuv(ImageId image, const YuvImageSource& source);
  void DestroyImage(ImageId image);

  // S112 RCOMPUTE: `usage` = kBufUsageStorage / kBufUsageIndirect bits (api.h): a ComputeOp may bind it / a DrawOp::indirect may name it. Such a buffer is TRACKED (the renderer puts
  // the barrier between a compute write and the next read) and stays vertex / index usable. 0 = the plain vertex / index buffer, as before.
  BufferId CreateBuffer(size_t bytes, const void* initial, uint8_t usage = 0);
  // S103 PVR: `producer` only labels the copy in the [rdr][gpu][uploads] line (0 other, 1 posed model vertices, 2 cloth / CPU-skinned pieces; rdr::BufferProducer).
  void UpdateBuffer(BufferId buffer, size_t offset, const void* data, size_t bytes, uint8_t producer = 0);
  void DestroyBuffer(BufferId buffer);
  // S103 PF2 (docs\research\s103\RCP.md fix F2): a vertex / index buffer the HOST writes in place (no staging, no vkCmdCopyBuffer): host-visible + coherent memory, mapped for the buffer's whole life (`*mapped`).
  // On a unified-memory device it is device-local too (UnifiedMemory()); elsewhere (a discrete card: only a test asks) device-local is preferred. The caller writes only bytes no frame in flight reads
  // (RenderSerial / FramesInFlight say which frames may still); the writes become visible to the GPU at the next submit (coherent). kNoBuffer (nothing mapped) when the memory cannot be had.
  BufferId CreateHostBuffer(size_t bytes, uint8_t** mapped);
  // S103 PF2: true when no Render that may still be on the GPU has read this host buffer (the renderer's OWN record: Render stamps every host buffer a frame's draws name with that frame's serial). Any thread.
  bool HostBufferIdle(BufferId buffer) const;
  uint64_t DirectOverruns() const;   // S103 PF2: frames rendered later than their Record promised (Frame::direct_record, kRendersPerRecord); 0 in a healthy run
  bool UnifiedMemory() const;        // S103 PF2: device-local memory is host-visible (an integrated GPU, a phone): the posed vertices are written in place
  uint32_t FramesInFlight() const;   // S103 PF2: the frame slots (a frame that began Render at serial s has waited for every frame <= s - this)
  uint64_t RenderSerial() const;     // S103 PF2: Renders begun so far (the index the NEXT Render will have). Frames with index < RenderSerial() - FramesInFlight() are finished on the GPU. Any thread.

  uint16_t AddProgram(const ProgramDesc& desc);
  uint16_t AddVertexLayout(const VertexLayoutDesc& desc);
  // S112 RCOMPUTE (renderer_parts\compute_buffers.inc): a compute program for ComputeOp::program, from SPIR-V whose set 0 follows the ONE compute layout (api.h ComputeOp). Any thread;
  // made at once; the same SPIR-V words again return the same id (S112 CROWDSKIN2: one table slot per program, however often it is asked for). kNoComputeProgram (logged) when the
  // device's queue cannot dispatch or the table (compute_ops.h kMaxComputePrograms) is full.
  uint16_t CreateComputeProgram(const uint32_t* spirv, size_t bytes);
  // S112 BCASTCGPU (tests only: rplay --bcastc-selftest): a BC1 / BC2 / BC3 level (`bytes` of blocks, w x h texels) staged for the GPU transcode exactly as an ASTC image's level is
  // (UpdateImage), but the next Render copies its ASTC 4x4 blocks into `out` (CreateHostBuffer, at least ConvertedBytes(w, h)) instead of an image; read it after the Render and WaitIdle.
  // `plant` 1 = the shader's planted twin (weights in reversed texel order). False (nothing staged) when the transcode cannot run here (no compute queue, or its program or tables failed).
  bool StageBcAstcForTest(Format format, const void* data, size_t bytes, uint32_t w, uint32_t h, BufferId out, int plant = 0);

  void RenderFrame(const Frame& frame, RenderMode mode = RenderMode::Full);

  // S102 R21-B (docs\renderer\STAGE_SPLIT.md): the two-stage render thread. Any thread. SealUploads closes the uploads made so far (UpdateImage /
  // UpdateBuffer / new images) into a batch and returns its id: a frame whose Frame::upload_seal is that id applies exactly the batches up to it (a frame
  // with seal 0 applies everything, as before). SetProducerThread names the calling thread as the one that hands frames to Render: it never waits for
  // staging room (only Render frees staging; U1's rule, extended to the bind stage).
  uint64_t SealUploads();
  void SetProducerThread();
  // S102 R21-B (review F1): the calling thread is the one that calls RenderFrame now (rdr_record names itself before its hooks run, so a staging wait
  // there is never a wait on itself after a one-thread frame).
  void SetRenderThread();
  // S102 R21-B (review F1): SetOverlayTexture in two halves for the two-stage thread. MakeOverlayTexture (the bind stage, before the hand-over: its
  // upload is sealed with that frame) makes and uploads the image; SetOverlayImage (the thread that renders) puts it under the id (the old one is destroyed).
  ImageId MakeOverlayTexture(uint32_t width, uint32_t height, const uint8_t* rgba);
  // S115 V1WINDOW: borrowed = the image stays its owner's (the Arena Viewer's UI showing a scene texture): neither this call nor RemoveOverlayTexture ever
  // destroys it, and the owner removes the id before it destroys the image (every present makes each overlay image readable).
  void SetOverlayImage(uint32_t id, ImageId image, bool borrowed = false);
  // S103 AIM: the ImGui texture of this id is gone (the stream-free host's mailbox): its image is destroyed (DestroyImage: after the frames in flight) and the id leaves the map. Render thread.
  void RemoveOverlayTexture(uint32_t id);

  // 256 RGBA8 entries: the display curve the final draw applies by value. The default is the identity.
  void SetDisplayCurve(const uint8_t* rgba256);

  // Settings parity S11: the app's overlay (overlay.h), drawn over the picture at every present until replaced; null = none. Textures by the
  // ids the lists name (RGBA8, tightly packed); id 0 is plain white. Render thread (the one calling RenderFrame).
  void SetOverlayTexture(uint32_t id, uint32_t width, uint32_t height, const uint8_t* rgba);
  void SetOverlay(std::shared_ptr<const OverlayList> list);
  // Settings parity S10b: DLSS's last output (the picture before the HUD, at the shown size), for checks; kNoImage = none.
  ImageId dlss_output() const;
  // lane 201: true when the LAST present drew DLSS's output (so dlss_output() is the shown picture before the HUD, not an older frame's).
  bool dlss_in_last_present() const;
  // S102 C1 (layered_targets.h): the device can render one pass into several layers (VK_KHR_multiview, Vulkan 1.1 core; the feature is enabled when the device has it). False under rdr::g_force_no_multiview.
  bool multiview_supported() const;
  // S102 C1 (review of G14): the format can be rendered to AND sampled on this device (a light cube is given target usage only then: the strip it replaces was a target of this format).
  bool ColourTargetable(Format format) const;
  // S102 L1b (light_cubes.h): the frame's queue can run a compute dispatch (false under rdr::g_force_no_compute). S112 RCOMPUTE2: a caller's programs come from CreateComputeProgram,
  // which says when one cannot be made. StorageTargetable: the format can be written by a compute shader AND sampled (8-bit RGBA only: the light cubes' rule).
  bool compute_supported() const;
  // S112 RCOMPUTE2 review: the keyed compute steps recorded so far (ComputeOp::content_key: a keyed step whose images already hold its key is not recorded). Any thread.
  uint64_t KeyedComputeRecords() const;
  // S103 PS1 (offline tools only; the game never calls it): the raw Vulkan handles (dispatchable, so plain pointers), for a tool that runs a compute pass of its own on the renderer's device and
  // queue while the renderer is idle (call WaitIdle first): frame_rig's picture compare, tools\scene\rig_metrics_gpu.h. No state is read or changed.
  struct RawVk { void* instance = nullptr; void* physical = nullptr; void* device = nullptr; void* queue = nullptr; uint32_t queue_family = 0; };
  RawVk RawVulkan() const;
  bool StorageTargetable(Format format) const;
  // S112 RCOMPUTE2: CreateImage's own format test for `usage` (sampled, plus target / storage as asked), asked before making an image (the light cubes' direction table, RGBA32F storage).
  bool FormatUsable(Format format, uint8_t usage) const;
  // S101 lane22: the GPU time of the last rendered frame's command buffer in ns (top to bottom of pipe), waiting for it if need be; 0 when
  // gpu_timestamps is off, the queue has no valid timestamp bits, or no frame was rendered.
  uint64_t LastGpuNs();
  // S102 M1: the counts of the last rendered frame (counts.h); empty (frame 0, no passes) when RendererOptions::counts is off or no frame was rendered. Render thread.
  const FrameCounts& LastFrameCounts() const;
  // S103 UPL: what the last rendered frame's ApplyUploads recorded (always counted, no switch): image copies, buffer copies, barriers, the bytes of the image copies, and whether the batch (g_upload_batch) took effect. Render thread / after the frame.
  struct UploadStats { uint32_t images = 0, buffers = 0, barriers = 0; uint64_t bytes = 0; bool batched = false; uint64_t total_frames = 0, total_images = 0, total_buffers = 0, total_barriers = 0, total_bytes = 0; /* since start, frames that uploaded */ uint32_t by_producer[3] = {0, 0, 0}; uint64_t total_by_producer[3] = {0, 0, 0}; /* S103 PVR: buffer copies by producer (rdr::BufferProducer): this frame / since start */ };
  UploadStats LastUploadStats() const;
  // S103 PVR: the bytes of one frame-ring section a frame may fill with constants + geometry + the previous tick's constants (the section minus the overlay / DLSS / constant tails and an alignment slack): a frame over it is DROPPED (frame_ring_full). A producer with a budget asks before it pushes.
  uint32_t RingRoom() const;
  // S102 M1 test plant (rplay --counts-plant PASS): one extra draw is recorded (a repeat of the pass's last draw) in render pass number PASS of every frame, so the budget check has a fault to catch. -1 = off.
  void SetCountsPlant(int pass);
  // Lane 269: logs the GPU time window so far (median / p95 / max); the renderer logs one every 600 frames and at shutdown by itself.
  void LogGpuSummary();
  // Lane 269: whole-run counts of results dropped as implausible (not in 0..time since the submit) and of results not ready; a healthy run has both 0.
  void GpuTotals(uint64_t& implausible, uint64_t& not_ready) const;
  // S102 S0-3: names the image's GPU class (api.h GpuClass) for the per-role GPU line. Unnamed images are kGpuOther. Cheap; call after CreateImage.
  void SetImageClass(ImageId image, uint8_t gpu_class);
  // S102 S0-3: the whole run's sums for tests and the summary: ms a frame per class, the wait, the work (classes summed) and the old bracket, over `frames` GPU samples.
  struct GpuRoleTotals {
    double cls_ms[kGpuClassCount] = {};
    double blit_ms = 0;  // S102 G2: the output cap's blit (inside cls_ms[kGpuOutput])
    double gap_ms = 0, work_ms = 0, total_ms = 0;  // gap = the start gap [0] -> [1]; NOT the display wait (docs\renderer\GPU_STAMPS.md)
    double cls_passes_a_frame[kGpuClassCount] = {};
    double acquire_ms = 0, present_call_ms = 0;     // per Render, over the whole run
    uint64_t frames = 0, no_pass = 0, no_present = 0, overflow = 0;
    double stamps_a_frame = 0;
    // S103 GT (stamp-per-step frames only, --wwe2k14_rdr_gpu_pass_stamps): the bracket check. steps_recorded / steps_closed = the steps the frames recorded / the steps a stamp of their own closed (equal = every
    // steps closed by a WRITTEN stamp (a dropped one does not count); ident_frames / ident_bad = stamped frames / frames whose stamp count broke 2 + uploads pair + closes + tail (CPU side, independent of the GPU numbers).
    uint64_t census_frames = 0, steps_recorded = 0, steps_closed = 0;
    uint64_t ident_frames = 0, ident_bad = 0;
  };
  GpuRoleTotals GpuRoles() const;
  // S103 GT: the whole run's upload view: frames that uploaded <= 1 MB (steady) and > 1 MB (loading), their bytes, and the GPU span of the uploads' commands (needs the stamps on; frames_with_span frames).
  struct UploadTotals {
    uint64_t steady_frames = 0, steady_bytes = 0, loading_frames = 0, loading_bytes = 0, max_bytes = 0, frames_with_span = 0;
    double gpu_ms_sum = 0;   // over frames_with_span
  };
  UploadTotals UploadRun() const;
  // S103 GT round 3: the live COLOUR target images that no role names (gpu_class other): a pass drawn into one is billed to `other`. Test / rig use (after the frames; call with the host idle). Returns the count; `what` gets "id WxH fmt" each.
  uint32_t UnnamedColourTargets(std::vector<std::string>* what) const;
  // S102 G5 (docs\renderer\GPU_OUTSIDE.md): the whole run's sums of the points outside our command buffers (outside.h); the CPU side always counts, the GPU side needs rdr::g_gpu_outside.
  const OutsideSums& OutsideRun() const;
  // S103 CB1: frames that were recorded but never reached the GPU: Render's early return (ring full), a failed submit, a lost device, and a frame the host built and then did not hand over (NoteFrameDropped, scene_host.cpp).
  // A stage hook that keeps GPU state across frames (the crowd card atlas) distrusts what it recorded when this moves.
  uint64_t FramesDropped() const;
  void NoteFrameDropped();

  // Blocks until the GPU is idle, then copies mip 0 / layer 0 to tightly packed RGBA8. Test and screenshot use only.
  bool ReadImage(ImageRef image, std::vector<uint8_t>& rgba, uint32_t& width, uint32_t& height);
  // S102 G2 (rplay --present-size, test use): the last picture the present drew into the offscreen output, as RGBA8. False with a window or before any present.
  bool ReadPresent(std::vector<uint8_t>& rgba, uint32_t& width, uint32_t& height);
  // S103 SHOT (review F3): true when the image is live, single-sampled and 8 bits a channel (RGBA8 / BGRA8): the only formats whose read-back is the picture as shown (16F is scaled by its own peak, RGB10A2 is refused).
  bool ImageIs8Bit(ImageId image) const;
  // S114 MALIDIAG (present_probe.h): the boot picture check. ArmPresentProbe asks the NEXT RenderFrame that records a present to copy, after its present pass, the
  // present source's centre pixel and (box_x, box_y) (the source's desc pixels) and the swapchain image's centre into a small host-visible buffer; false while a
  // check is armed or not taken yet. TakePresentProbe (render thread, never waits) hands the reading back once that frame's slot fence was waited.
  bool ArmPresentProbe(uint32_t box_x, uint32_t box_y);
  bool TakePresentProbe(present_probe::Reading& out);
  present_probe::DeviceFacts ProbeFacts() const;   // the device name, driver, vendor, Vulkan version, dynamic-state mask, and the present's clear lever now
  void SetPresentNoClear(bool noclear);            // S114 MALIDIAG band-aid (boot_probe.h): RendererOptions::present_noclear, live from the next present. Render thread.
  float render_scale() const;   // S105 A1: the scale kUsageScaled images are multiplied by (fixed at Init)
  struct LiveImageInfo { uint32_t id = 0, width = 0, height = 0, format = 0; bool scaled = false; };
  std::vector<LiveImageInfo> LiveImageInfos() const;   // S105 A1 (test use): every live image with its real size and kUsageScaled flag (the units assert that only screen images are scaled)
  // S105 A1: the image's REAL created size (after the render scale) and whether it carries kUsageScaled (false and 0x0 for a dead image). Log lines and tests read it.
  bool ImageExtent(ImageId image, uint32_t& width, uint32_t& height, bool& scaled) const;
  // Lane 232 (3d a2): the read-back without a drain. QueueReadback asks for a level to be copied (persistent host-visible staging, recorded into the command buffer of the NEXT RenderFrame, after
  // all its steps); false: not readable / already queued or in flight. PollReadbacks (render thread, never waits) appends each copy whose frame's fence has signalled, as RGBA8 like ReadImage.
  struct ReadbackResult {
    uint64_t tag = 0;
    ImageRef image;
    std::vector<uint8_t> rgba;
    uint32_t width = 0, height = 0;
    bool cancelled = false;  // the request was dropped (image gone / unreadable / its source copy never ran): no bytes, forget the tag
  };
  // `source`: when set, the copy is recorded right after the copy step that writes this level from that image, and cancelled when no such copy ran in the frame.
  bool QueueReadback(ImageRef image, uint64_t tag, ImageId source = kNoImage);
  void PollReadbacks(std::vector<ReadbackResult>& out);
  void WaitIdle();
  // S115 RIGTOOLS (rig_dump.h, offline rigs only): the who rows of the last render that ran them (rigdump::g_who_on); waits for the GPU. No Render may run beside it.
  rigdump::WhoResult WhoRows();
  // S101 fview (nothing else calls these): one texel's raw bytes (the image's own format; compare these, not the display copy) and a display RGBA8 of it;
  // AddProgram with the shader-module results checked; whether the validation layer is really loaded.
  bool ReadTexelRaw(ImageRef image, int x, int y, uint8_t raw[8], uint32_t& raw_bytes, uint8_t rgba[4]);
  // S101 lane 20 (the judge): many texels in one submit (one wait, one staging buffer). Each read's `ok` says whether it was readable (same rules as ReadTexelRaw).
  struct TexelRead {
    ImageRef image;
    int x = 0, y = 0;
    uint8_t raw[8] = {};
    uint32_t raw_bytes = 0;
    uint8_t rgba[4] = {};
    bool ok = false;
  };
  bool ReadTexelsRaw(std::vector<TexelRead>& reads);
  bool AddProgramChecked(const ProgramDesc& desc, uint16_t& id);

  // Lane 276 (SKIP_GAME_WORK_MAP 19.10): the pipeline store. `blobs` are the SPIR-V arrays of the shaders programs can be made from (static, must outlive the
  // renderer); a stored pipeline whose program is not made yet is made from them by hash. Cheap without a store (does nothing).
  struct ShaderBlobDesc {
    const char* name;
    const uint32_t* words;
    size_t bytes;
  };
  void RegisterShaderCatalog(const ShaderBlobDesc* blobs, size_t count);
  bool pipeline_store_active() const;
  // Lane 276: false while a scene is live (match / entrance / victory): the listed pipelines are then not built in slices (what is left stays on demand). The app sets it each frame.
  void SetPipelinePrebuildAllowed(bool allowed);
  // Lane 276: the live game hard-exits (~Renderer never runs). Render thread, from the quit flush: saves what is dirty, waits for a save in flight, prints the summary ("at quit").
  void FlushPipelineStore();
  // Builds every listed pipeline that can be built now (render thread); `max_ms` 0 = all. Returns how many are left (unresolved ones included).
  size_t PrebuildPipelines(uint32_t max_ms = 0);
  // S112 OWNPIPES (docs\research\s112\OWNPIPES.md): a pipeline one of OUR draws will ask for, declared by that draw's own code (its program, layout and the state function the draw
  // itself records with), so it exists before any scene asks for it, whatever the pipeline store or the seed hold. Any thread; queued, and built at the start of the next
  // RenderFrame on the render thread (store on or off, scene live or not; logged "pipeline prepared for our own draw"). `color` / `depth` / `samples` describe the targets
  // the draw is recorded into (the pass class, as RecordPass makes it from the target images; depth = Format::Depth, this device's depth format).
  struct PipelineTargets {
    Format color[kMaxColorTargets] = {};
    uint8_t color_count = 0;
    bool depth = false;
    uint8_t samples = 1;
  };
  void PreparePipeline(const DrawState& state, const PipelineTargets& targets);
  // Writes the list and the driver cache now (also done at shutdown and every 30 s while pipelines were built).
  void SavePipelineStore();
  struct PipelineStoreCounts {
    uint64_t on_demand = 0, prebuilt = 0, prebuilt_used = 0, on_demand_ns = 0, prebuilt_ns = 0, list_records = 0, list_loaded = 0;
    // S105 B3: published by the render thread after each slice (atomics): records alive, built, still to try, waiting for a program.
    uint64_t total = 0, made = 0, left_resolvable = 0, unresolved = 0;
    bool valid = false;
  };
  PipelineStoreCounts pipeline_store_counts() const;
  PipelineStoreCounts published_store_counts() const;  // S105 B3: total / made / left_resolvable / unresolved / valid only; any thread
  bool validation_active() const;

  uint64_t validation_errors() const;
  const char* device_name() const;

 private:
  Renderer();
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

}  // namespace rdr
