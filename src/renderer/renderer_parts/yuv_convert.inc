// S112 MOVIEYUV (docs\research\s112\MOVIEYUV.md): a movie frame reaches its image as the decoder's planes and becomes RGBA on the GPU, once per new frame.
// UpdateImageYuv stages rdr_yuv_rgba.comp's 96-byte constants block, then Y / Cb / Cr (/ A) packed (1.5 bytes a texel, 2.5 with alpha, against 4 for RGBA), as an ImageUpload marked
// `yuv`; ApplyUploads calls RecordYuvConvert first: the staged frames are copied into this frame slot's input buffer, one compute step per frame writes its RGBA words into the slot's
// output buffer, and the upload's own copy then fills the image from there (copy_from / copy_offset: its barriers, batching and retirement are the plain upload's). The arithmetic is
// the CPU reference's (src\renderer_scene\yuv_rgba.h YuvaToRgba) operation by operation, so the bytes equal it (rplay --yuv-selftest).
// S112 RCOMPUTE2 (docs\research\s112\RCOMPUTE2.md): the step is the renderer's general compute (a ComputeOp recorded by RecordCompute, its program from CreateComputeProgram, the
// slot's pair tracked storage buffers from CreateBuffer: BufferAccess puts every barrier, as for BCASTCGPU's transcode, bc_astc_gpu.inc). There is no other compute path.
// Compute and storage buffers are core Vulkan; the frame's queue must also dispatch (Device caps().compute, true on every graphics queue we have met). Without it YuvInit fails and the
// frames are dropped with a Problem line (the screens keep their picture): no CPU fallback path. YuvInit runs at Renderer::Create.

namespace {
struct YuvConstants {   // rdr_yuv_rgba.comp's Planes block head (std430): the first 96 bytes of a frame's staged bytes; the planes follow
  uint32_t in_y = 0, in_cb = 0, in_cr = 0, in_a = 0xFFFFFFFFu;   // word offsets of the planes after this block; in_a all ones = no alpha plane
  uint32_t w = 0, h = 0, pitch_y = 0, pitch_c = 0;              // the picture's size; bytes per Y / A row and per chroma row
  uint32_t out_at = 0, pad[3] = {0, 0, 0};                      // word offset of the picture in the output binding (0: the step binds the picture's own region)
  float m[12] = {};                                             // 1/255, ya, rc, gb | gr, bc, off_r, off_g | off_b, 0, 0, 0 (from the source's matrix)
};
static_assert(sizeof(YuvConstants) == 96, "YuvConstants: the shader's 96-byte block head");
}  // namespace

size_t Renderer::UpdateImageYuv(ImageId image, const YuvImageSource& s) {
  Impl& im = *impl_;
  const uint32_t cw = (s.w + 1) / 2, ch = (s.h + 1) / 2;
  if (image == kNoImage || !s.y || !s.cb || !s.cr || !s.w || !s.h || s.w > 4096 || s.h > 4096 || s.y_pitch < s.w || s.cb_pitch < cw || s.cr_pitch < cw || (s.a && s.a_pitch < s.w)) {
    Problem("yuv_planes_refused", "image %u: %ux%u: a plane is missing or narrower than the picture", unsigned(image), s.w, s.h);
    return 0;
  }
  {
    const ImageEntry& e = im.images[image];
    if (!e.live || e.desc.format != Format::RGBA8 || e.decode_from != Format::Undefined || e.depth || e.desc.mips != 1 || uint32_t(e.desc.width) != s.w || uint32_t(e.desc.height) != s.h || e.width != s.w || e.height != s.h) {
      Problem("yuv_image_refused", "image %u: not a live unscaled 1-level RGBA8 image of %ux%u", unsigned(image), s.w, s.h);
      return 0;
    }
  }
  const auto up4 = [](size_t v) { return (v + 3) & ~size_t(3); };   // each plane starts on a word (the shader reads words)
  const size_t y_bytes = size_t(s.w) * s.h, c_bytes = size_t(cw) * ch;
  const size_t off_cb = up4(y_bytes), off_cr = off_cb + up4(c_bytes), off_a = off_cr + up4(c_bytes);   // byte offsets after the constants block
  const size_t bytes = s.a ? off_a + up4(y_bytes) : off_a;   // the planes' bytes (what the call returns)
  const size_t staged = sizeof(YuvConstants) + bytes;
  im.WaitForStagingRoom();
  VkDevice dev = im.device.device();
  ImageUpload upload{image, 0, 0, VK_NULL_HANDLE, {}, VkDeviceSize(staged)};
  VkMemoryRequirements needs{};
  uint32_t pool_class = 0;   // S102 RT1 (bit 4): a kept staging buffer of this size class, when one is free (as UpdateImage)
  if (rdr::g_render_lean.load(std::memory_order_relaxed) & rdr::kLeanHandoff) {
    if ((pool_class = rdr::lean::StagingClass(staged)) != 0) {
      Impl::PooledStaging kept;
      if (im.staging_pool.Take(pool_class, kept)) {
        upload.staging = kept.buffer, upload.memory = kept.memory, needs.size = kept.memory.size;
        rdr::LeanAdd(rdr::kLcStageHit);
      }
    }
  }
  if (upload.staging == VK_NULL_HANDLE) {
    VkBufferCreateInfo info{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
    info.size = pool_class ? rdr::lean::StagingClassBytes(pool_class) : staged;
    info.usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT;
    vkCreateBuffer(dev, &info, nullptr, &upload.staging);
    vkGetBufferMemoryRequirements(dev, upload.staging, &needs);
    if (!im.allocator.Alloc(needs, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, 0, true, upload.memory)) {
      Problem("staging_memory_failed", "%zu bytes", staged);
      vkDestroyBuffer(dev, upload.staging, nullptr);
      return 0;
    }
    vkBindBufferMemory(dev, upload.staging, upload.memory.memory, upload.memory.offset);
    if (pool_class) rdr::LeanAdd(rdr::kLcStageMiss);
  }
  upload.pool_class = uint8_t(pool_class);
  YuvConstants k;
  k.in_y = 0, k.in_cb = uint32_t(off_cb / 4), k.in_cr = uint32_t(off_cr / 4), k.in_a = s.a ? uint32_t(off_a / 4) : 0xFFFFFFFFu;
  k.w = s.w, k.h = s.h, k.pitch_y = s.w, k.pitch_c = cw;
  // the reference's factors (yuv_rgba.h YuvTables): 1/255, then ya = m00, rc = m02, gb = -m11, gr = -m12, bc = m21, then the three offsets
  k.m[0] = 1.f / 255.f, k.m[1] = s.matrix[0][0], k.m[2] = s.matrix[0][2], k.m[3] = -s.matrix[1][1];
  k.m[4] = -s.matrix[1][2], k.m[5] = s.matrix[2][1], k.m[6] = s.matrix[0][3], k.m[7] = s.matrix[1][3];
  k.m[8] = s.matrix[2][3];
  uint8_t* dst = static_cast<uint8_t*>(upload.memory.mapped);
  std::memcpy(dst, &k, sizeof(k));
  dst += sizeof(k);
  const auto rows = [](uint8_t* to, const uint8_t* from, uint32_t pitch, uint32_t w, uint32_t h) {
    for (uint32_t r = 0; r < h; ++r) std::memcpy(to + size_t(r) * w, from + size_t(r) * pitch, w);
  };
  rows(dst, s.y, s.y_pitch, s.w, s.h);
  rows(dst + off_cb, s.cb, s.cb_pitch, cw, ch);
  rows(dst + off_cr, s.cr, s.cr_pitch, cw, ch);
  if (s.a) rows(dst + off_a, s.a, s.a_pitch, s.w, s.h);
  upload.yuv = true;
  upload.yuv_w = s.w, upload.yuv_h = s.h;
  im.staged_bytes.fetch_add(needs.size, std::memory_order_relaxed);
  std::lock_guard<std::mutex> lock(im.upload_mutex);
  im.image_uploads.push_back(upload);
  return bytes;
}

bool Renderer::Impl::YuvInit() {
  if (yc_state != 0) return yc_state == 1;
  yc_state = 2;
  if (!device.caps().compute || !self) return false;   // the frame's queue cannot dispatch (vkCmdDispatch would be invalid there)
  yc_program = self->CreateComputeProgram(kSpv_rdr_yuv_rgba_comp, sizeof(kSpv_rdr_yuv_rgba_comp));
  if (yc_program == kNoComputeProgram) return false;
  yc_slots.assign(slots.size(), YuvPair{});
  yc_state = 1;
  Log("[rdr][yuv] movie frames convert on the GPU (rdr_yuv_rgba.comp, compute program %u): made at startup, %u slot buffer pairs", unsigned(yc_program), unsigned(yc_slots.size()));
  return true;
}

// A pair holds at least these sizes (whole MBs; an old, smaller buffer is destroyed after the frames in flight: DestroyBuffer).
bool Renderer::Impl::YuvRoom(YuvPair& pair, VkDeviceSize in_need, VkDeviceSize out_need) {
  const auto grow = [&](BufferId& id, VkDeviceSize& cap, VkDeviceSize need) {
    if (id != kNoBuffer && cap >= need) return true;
    if (id != kNoBuffer) self->DestroyBuffer(id);
    id = kNoBuffer, cap = 0;
    const VkDeviceSize size = std::max<VkDeviceSize>((need + (1u << 20) - 1) & ~VkDeviceSize((1u << 20) - 1), VkDeviceSize(1) << 20);
    id = self->CreateBuffer(size_t(size), nullptr, kBufUsageStorage);
    if (id == kNoBuffer) return false;
    cap = size;
    return true;
  };
  return grow(pair.in, pair.in_cap, in_need) && grow(pair.out, pair.out_cap, out_need);
}

void Renderer::Impl::RecordYuvConvert(VkCommandBuffer cmd, FrameSlot& slot, std::vector<ImageUpload>& work) {
  bool any = false;
  for (const ImageUpload& u : work) any = any || u.yuv;
  if (!any) return;
  const auto r256 = [](VkDeviceSize v) { return (v + 255) & ~VkDeviceSize(255); };   // every frame's regions on 256 bytes (the storage offset alignment is at most 256)
  VkDeviceSize in_need = 0, out_need = 0;
  for (const ImageUpload& u : work)
    if (u.yuv) in_need += r256(u.bytes), out_need += r256(VkDeviceSize(u.yuv_w) * u.yuv_h * 4);
  const size_t si = size_t(&slot - slots.data());
  const bool ready = YuvInit() && si < yc_slots.size() && YuvRoom(yc_slots[si], in_need, out_need);
  if (!ready) {   // never expected (compute and storage buffers are core Vulkan): the frames are dropped, named once a frame; the screens keep the picture they hold
    uint32_t dropped = 0;
    for (size_t i = 0; i < work.size();) {
      if (!work[i].yuv) { ++i; continue; }
      Retired r;
      r.buffer = work[i].staging, r.memory = work[i].memory, r.staged_bytes = work[i].memory.size, r.pool_class = work[i].pool_class;
      slot.retired.push_back(r);
      work.erase(work.begin() + ptrdiff_t(i));
      ++dropped;
    }
    Problem("yuv_convert_unavailable", "%u movie frame(s) not converted: the compute program or the slot buffers could not be had (state %d)", dropped, yc_state);
    return;
  }
  YuvPair& pair = yc_slots[si];
  const VkBuffer in = buffers[pair.in].buffer, out = buffers[pair.out].buffer;
  BufferAccess(pair.in, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT);   // after this slot's last step read it (a frame ago)
  FlushBarriers(cmd);
  VkDeviceSize in_at = 0;
  for (const ImageUpload& u : work) {   // every frame's constants and planes first: the steps below then wait for the copies once (their first BufferAccess)
    if (!u.yuv) continue;
    const VkBufferCopy c{0, in_at, u.bytes};
    vkCmdCopyBuffer(cmd, u.staging, in, 1, &c);
    CountCopy();
    in_at += r256(u.bytes);
  }
  in_at = 0;
  VkDeviceSize out_at = 0;
  for (ImageUpload& u : work) {
    if (!u.yuv) continue;
    const VkDeviceSize out_bytes = VkDeviceSize(u.yuv_w) * u.yuv_h * 4;
    ComputeOp op;
    op.program = yc_program;
    op.buffer_count = 2;
    op.buffers[0] = ComputeBuffer{pair.in, uint32_t(in_at), uint32_t(u.bytes), 0};
    op.buffers[1] = ComputeBuffer{pair.out, uint32_t(out_at), uint32_t(out_bytes), 1};
    op.groups[0] = (u.yuv_w + 7) / 8, op.groups[1] = (u.yuv_h + 7) / 8, op.groups[2] = 1;
    RecordCompute(cmd, op, uint32_t(si), VkDeviceSize(si) * kRingSection);   // (the shader reads no ring constants: its block heads the planes)
    u.copy_from = out, u.copy_offset = out_at;   // ApplyUploads' copy reads the picture's words here
    ++yc_frames;
    in_at += r256(u.bytes), out_at += r256(out_bytes);
  }
  BufferAccess(pair.out, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_READ_BIT);   // ApplyUploads' copies (after this call) read it: flushed before the first of them
}

void Renderer::Impl::YuvShutdown() {
  if (yc_state == 1) Log("[rdr][yuv] %llu movie frame(s) converted on the GPU in this run", static_cast<unsigned long long>(yc_frames));
  // (the buffers go with every other buffer in Shutdown, the program with the compute programs in ComputeShutdown)
}
