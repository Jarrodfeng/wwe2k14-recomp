// S112 BCASTCGPU (docs\research\s112\BCASTCGPU.md): the BC1 / BC2 / BC3 levels of an ASTC 4x4 image (a device that samples ASTC but not BC: Renderer::CreateImage) are
// transcoded on the GPU, so the CPU does no per-block work and no frame waits on an encode. UpdateImage stages the game's BC blocks as they are (as on a native-BC device), in an
// ImageUpload marked `bc_from`. ApplyUploads calls RecordBcAstc after RecordYuvConvert and before any image copy: the staged levels are copied into this frame slot's input buffer
// behind a job table, ONE dispatch of rdr_bc_astc.comp (the renderer's general compute: a ComputeOp recorded by RecordCompute, its program from CreateComputeProgram, tracked
// storage buffers from CreateBuffer) writes every level's ASTC blocks into the slot's output buffer, and each upload's own copy then fills its image level from there (copy_from /
// copy_offset: the plain upload's transitions, batching and retirement). The output buffer's compute write -> copy read barrier is the tracked one (BufferAccess), flushed with
// the copies' first barrier. So a level lands in the same command buffer as before, ahead of every draw of the frame: no draw can sample it earlier, and UpdateImage's callers
// see no change. The shader is bc_astc.h ported function by function (rplay --bcastc-selftest compares every block); bc_astc.h only builds the shader's tables here, once.
// No CPU encode fallback: without a compute queue or the program, Renderer::Create clears bc_astc and BC1-BC3 decode to RGBA8 as on a device without ASTC.

namespace {
constexpr uint32_t kBcaTableBytes = 4208u + 65536u * 2u;   // rdr_bc_astc.comp's Tables (BcaTableWords)
constexpr VkDeviceSize kBcaKeepBytes = 16ull << 20;        // a slot keeps its pairs while its frames transcode (a load: no buffer made per frame); at its first frame without a BC level it keeps one pair up to this (RecordBcAstc)
constexpr VkDeviceSize kBcaRoundBytes = 64ull << 20;       // one dispatch's input / output at most (each buffer also within maxStorageBufferRange): a bigger frame takes several

// The shader's tables, from the CPU encoder's own builders (so the GPU reads the very values bc_astc.h does): per endpoint range value / at_rank / nearest (256 bytes each), the
// trit (243) and quint (125) block values, then the 2-partition seed word of each 16-bit texel mask.
void BcaTableWords(std::vector<uint32_t>& words) {
  namespace d = bc::astc::detail;
  std::vector<uint8_t> b(kBcaTableBytes, 0);
  for (int e = 0; e < d::kEndpointRanges; ++e) {
    const d::EndpointTable& t = d::Endpoints(e);
    std::memcpy(&b[size_t(e) * 768], t.value, 256);
    std::memcpy(&b[size_t(e) * 768 + 256], t.at_rank, 256);
    std::memcpy(&b[size_t(e) * 768 + 512], t.nearest, 256);
  }
  std::memcpy(&b[3840], d::Ise().trit, 243);
  std::memcpy(&b[3840 + 243], d::Ise().quint, 125);
  const std::vector<uint16_t>& seeds = d::PartitionSeeds();
  for (size_t m = 0; m < 65536; ++m) b[4208 + 2 * m] = uint8_t(seeds[m]), b[4208 + 2 * m + 1] = uint8_t(seeds[m] >> 8);
  words.resize(kBcaTableBytes / 4);
  std::memcpy(words.data(), b.data(), kBcaTableBytes);
}

// Words written into a buffer from the command buffer (vkCmdUpdateBuffer takes at most 65536 bytes a call).
void BcaUpdate(VkCommandBuffer cmd, VkBuffer buffer, VkDeviceSize at, const uint32_t* words, size_t count) {
  for (size_t i = 0; i < count;) {
    const size_t take = std::min<size_t>(count - i, 16384);
    vkCmdUpdateBuffer(cmd, buffer, at + VkDeviceSize(i) * 4, VkDeviceSize(take) * 4, words + i);
    i += take;
  }
}
}  // namespace

// Renderer::Create (where the device takes ASTC images), or a test's thread before it renders (StageBcAstcForTest).
bool Renderer::Impl::BcAstcInit() {
  if (bca_state != 0) return bca_state == 1;
  bca_state = 2;
  if (!device.caps().compute || !self) return false;
  bca_program = self->CreateComputeProgram(kSpv_rdr_bc_astc_comp, sizeof(kSpv_rdr_bc_astc_comp));
  if (bca_program == kNoComputeProgram) return false;
  BcaTableWords(bca_table_words);
  bca_tables = self->CreateBuffer(kBcaTableBytes, nullptr, kBufUsageStorage);   // written by the first RecordBcAstc (vkCmdUpdateBuffer: ahead of that frame's dispatch, on any device)
  if (bca_tables == kNoBuffer) return false;
  bca_slots.assign(slots.size(), std::vector<BcAstcPair>{});
  bca_state = 1;
  Log("[rdr][bc_astc] BC1-BC3 levels transcode to ASTC 4x4 on the GPU (rdr_bc_astc.comp, compute program %u): pipeline and tables made at startup", unsigned(bca_program));
  return true;
}

// A pair holds at least these sizes (whole MBs; an old, smaller buffer is destroyed after the frames in flight).
bool Renderer::Impl::BcAstcRoom(BcAstcPair& pair, VkDeviceSize in_need, VkDeviceSize out_need) {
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

void Renderer::Impl::RecordBcAstc(VkCommandBuffer cmd, FrameSlot& slot, std::vector<ImageUpload>& work) {
  const size_t si = size_t(&slot - slots.data());
  std::vector<size_t> jobs;
  for (size_t i = 0; i < work.size(); ++i)
    if (work[i].bc_from != Format::Undefined) jobs.push_back(i);
  if (jobs.empty()) {
    // S112 BCASTCGPU review: the slot's first frame without a BC level after a busy stretch (a load): what the stretch grew past one small pair goes now (DestroyBuffer:
    // kDestroyDelayFrames Renders later, long after this slot's last copy from them). While the slot's frames transcode the pairs are kept, so a load reuses them instead of
    // making a new pair every frame that each lived kDestroyDelayFrames Renders (12 frames of a load's uploads held at once).
    if (si < bca_slots.size() && !bca_slots[si].empty()) {
      std::vector<BcAstcPair>& pairs = bca_slots[si];
      const bool keep_first = pairs[0].in_cap + pairs[0].out_cap <= kBcaKeepBytes;
      for (size_t r = keep_first ? 1 : 0; r < pairs.size(); ++r) {
        if (pairs[r].in != kNoBuffer) self->DestroyBuffer(pairs[r].in);
        if (pairs[r].out != kNoBuffer) self->DestroyBuffer(pairs[r].out);
      }
      pairs.resize(keep_first ? 1 : 0);
    }
    return;
  }
  const auto r16 = [](VkDeviceSize v) { return (v + 15) & ~VkDeviceSize(15); };
  const VkDeviceSize range = device.properties().limits.maxStorageBufferRange, round_bytes = std::min<VkDeviceSize>(kBcaRoundBytes, range);
  std::vector<uint8_t> dropped(work.size(), 0);
  bool any_test = false;
  if (!BcAstcInit() || si >= bca_slots.size()) {
    for (size_t i : jobs) dropped[i] = 1;
  } else {
    if (!bca_table_words.empty()) {   // the tables, once: their write waits for nothing, the dispatch waits for it (BufferAccess in RecordCompute)
      BufferAccess(bca_tables, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT);
      FlushBarriers(cmd);
      BcaUpdate(cmd, buffers[bca_tables].buffer, 0, bca_table_words.data(), bca_table_words.size());
      std::vector<uint32_t>().swap(bca_table_words);
    }
    std::vector<BcAstcPair>& pairs = bca_slots[si];
    size_t begin = 0;
    for (uint32_t r = 0; begin < jobs.size(); ++r) {
      // The round: as many levels as fit kBcaRoundBytes (at least one). Input = 16-byte header, a 16-byte row per level, each level's blocks at a 16-byte boundary.
      VkDeviceSize in_need = 16, out_need = 0;
      size_t end = begin;
      for (; end < jobs.size(); ++end) {
        const ImageUpload& u = work[jobs[end]];
        const VkDeviceSize in_add = 16 + r16(u.bytes), out_add = VkDeviceSize(u.bc_blocks) * 16;
        if (end > begin && (in_need + in_add > round_bytes || out_need + out_add > round_bytes)) break;
        in_need += in_add, out_need += out_add;
      }
      if (pairs.size() <= r) pairs.push_back(BcAstcPair{});
      BcAstcPair& pair = pairs[r];
      if (in_need > range || out_need > range || !BcAstcRoom(pair, in_need, out_need)) {
        for (size_t k = begin; k < end; ++k) dropped[jobs[k]] = 1;
        begin = end;
        continue;
      }
      const uint32_t n = uint32_t(end - begin);
      std::vector<uint32_t> table(4 + 4 * size_t(n), 0);
      VkDeviceSize in_at = 16 + 16 * VkDeviceSize(n);
      uint32_t first = 0;
      const VkBuffer in = buffers[pair.in].buffer, out = buffers[pair.out].buffer;
      BufferAccess(pair.in, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT);   // after the last read of this slot's pair (a frame ago)
      FlushBarriers(cmd);
      for (uint32_t j = 0; j < n; ++j) {
        ImageUpload& u = work[jobs[begin + j]];
        if (u.bc_have) {
          const VkBufferCopy c{0, in_at, VkDeviceSize(u.bc_have) * bc::BlockBytes(u.bc_from)};
          vkCmdCopyBuffer(cmd, u.staging, in, 1, &c);
          CountCopy();
        }
        uint32_t* row = &table[4 + 4 * size_t(j)];
        row[0] = first, row[1] = uint32_t(in_at / 4), row[2] = (u.bc_from == Format::BC1 ? 0u : u.bc_from == Format::BC2 ? 1u : 2u) | uint32_t(u.bc_plant) << 8, row[3] = u.bc_have;
        u.copy_from = out, u.copy_offset = VkDeviceSize(first) * 16;   // ApplyUploads' copy reads the level's blocks here
        first += u.bc_blocks, in_at += r16(u.bytes);
      }
      table[0] = first, table[1] = n;
      BcaUpdate(cmd, in, 0, table.data(), table.size());
      ComputeOp op;
      op.program = bca_program;
      op.buffer_count = 3;
      op.buffers[0] = ComputeBuffer{bca_tables, 0, 0, 0};
      op.buffers[1] = ComputeBuffer{pair.in, 0, 0, 0};
      op.buffers[2] = ComputeBuffer{pair.out, 0, 0, 1};
      const uint32_t groups = (first + 63) / 64;
      op.groups[0] = std::min<uint32_t>(groups, 65535u), op.groups[1] = (groups + op.groups[0] - 1) / op.groups[0], op.groups[2] = 1;
      RecordCompute(cmd, op, uint32_t(si), VkDeviceSize(si) * kRingSection);   // (the shader reads no constants; binding 0 is the frame ring's, as for every ComputeOp)
      BufferAccess(pair.out, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_READ_BIT);   // ApplyUploads' copies (after this call) read it: flushed before the first of them
      ++bca_dispatches, bca_levels += n, bca_blocks += first;
      for (uint32_t j = 0; j < n; ++j) {   // tests only (StageBcAstcForTest): the blocks into a host buffer instead of an image
        const ImageUpload& u = work[jobs[begin + j]];
        if (u.bc_test_out == kNoBuffer) continue;
        if (u.bc_test_out >= buffers.high_water() || !buffers[u.bc_test_out].live || buffers[u.bc_test_out].bytes < size_t(u.bc_blocks) * 16) {
          Problem("bc_astc_test_out", "buffer %u cannot take %u blocks", unsigned(u.bc_test_out), u.bc_blocks);
          continue;
        }
        FlushBarriers(cmd);
        const VkBufferCopy c{u.copy_offset, 0, VkDeviceSize(u.bc_blocks) * 16};
        vkCmdCopyBuffer(cmd, out, buffers[u.bc_test_out].buffer, 1, &c);
        CountCopy();
        any_test = true;
      }
      begin = end;
    }
    // (the pairs stay with the slot: its next frame reuses them, after this one's fence; the slot's first frame without a BC level trims them, above)
  }
  if (any_test) {   // the test reads its host buffer after WaitIdle
    VkMemoryBarrier host{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
    host.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT, host.dstAccessMask = VK_ACCESS_HOST_READ_BIT;
    vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_HOST_BIT, 0, 1, &host, 0, nullptr, 0, nullptr);
    CountBarrier(0);
  }
  uint32_t lost = 0;   // never expected (compute and storage buffers are core Vulkan; Create made the program): such a level is not copied (its staged BC bytes are not ASTC)
  for (size_t i = work.size(); i-- > 0;) {
    if (!dropped[i]) continue;
    Retired r;
    r.buffer = work[i].staging, r.memory = work[i].memory, r.staged_bytes = work[i].memory.size, r.pool_class = work[i].pool_class;
    slot.retired.push_back(r);
    work.erase(work.begin() + ptrdiff_t(i));
    ++lost;
  }
  if (lost) Problem("bc_astc_unavailable", "%u BC level(s) not transcoded: the program or the slot buffers could not be had (state %d)", lost, bca_state);
}

void Renderer::Impl::BcAstcShutdown() {
  if (bca_state == 1)
    Log("[rdr][bc_astc] %llu BC level(s), %llu block(s) transcoded to ASTC 4x4 on the GPU in %llu dispatch(es) in this run", static_cast<unsigned long long>(bca_levels),
        static_cast<unsigned long long>(bca_blocks), static_cast<unsigned long long>(bca_dispatches));
  // (the buffers go with every other buffer in Shutdown, the pipeline with the compute programs in ComputeShutdown)
}

bool Renderer::StageBcAstcForTest(Format format, const void* data, size_t bytes, uint32_t w, uint32_t h, BufferId out, int plant) {
  Impl& im = *impl_;
  if (!bc::astc::Convertible(format) || !w || !h || !im.BcAstcInit()) return false;
  const size_t bs = bc::BlockBytes(format);
  const uint32_t have = uint32_t(std::min(bytes, bc::EncodedBytes(format, w, h)) / bs);
  const size_t staged = std::max<size_t>(16, size_t(have) * bs);
  im.WaitForStagingRoom();
  VkDevice dev = im.device.device();
  ImageUpload upload{kNoImage, 0, 0, VK_NULL_HANDLE, {}, VkDeviceSize(staged)};
  VkBufferCreateInfo info{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
  info.size = staged, info.usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT;
  if (vkCreateBuffer(dev, &info, nullptr, &upload.staging) != VK_SUCCESS) return false;
  VkMemoryRequirements needs{};
  vkGetBufferMemoryRequirements(dev, upload.staging, &needs);
  if (!im.allocator.Alloc(needs, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, 0, true, upload.memory)) {
    vkDestroyBuffer(dev, upload.staging, nullptr);
    return false;
  }
  vkBindBufferMemory(dev, upload.staging, upload.memory.memory, upload.memory.offset);
  if (have) std::memcpy(upload.memory.mapped, data, size_t(have) * bs);
  upload.bc_from = format, upload.bc_blocks = uint32_t(bc::astc::ConvertedBytes(w, h) / 16), upload.bc_have = have;
  upload.bc_test_out = out, upload.bc_plant = uint8_t(plant);
  im.staged_bytes.fetch_add(needs.size, std::memory_order_relaxed);
  std::lock_guard<std::mutex> lock(im.upload_mutex);
  im.image_uploads.push_back(upload);
  return true;
}
