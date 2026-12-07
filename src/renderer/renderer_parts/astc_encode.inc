// S115 ASTCDEVCHECK (docs\research\s115\ASTCDEVCHECK.md): BC1 / BC2 / BC3 levels of an ASTC 4x4 image (a device that samples ASTC but not BC: Renderer::CreateImage) made by
// the ONE encoder, bc_astc.h, off the render thread, and kept for good in the player's ASTC cache (astc_cache.h). Replaces S112 BCASTCGPU's GPU copy of the encoder
// (rdr_bc_astc.comp, removed: a second encoder whose bytes a phone's driver could change, never compared with the first on the device that ran it).
// UpdateImage -> AstcLevel, per level:
//   * a level under astc_cache::kInlineBlocks (16 x 16 texels and less) is encoded on the caller (at most 21 blocks a texture: microseconds);
//   * a level the cache holds is read from it (a hit: no encode);
//   * else (a miss) the level is staged NOW as its PREVIEW (bc_astc.h PreviewRange: each block one colour, the mean of its texels: the texture at a quarter of its
//     resolution, never a hole; an ASTC image cannot be cleared, and a frame must never sample undefined memory), and once that call has pushed it (UpdateImage's
//     AstcStartAfter) the job goes to the encode pool (AstcStart: made then, at the first level ever to encode) in ranges of astc_cache::kChunkBlocks, behind every
//     range already waiting from every other level: a load's whole set is encoded in parallel over the pool's workers. The last range writes the cache file and
//     stages the real level through UpdateImage (t_level_serial): it lands at the next Render, like any upload. A newer UpdateImage of the same level, or DestroyImage
//     of its image, makes the job stale (astc_latest): its result is cached but never staged (AstcClaim decides with the push, under astc_mu).
// No frame waits on an encode: the caller returns at once. Inside a load the game's scene start waits for the pool (astc_cache::g_pending == 0 in
// LiveSceneDraw::PublishStartWait), so a match or entrance never starts over a preview; a level first met mid-mode shows its preview for the frames its encode
// takes, ONCE ever (the cache has it from then on). The pool's workers run below the game's threads (encode_pool.h Background).
// AstcDecodeCheck: the device's own decode of a fixed block set, once per run at Renderer::Create (bc_astc_selfcheck.h): one [rdr][astc-selfcheck] line.

namespace {
inline uint64_t AstcLevelKey(ImageId image, uint32_t mip, uint32_t layer) { return uint64_t(image) << 32 | uint64_t(mip & 0xFF) << 24 | (layer & 0xFFFFFF); }
}  // namespace

// Renderer::Create, on a device that samples ASTC 4x4: the cache's folder and the device decode check. No thread starts here (S115 LOWMEMBOOT review: nothing at boot
// that a device which never encodes would pay for); the pool comes with the first level to encode (AstcStart).
void Renderer::Impl::AstcInit() {
  astc_root = options.astc_cache_dir.empty() ? std::filesystem::path() : pstore::PathOf(options.astc_cache_dir);
  Log("[rdr][astc] BC1-BC3 levels this device cannot sample are made ASTC 4x4 on the CPU (bc_astc.h; an encode pool from the first level to encode); cache %s",
      options.astc_cache_dir.empty() ? "OFF (no folder given: every level is encoded each run)" : options.astc_cache_dir.c_str());
  AstcDecodeCheck();
}

// UpdateImage, after its push (AstcStartAfter): the job's ranges to the pool, the pool (and the cache's opening walk, its first task) made on the first call.
void Renderer::Impl::AstcStart(std::shared_ptr<AstcJob> job) {
  EncodePool* pool = nullptr;
  {
    std::lock_guard<std::mutex> lock(astc_mu);
    if (!astc_closed && !astc_pool) {
      astc_pool = std::make_unique<EncodePool>();
      if (!astc_root.empty()) {
        const std::filesystem::path root = astc_root;
        const std::string name = options.astc_cache_dir;
        std::atomic<bool>* opened = &astc_opened;
        astc_pool->Submit([root, name, opened] {   // the folder walk off the caller; the cache is read from the start, written once this is done (a write before it would race its .tmp sweep)
          const uint64_t files = astc_cache::Open(root, bc::astc::kOutputVersion);
          opened->store(true, std::memory_order_release);
          Log("[rdr][astc] cache %s: %llu level(s), %.1f MB (encoder output version %u; cap %.0f MB)", name.c_str(), static_cast<unsigned long long>(files),
              double(astc_cache::g_used.load()) / 1048576.0, unsigned(bc::astc::kOutputVersion), double(astc_cache::kCapBytes) / 1048576.0);
        });
      }
      Log("[rdr][astc] encode pool started at the first level to encode: %u worker(s), below the game's threads", astc_pool->Workers());
    }
    if (!astc_closed) pool = astc_pool.get();
  }
  if (!pool) return;   // shutting down: the preview stays (the job goes with this call, and g_pending with it)
  const size_t blocks = job->out.size() / 16, ranges = (blocks + astc_cache::kChunkBlocks - 1) / astc_cache::kChunkBlocks;
  job->left.store(ranges, std::memory_order_relaxed);
  for (size_t r = 0; r < ranges; ++r) {
    const size_t first = r * astc_cache::kChunkBlocks, count = std::min(astc_cache::kChunkBlocks, blocks - first);
    pool->Submit([this, job, first, count] {
      bc::astc::ConvertRange(job->format, job->src.data(), job->src.size(), first, count, job->out.data() + first * 16);
      if (job->left.fetch_sub(1, std::memory_order_acq_rel) == 1) AstcFinish(*job);
    });
  }
}

// Under astc_mu (UpdateImage's push of a pool level): true, and the entry gone, when `serial` is still the level's newest job.
bool Renderer::Impl::AstcClaim(ImageId image, uint32_t mip, uint32_t layer, uint64_t serial) {
  const auto it = astc_latest.find(AstcLevelKey(image, mip, layer));
  if (it == astc_latest.end() || it->second != serial) return false;
  astc_latest.erase(it);
  return true;
}

std::shared_ptr<Renderer::Impl::AstcJob> Renderer::Impl::AstcLevel(ImageId image, uint32_t mip, uint32_t layer, Format format, const uint8_t* src, size_t src_bytes, uint32_t w,
                                                                   uint32_t h, std::vector<uint8_t>& out) {
  const size_t level = bc::astc::ConvertedBytes(w, h), blocks = level / 16, bs = bc::BlockBytes(format);
  const size_t have = std::min(src_bytes, bc::EncodedBytes(format, w, h)) / bs * bs;   // the whole source blocks (a short source: the rest transparent black, as Convert)
  const uint64_t level_key = AstcLevelKey(image, mip, layer);
  if (blocks < astc_cache::kInlineBlocks) {
    out.resize(level);
    bc::astc::Convert(format, src, have, w, h, out.data());
    astc_cache::g_inline.fetch_add(1, std::memory_order_relaxed);
    std::lock_guard<std::mutex> lock(astc_mu);
    astc_latest.erase(level_key);   // a job still out for this level is stale now
    return nullptr;
  }
  const astc_cache::Key key = astc_cache::KeyOf(uint32_t(format), w, h, src, have);
  if (!astc_root.empty()) {
    const astc_cache::Got got = astc_cache::Read(astc_root, bc::astc::kOutputVersion, key, level, out);
    if (got == astc_cache::Got::kHit) {
      astc_cache::g_hits.fetch_add(1, std::memory_order_relaxed);
      std::lock_guard<std::mutex> lock(astc_mu);
      astc_latest.erase(level_key);
      return nullptr;
    }
    if (got == astc_cache::Got::kDamaged && astc_cache::g_damaged.fetch_add(1, std::memory_order_relaxed) == 0)
      Log("[rdr][astc] a cache file did not match its size or hash: deleted, the level encoded again (%ux%u, format %d)", w, h, int(format));
  }
  // A miss: the preview now (S115 ASTCDEVCHECK review: each block's mean colour, bc_astc.h PreviewRange; not transparent black, a hole wherever no loading card
  // covers the encode), the real blocks from the pool (UpdateImage starts the job once the preview is pushed: AstcStartAfter, AstcStart).
  out.resize(level);
  bc::astc::PreviewRange(format, src, have, 0, blocks, out.data());
  auto job = std::make_shared<AstcJob>();
  job->image = image, job->mip = mip, job->layer = layer, job->key = key, job->format = format, job->w = w, job->h = h;
  job->src.assign(src, src + have);
  job->out.resize(level);
  {
    std::lock_guard<std::mutex> lock(astc_mu);
    job->serial = ++astc_serial;
    astc_latest[level_key] = job->serial;
  }
  astc_cache::g_misses.fetch_add(1, std::memory_order_relaxed);
  return job;
}

// The encode pool, the level's last range: the cache file, then the level staged unless it went stale. The look here only spares a staging buffer; the claim that
// counts is UpdateImage's (AstcClaim, with its push under astc_mu).
void Renderer::Impl::AstcFinish(AstcJob& job) {
  if (!astc_root.empty()) {
    const bool written = astc_opened.load(std::memory_order_acquire) && astc_cache::Write(astc_root, bc::astc::kOutputVersion, job.key, job.out.data(), job.out.size());
    (written ? astc_cache::g_writes : astc_cache::g_unwritten).fetch_add(1, std::memory_order_relaxed);
  }
  bool current = false;
  if (!astc_pool->Stopping()) {
    std::lock_guard<std::mutex> lock(astc_mu);
    const auto it = astc_latest.find(AstcLevelKey(job.image, job.mip, job.layer));
    current = it != astc_latest.end() && it->second == job.serial;
  }
  if (!current) {
    astc_cache::g_superseded.fetch_add(1, std::memory_order_relaxed);
    return;
  }
  astc_cache::t_level_serial = job.serial;
  self->UpdateImage(job.image, job.mip, job.layer, job.out.data(), job.out.size());
  astc_cache::t_level_serial = 0;
}

// DestroyImage: a job still out for one of the image's levels is stale (its id may be made again later).
void Renderer::Impl::AstcForget(ImageId image) {
  std::lock_guard<std::mutex> lock(astc_mu);
  for (auto it = astc_latest.begin(); it != astc_latest.end();) it = (it->first >> 32) == uint64_t(image) ? astc_latest.erase(it) : std::next(it);
}

// Shutdown, first: no pool is made from now on; the queued ranges are dropped (their jobs go, and g_pending with them), the running ones finish without staging
// (Stopping), then the summary.
void Renderer::Impl::AstcShutdown() {
  if (!bc_astc) return;
  EncodePool* pool = nullptr;
  {
    std::lock_guard<std::mutex> lock(astc_mu);
    astc_closed = true;
    pool = astc_pool.get();
  }
  if (pool) pool->Stop();   // outside astc_mu: a running task's AstcFinish takes it
  Log("[rdr][astc] at shutdown: %llu level(s) from the cache, %llu encoded on the pool (%llu written to the cache, %llu not), %llu small level(s) inline, %llu damaged file(s) re-encoded, %llu stale",
      static_cast<unsigned long long>(astc_cache::g_hits.load()), static_cast<unsigned long long>(astc_cache::g_misses.load()), static_cast<unsigned long long>(astc_cache::g_writes.load()),
      static_cast<unsigned long long>(astc_cache::g_unwritten.load()), static_cast<unsigned long long>(astc_cache::g_inline.load()), static_cast<unsigned long long>(astc_cache::g_damaged.load()),
      static_cast<unsigned long long>(astc_cache::g_superseded.load()));
}

// Renderer::Create, before any texture: the fixed block set (bc_astc_selfcheck.h MakeSet) encoded, copied into an ASTC 4x4 image, blitted by the device into an RGBA8
// image (nearest, one texel each) and read back; every texel against the reference decode. One command buffer, one wait, on the creating thread (no frame exists yet).
void Renderer::Impl::AstcDecodeCheck() {
  namespace sc = bc::astc::selfcheck;
  sc::Check check;
  const VkFormat astc = VK_FORMAT_ASTC_4x4_UNORM_BLOCK, rgba = VK_FORMAT_R8G8B8A8_UNORM;
  if (!device.FormatHas(astc, VK_FORMAT_FEATURE_BLIT_SRC_BIT)) check.not_run = "the device cannot blit from ASTC 4x4";
  else if (!device.FormatHas(rgba, VK_FORMAT_FEATURE_BLIT_DST_BIT)) check.not_run = "the device cannot blit into RGBA8";
  sc::Set set;
  VkDevice dev = device.device();
  VkImage images[2] = {VK_NULL_HANDLE, VK_NULL_HANDLE};
  Allocation image_mem[2];
  VkBuffer buffers_[2] = {VK_NULL_HANDLE, VK_NULL_HANDLE};
  Allocation buffer_mem[2];
  VkCommandPool pool = VK_NULL_HANDLE;
  std::vector<uint8_t> got;
  const uint32_t w = sc::kRowBlocks * 4;
  uint32_t h = 0;
  const auto make_image = [&](int i, VkFormat format) {
    VkImageCreateInfo info{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
    info.imageType = VK_IMAGE_TYPE_2D, info.format = format, info.extent = {w, h, 1}, info.mipLevels = 1, info.arrayLayers = 1, info.samples = VK_SAMPLE_COUNT_1_BIT;
    info.tiling = VK_IMAGE_TILING_OPTIMAL, info.usage = VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT, info.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    if (vkCreateImage(dev, &info, nullptr, &images[i]) != VK_SUCCESS) return images[i] = VK_NULL_HANDLE, false;
    VkMemoryRequirements needs{};
    vkGetImageMemoryRequirements(dev, images[i], &needs);
    if (!allocator.Alloc(needs, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, 0, false, image_mem[i])) return false;
    vkBindImageMemory(dev, images[i], image_mem[i].memory, image_mem[i].offset);
    return true;
  };
  const auto make_buffer = [&](int i, VkDeviceSize bytes, VkBufferUsageFlags usage) {
    VkBufferCreateInfo info{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
    info.size = bytes, info.usage = usage;
    if (vkCreateBuffer(dev, &info, nullptr, &buffers_[i]) != VK_SUCCESS) return buffers_[i] = VK_NULL_HANDLE, false;
    VkMemoryRequirements needs{};
    vkGetBufferMemoryRequirements(dev, buffers_[i], &needs);
    if (!allocator.Alloc(needs, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, VK_MEMORY_PROPERTY_HOST_CACHED_BIT, true, buffer_mem[i]) || !buffer_mem[i].mapped) return false;
    vkBindBufferMemory(dev, buffers_[i], buffer_mem[i].memory, buffer_mem[i].offset);
    return true;
  };
  if (check.not_run.empty()) {
    set = sc::MakeSet();
    const size_t rows = (set.blocks() + sc::kRowBlocks - 1) / sc::kRowBlocks;
    h = uint32_t(rows) * 4;
    const VkDeviceSize up = VkDeviceSize(rows) * sc::kRowBlocks * 16, down = VkDeviceSize(w) * h * 4;
    if (!make_image(0, astc) || !make_image(1, rgba) || !make_buffer(0, up, VK_BUFFER_USAGE_TRANSFER_SRC_BIT) || !make_buffer(1, down, VK_BUFFER_USAGE_TRANSFER_DST_BIT)) {
      check.not_run = "the check's images or buffers could not be made";
    } else {
      uint8_t* staged = static_cast<uint8_t*>(buffer_mem[0].mapped);
      static constexpr uint8_t kClear[4] = {0, 0, 0, 0};
      uint8_t clear[16];
      bc::astc::detail::EmitConstant(kClear, clear);
      std::memcpy(staged, set.cpu.data(), set.cpu.size());
      for (size_t n = set.blocks(); n < rows * sc::kRowBlocks; ++n) std::memcpy(staged + n * 16, clear, 16);
      VkCommandPoolCreateInfo pool_info{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
      pool_info.queueFamilyIndex = device.queue_family();
      vkCreateCommandPool(dev, &pool_info, nullptr, &pool);
      VkCommandBuffer cmd = VK_NULL_HANDLE;
      VkCommandBufferAllocateInfo alloc{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
      alloc.commandPool = pool, alloc.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY, alloc.commandBufferCount = 1;
      vkAllocateCommandBuffers(dev, &alloc, &cmd);
      VkCommandBufferBeginInfo begin{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
      begin.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
      vkBeginCommandBuffer(cmd, &begin);
      const auto barrier = [&](VkImage image, VkImageLayout from, VkImageLayout to, VkAccessFlags src, VkAccessFlags dst) {
        VkImageMemoryBarrier b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
        b.srcAccessMask = src, b.dstAccessMask = dst, b.oldLayout = from, b.newLayout = to;
        b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        b.image = image, b.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr, 1, &b);
      };
      barrier(images[0], VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 0, VK_ACCESS_TRANSFER_WRITE_BIT);
      barrier(images[1], VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 0, VK_ACCESS_TRANSFER_WRITE_BIT);
      VkBufferImageCopy in{};
      in.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, in.imageExtent = {w, h, 1};
      vkCmdCopyBufferToImage(cmd, buffers_[0], images[0], VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &in);
      barrier(images[0], VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_TRANSFER_READ_BIT);
      VkImageBlit blit{};
      blit.srcSubresource = blit.dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
      blit.srcOffsets[1] = blit.dstOffsets[1] = {int32_t(w), int32_t(h), 1};
      vkCmdBlitImage(cmd, images[0], VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, images[1], VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &blit, VK_FILTER_NEAREST);
      barrier(images[1], VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_TRANSFER_READ_BIT);
      VkBufferImageCopy back{};
      back.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, back.imageExtent = {w, h, 1};
      vkCmdCopyImageToBuffer(cmd, images[1], VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, buffers_[1], 1, &back);
      VkMemoryBarrier to_host{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
      to_host.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT, to_host.dstAccessMask = VK_ACCESS_HOST_READ_BIT;
      vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_HOST_BIT, 0, 1, &to_host, 0, nullptr, 0, nullptr);
      vkEndCommandBuffer(cmd);
      VkSubmitInfo submit{VK_STRUCTURE_TYPE_SUBMIT_INFO};
      submit.commandBufferCount = 1, submit.pCommandBuffers = &cmd;
      if (vkQueueSubmit(device.queue(), 1, &submit, VK_NULL_HANDLE) != VK_SUCCESS || vkQueueWaitIdle(device.queue()) != VK_SUCCESS) {
        check.not_run = "the check's submit failed";
      } else {
        got.assign(static_cast<const uint8_t*>(buffer_mem[1].mapped), static_cast<const uint8_t*>(buffer_mem[1].mapped) + down);
        if (options.astc_check_plant == 1) sc::PlantDecode(set, got.data());   // test only: one texel off (the line must name its mode)
        sc::CompareDecode(check, set, got.data());
      }
    }
  }
  if (pool) vkDestroyCommandPool(dev, pool, nullptr);
  for (int i = 0; i < 2; ++i) {
    if (images[i]) vkDestroyImage(dev, images[i], nullptr);
    if (image_mem[i].memory) allocator.Free(image_mem[i]);
    if (buffers_[i]) vkDestroyBuffer(dev, buffers_[i], nullptr);
    if (buffer_mem[i].memory) allocator.Free(buffer_mem[i]);
  }
  Log("%s", sc::Line(check).c_str());
  if (check.decode_bad) {
    Log("[rdr][astc-selfcheck-first] %s", check.first.c_str());
    Problem("astc_decode", "this device decodes %u of %u of our ASTC 4x4 test blocks otherwise than the spec (worst %d levels, mode %s): a device fault, see [rdr][astc-selfcheck-first]",
            check.decode_bad, check.blocks, check.worst, sc::ModeName(check.worst_mode));
  }
}
