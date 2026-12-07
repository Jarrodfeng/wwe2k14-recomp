
// ---- S112 RCOMPUTE (docs\research\s112\CROWDCULL.md section 4.1, compute_ops.h): general compute over storage buffers, the buffer barriers, the indirect draw ---------------
// One binding rule serves every compute program (Renderer::CreateComputeProgram): binding 0 = the frame ring's constants (a dynamic uniform block of kComputeConstantBytes at
// ComputeOp::constants), bindings 1..8 = the op's storage buffers (bindings past buffer_count repeat the last one: every binding a shader uses statically must be valid). S112
// RCOMPUTE2 review: a program's layout holds binding 0 and only the buffer and image bindings its SPIR-V declares (ComputeShapeOf: up to the highest of each range), one layout per
// shape (ComputeLayoutFor), so a program of buffers alone never asks the device for storage images (Vulkan's floor is 4 a stage; the light cubes need 6) and a program asking
// more than the device allows is refused, alone. The descriptor pool is per frame slot, reset at the slot's first compute of a Render (the slot's fence was waited: none of its
// sets is in flight).
// A buffer made with a kBufUsage* bit is TRACKED: its BufferEntry keeps the last GPU write (stage, access), the stages that read it since, and what that write was made
// visible to. Every compute access (RecordCompute) and every draw read of a tracked buffer (PassBufferReads: vertex, index, indirect, before the pass begins) asks
// BufferAccess for the barrier it needs; those barriers go out with the image barriers in FlushBarriers. Untracked buffers (the CPU-written vertex / index buffers) keep
// the upload barrier alone, so a frame with no tracked buffer records exactly what it did before.
// A keyed step (ComputeOp::content_key) whose written images already hold its key from a recorded step is not recorded (RecordCompute; the light cubes' direction table).
// S112 RCOMPUTE2: bindings 9..14 = the op's storage images (ComputeOp::images: mip 0, every layer, in GENERAL; bindings past image_count repeat the last one). RecordCompute moves each
// image to GENERAL for the dispatch with Transition (its layout and access are tracked as every image's, so a later pass sampling it, a copy or another step gets its barrier from
// there); a whole write (ComputeImage::write 2) discards the old contents. The light cubes (renderer_adapter\binder\prelight_alias.inc) and the movie frames (yuv_convert.inc) run
// here: the renderer has no other compute path.

static_assert(kComputeConstantBytes == kConstantRange, "S112 RCOMPUTE: a compute program's constants block is the draws' constant range (the ring always has it past an offset)");

// S112 RCOMPUTE2 review: the storage buffers (bindings 1..8) and storage images (9..14) a program declares: the highest binding of each range its SPIR-V decorates (OpDecorate
// Binding). False: the words are not SPIR-V, or a binding lies past 14 (no layout of ours has it).
static bool ComputeShapeOf(const uint32_t* words, size_t count, uint32_t& buffers, uint32_t& images) {
  buffers = images = 0;
  if (count < 5 || words[0] != 0x07230203u) return false;
  for (size_t i = 5; i < count;) {
    const uint32_t n = words[i] >> 16, opcode = words[i] & 0xFFFFu;
    if (n == 0 || i + n > count) return false;
    if (opcode == 71 /* OpDecorate */ && n >= 4 && words[i + 2] == 33 /* Binding */) {
      const uint32_t b = words[i + 3];
      if (b > uint32_t(kMaxComputeBuffers + kMaxComputeImages)) return false;
      if (b >= 1 && b <= uint32_t(kMaxComputeBuffers)) buffers = std::max(buffers, b);
      if (b > uint32_t(kMaxComputeBuffers)) images = std::max(images, b - uint32_t(kMaxComputeBuffers));
    }
    i += n;
  }
  return true;
}

bool Renderer::Impl::ComputeInit() {   // under cp_mutex; tried once (the layouts are made per program shape: ComputeLayoutFor)
  if (cp_state != 0) return cp_state == 1;
  cp_state = 2;
  if (!device.caps().compute) return false;
  VkDevice dev = device.device();
  const uint32_t n = uint32_t(slots.size());
  cp_pools.assign(n, VK_NULL_HANDLE);
  cp_pool_serial.assign(n, 0);
  VkDescriptorPoolSize sizes[3] = {{VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC, kComputeSetsPerSlot}, {VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, kComputeSetsPerSlot * uint32_t(kMaxComputeBuffers)},
                                   {VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, kComputeSetsPerSlot * uint32_t(kMaxComputeImages)}};
  VkDescriptorPoolCreateInfo pool_info{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
  pool_info.maxSets = kComputeSetsPerSlot, pool_info.poolSizeCount = 3, pool_info.pPoolSizes = sizes;
  for (uint32_t s = 0; s < n; ++s)
    if (vkCreateDescriptorPool(dev, &pool_info, nullptr, &cp_pools[s]) != VK_SUCCESS) return false;
  cp_state = 1;
  return true;
}

// S112 RCOMPUTE2 review: the set layout and pipeline layout of one shape (shape = buffers * (kMaxComputeImages + 1) + images): binding 0 the ring's constants, bindings
// 1..buffers the storage buffers, 9..8 + images the storage images. Made at the first program of the shape, kept until ComputeShutdown. Under cp_mutex.
bool Renderer::Impl::ComputeLayoutFor(uint32_t shape) {
  if (shape >= kComputeShapes) return false;
  if (cp_layouts[shape]) return true;
  const uint32_t nb = shape / (uint32_t(kMaxComputeImages) + 1), ni = shape % (uint32_t(kMaxComputeImages) + 1);
  VkDescriptorSetLayoutBinding bindings[1 + kMaxComputeBuffers + kMaxComputeImages] = {};
  uint32_t count = 0;
  bindings[count++] = {0, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr};
  for (uint32_t b = 1; b <= nb; ++b) bindings[count++] = {b, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr};
  for (uint32_t k = 0; k < ni; ++k) bindings[count++] = {1 + uint32_t(kMaxComputeBuffers) + k, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr};
  VkDevice dev = device.device();
  VkDescriptorSetLayoutCreateInfo layout_info{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
  layout_info.bindingCount = count;
  layout_info.pBindings = bindings;
  VkDescriptorSetLayout set_layout = VK_NULL_HANDLE;
  if (vkCreateDescriptorSetLayout(dev, &layout_info, nullptr, &set_layout) != VK_SUCCESS) return false;
  VkPipelineLayoutCreateInfo pl_info{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
  pl_info.setLayoutCount = 1;
  pl_info.pSetLayouts = &set_layout;
  VkPipelineLayout layout = VK_NULL_HANDLE;
  if (vkCreatePipelineLayout(dev, &pl_info, nullptr, &layout) != VK_SUCCESS) {
    vkDestroyDescriptorSetLayout(dev, set_layout, nullptr);
    return false;
  }
  cp_set_layouts[shape] = set_layout, cp_layouts[shape] = layout;
  return true;
}

void Renderer::Impl::ComputeShutdown(VkDevice dev) {
  const uint32_t count = cp_count.load(std::memory_order_acquire);
  for (uint32_t p = 0; p < count; ++p)
    if (cp_pipelines[p]) vkDestroyPipeline(dev, cp_pipelines[p], nullptr);
  for (VkDescriptorPool pool : cp_pools)
    if (pool) vkDestroyDescriptorPool(dev, pool, nullptr);
  for (uint32_t s = 0; s < kComputeShapes; ++s) {
    if (cp_layouts[s]) vkDestroyPipelineLayout(dev, cp_layouts[s], nullptr);
    if (cp_set_layouts[s]) vkDestroyDescriptorSetLayout(dev, cp_set_layouts[s], nullptr);
    cp_layouts[s] = VK_NULL_HANDLE, cp_set_layouts[s] = VK_NULL_HANDLE;
  }
  cp_pools.clear();
}

uint16_t Renderer::CreateComputeProgram(const uint32_t* spirv, size_t bytes) {
  Impl& im = *impl_;
  std::lock_guard<std::mutex> lock(im.cp_mutex);
  if (!im.ComputeInit()) {
    Log("[rdr][compute] no compute program: the device's queue cannot dispatch, or the compute layout could not be made");
    return kNoComputeProgram;
  }
  // S112 CROWDSKIN2: a program IS its SPIR-V words: the same words again are the same program (found by hash, confirmed byte for byte), so a caller that creates once per
  // object (a LiveCrowd per front end, a frame_rig serve job) never fills the table. Offline plant 4 (compute_unit twin 5): every create makes a new program.
  uint64_t hash = 1469598103934665603ull;
  for (size_t b = 0; spirv && b < bytes; ++b) hash = (hash ^ reinterpret_cast<const uint8_t*>(spirv)[b]) * 1099511628211ull;
  if (spirv && bytes && bytes % 4 == 0 && g_compute_plant.load(std::memory_order_relaxed) != 4)
    for (uint32_t p = 0, made = im.cp_count.load(std::memory_order_relaxed); p < made; ++p)
      if (im.cp_hash[p] == hash && im.cp_words[p].size() * 4 == bytes && std::memcmp(im.cp_words[p].data(), spirv, bytes) == 0) return uint16_t(p);
  const uint32_t id = im.cp_count.load(std::memory_order_relaxed);
  if (id >= kMaxComputePrograms) {
    Log("[rdr][compute] no compute program: the table is full (%u)", kMaxComputePrograms);
    return kNoComputeProgram;
  }
  uint32_t shape_buffers = 0, shape_images = 0;   // S112 RCOMPUTE2 review: the layout follows what the program declares
  if (!spirv || !bytes || bytes % 4 || !ComputeShapeOf(spirv, bytes / 4, shape_buffers, shape_images)) {
    Log("[rdr][compute] no compute program: the words are not SPIR-V, or a binding lies past %d (%zu bytes)", kMaxComputeBuffers + kMaxComputeImages, bytes);
    return kNoComputeProgram;
  }
  if (g_compute_plant.load(std::memory_order_relaxed) == 6) shape_buffers = uint32_t(kMaxComputeBuffers), shape_images = uint32_t(kMaxComputeImages);   // offline plant 6 (compute_unit twin 7): the whole layout
  const VkPhysicalDeviceLimits& limits = im.device.properties().limits;
  const int test_images = g_compute_image_limit.load(std::memory_order_relaxed);   // (offline only: compute_unit's small device)
  const uint32_t max_images = test_images >= 0 ? uint32_t(test_images) : limits.maxPerStageDescriptorStorageImages;
  if (shape_images > max_images || shape_buffers > limits.maxPerStageDescriptorStorageBuffers) {
    Log("[rdr][compute] no compute program: it declares %u storage buffers and %u storage images, the device allows %u and %u a stage", shape_buffers, shape_images,
        limits.maxPerStageDescriptorStorageBuffers, max_images);
    return kNoComputeProgram;
  }
  const uint32_t shape = shape_buffers * (uint32_t(kMaxComputeImages) + 1) + shape_images;
  if (!im.ComputeLayoutFor(shape)) {
    Log("[rdr][compute] no compute program: its layout (%u storage buffers, %u storage images) could not be made", shape_buffers, shape_images);
    return kNoComputeProgram;
  }
  VkDevice dev = im.device.device();
  VkShaderModuleCreateInfo mi{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
  mi.codeSize = bytes, mi.pCode = spirv;
  VkShaderModule module = VK_NULL_HANDLE;
  if (!spirv || !bytes || vkCreateShaderModule(dev, &mi, nullptr, &module) != VK_SUCCESS) {
    Log("[rdr][compute] no compute program: the shader module was refused (%zu bytes)", bytes);
    return kNoComputeProgram;
  }
  VkComputePipelineCreateInfo ci{VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO};
  ci.stage = {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_COMPUTE_BIT, module, "main", nullptr};
  ci.layout = im.cp_layouts[shape];
  VkPipeline pipeline = VK_NULL_HANDLE;
  VkResult made;
  {
    std::shared_lock<std::shared_mutex> cache_hold(im.pipeline_cache_mutex);   // S115 PIPESAVE review: never inside the save worker's blob read (impl_state.inc pipeline_cache_mutex)
    made = vkCreateComputePipelines(dev, im.pipeline_cache, 1, &ci, nullptr, &pipeline);
  }
  vkDestroyShaderModule(dev, module, nullptr);   // (a pipeline keeps what it needs)
  if (made != VK_SUCCESS) {
    Log("[rdr][compute] no compute program: vkCreateComputePipelines returned %d", int(made));
    return kNoComputeProgram;
  }
  im.cp_pipelines[id] = pipeline;
  im.store_compute_built.store(true, std::memory_order_release);   // S115 PIPESAVE: new driver-cache work (saved at Create's end or the next settled save; an unchanged blob is not rewritten)
  im.cp_hash[id] = hash;
  im.cp_shape[id] = uint8_t(shape);
  if (bytes % 4 == 0) im.cp_words[id].assign(spirv, spirv + bytes / 4);   // (words that are not whole are never matched again)
  im.cp_count.store(id + 1, std::memory_order_release);   // published: a ComputeOp naming it passes the compile from now on
  return uint16_t(id);
}

// Why a ComputeOp cannot run (dropped whole by the compile, never indexed), or null.
const char* Renderer::Impl::ComputeOpProblem(const ComputeOp& op) {
  if (op.program >= cp_count.load(std::memory_order_acquire)) return "its program is not made";
  if (op.buffer_count > kMaxComputeBuffers || op.image_count > kMaxComputeImages || op.buffer_count + op.image_count == 0) return "buffer_count over 8, image_count over 6, or nothing bound";
  const uint32_t shape = cp_shape[op.program];   // S112 RCOMPUTE2 review: every binding the program declares gets a descriptor (published with the program: cp_count, acquire above)
  if ((shape / (uint32_t(kMaxComputeImages) + 1) && !op.buffer_count) || (shape % (uint32_t(kMaxComputeImages) + 1) && !op.image_count)) return "its program declares storage buffers or images the op names none of";
  if (!op.groups[0] || !op.groups[1] || !op.groups[2]) return "a group count is 0";
  const VkDeviceSize align = std::max<VkDeviceSize>(1, device.properties().limits.minStorageBufferOffsetAlignment);
  const uint32_t limit = buffers.high_water();
  for (uint32_t b = 0; b < op.buffer_count; ++b) {
    const ComputeBuffer& cb = op.buffers[b];
    if (cb.buffer == kNoBuffer || cb.buffer == kFrameGeometry || cb.buffer >= limit || !buffers[cb.buffer].live) return "a buffer that is not there";
    const BufferEntry& e = buffers[cb.buffer];
    if (!(e.usage & kBufUsageStorage)) return "a buffer made without kBufUsageStorage";
    if (cb.offset % align) return "a buffer offset off the device's storage alignment";
    if (cb.offset >= e.bytes || (cb.bytes && uint64_t(cb.offset) + cb.bytes > e.bytes)) return "a range past the buffer's end";
  }
  const uint32_t image_limit = images.high_water();   // S112 RCOMPUTE2
  for (uint32_t i = 0; i < op.image_count; ++i) {
    const ImageId id = op.images[i].image;
    if (id == kNoImage || id >= image_limit || !images[id].live) return "an image that is not there";
    const ImageEntry& e = images[id];
    if (!(e.vk_usage & VK_IMAGE_USAGE_STORAGE_BIT)) return "an image made without kUsageStorage";
    if (e.depth || e.desc.samples != 1) return "a depth or multisampled image";
  }
  return nullptr;
}

// Compile (the persistence walk, backwards): the tracked buffers a persistent pass's draws read.
void Renderer::Impl::ComputeNoteReads(const Frame& frame, const PassPlan& plan) {
  const uint32_t limit = buffers.high_water();
  for (uint32_t i = plan.first_op; i < plan.end_op; ++i) {
    if (frame.ops[i].kind != OpKind::Draw) continue;
    const DrawOp& d = frame.draws[frame.ops[i].index];
    const BufferId ids[4] = {d.vertex[0].buffer, d.vertex[1].buffer, d.index.buffer, d.indirect.buffer};
    for (BufferId id : ids)
      if (id != kNoBuffer && id != kFrameGeometry && id < limit && buffers[id].usage && std::find(cp_needed.begin(), cp_needed.end(), id) == cp_needed.end()) cp_needed.push_back(id);
  }
}

// A compute step is persistent (once per game frame, also in a frame never shown; not repeated by a redraw) when it is `lasting`, a later persistent step reads a buffer it
// writes, or (S112 RCOMPUTE2) it writes an image by the copies' rule (S102 L1b review F1: a destination that carries state, a later persistent step needs, is lasting or no
// frame has read yet; rdr::g_light_cube_plant 4 = the light cubes' first rule, without the last two); what a persistent compute reads is then needed by a persistent step too.
// Otherwise it runs with the frame's display work.
bool Renderer::Impl::ComputePersistent(const ComputeOp& op) {
  bool persistent = op.lasting != 0;
  for (uint32_t b = 0; b < op.buffer_count && !persistent; ++b)
    persistent = op.buffers[b].write && std::find(cp_needed.begin(), cp_needed.end(), op.buffers[b].buffer) != cp_needed.end();
  const bool old_rule = g_light_cube_plant.load(std::memory_order_relaxed) == 4;
  for (uint32_t i = 0; i < op.image_count && !persistent; ++i) {
    if (!op.images[i].write) continue;
    const ImageEntry& e = images[op.images[i].image];
    persistent = e.carries_state || state_needed[op.images[i].image] || (!old_rule && ((e.desc.usage & kUsageLasting) || !e.ever_read));
  }
  if (persistent) {
    for (uint32_t b = 0; b < op.buffer_count; ++b)
      if (!op.buffers[b].write && std::find(cp_needed.begin(), cp_needed.end(), op.buffers[b].buffer) == cp_needed.end()) cp_needed.push_back(op.buffers[b].buffer);
    for (uint32_t i = 0; i < op.image_count; ++i)
      if (op.images[i].write != 2) state_needed[op.images[i].image] = 1;   // an image it reads (or writes in part) holds what a persistent step needs
  }
  return persistent;
}

// The barrier a GPU access of a tracked buffer needs, queued for the next FlushBarriers. A write waits for the last write and every read since (WAW, WAR); a read waits for
// the last write unless that write was already made visible to this stage and access.
void Renderer::Impl::BufferAccess(BufferId id, VkPipelineStageFlags stage, VkAccessFlags access) {
  if (id == kNoBuffer || id == kFrameGeometry || id >= buffers.high_water()) return;
  BufferEntry& e = buffers[id];
  if (!e.live || !e.usage) return;   // untracked: the upload barrier covers it
  const bool planted = stage == VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT && g_compute_plant.load(std::memory_order_relaxed) == 3;   // offline plant 3 (compute_unit twin 4): no barrier before a compute access
  const auto push = [&](VkPipelineStageFlags src_stage, VkAccessFlags src_access) {
    if (planted) return;
    VkBufferMemoryBarrier barrier{VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER};
    barrier.srcAccessMask = src_access, barrier.dstAccessMask = access;
    barrier.srcQueueFamilyIndex = barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.buffer = e.buffer, barrier.offset = 0, barrier.size = VK_WHOLE_SIZE;
    buffer_barriers.push_back(barrier);
    barrier_src |= src_stage, barrier_dst |= stage;
  };
  const VkAccessFlags written = access & (VK_ACCESS_SHADER_WRITE_BIT | VK_ACCESS_TRANSFER_WRITE_BIT);   // S112 BCASTCGPU: a copy / update into the buffer is a write like a shader's (the YUV step's staged planes)
  if (written) {
    if (e.w_access || e.r_stages) push(e.w_stage | e.r_stages, e.w_access);
    e.w_stage = stage, e.w_access = written, e.r_stages = 0, e.vis_stages = 0, e.vis_access = 0;
    return;
  }
  if (e.w_access && ((e.vis_stages & stage) != stage || (e.vis_access & access) != access)) {
    push(e.w_stage, e.w_access);
    e.vis_stages |= stage, e.vis_access |= access;
  }
  e.r_stages |= stage;
}

// RecordPass, before the pass begins (barriers cannot go inside it): the reads of the pass's draws of tracked buffers. Nothing to do until a tracked buffer exists.
void Renderer::Impl::PassBufferReads(const Frame& frame, const PassPlan& pass) {
  if (!cp_any_tracked.load(std::memory_order_relaxed)) return;
  for (uint32_t i = pass.first_op; i < pass.end_op; ++i) {
    if (frame.ops[i].kind != OpKind::Draw) continue;
    const DrawOp& d = frame.draws[frame.ops[i].index];
    for (uint32_t b = 0; b < 2; ++b) BufferAccess(d.vertex[b].buffer, VK_PIPELINE_STAGE_VERTEX_INPUT_BIT, VK_ACCESS_VERTEX_ATTRIBUTE_READ_BIT);
    BufferAccess(d.index.buffer, VK_PIPELINE_STAGE_VERTEX_INPUT_BIT, VK_ACCESS_INDEX_READ_BIT);
    if (d.indirect.buffer == kNoBuffer) continue;
    if (d.index.buffer == kNoBuffer) Problem("indirect_bad", "op %u: an indirect draw with no index buffer (DrawOp::indirect is for indexed draws)", i);
    BufferAccess(d.indirect.buffer, VK_PIPELINE_STAGE_DRAW_INDIRECT_BIT, VK_ACCESS_INDIRECT_COMMAND_READ_BIT);
  }
}

void Renderer::Impl::RecordCompute(VkCommandBuffer cmd, const ComputeOp& op, uint32_t slot_index, VkDeviceSize ring_base) {
  if (op.program >= cp_count.load(std::memory_order_acquire) || slot_index >= cp_pools.size()) {
    Problem("compute_bad", "a compute step the compile let through cannot record (program %u, slot %u)", unsigned(op.program), slot_index);
    return;
  }
  const uint32_t n = op.buffer_count, m = op.image_count;
  bool first[kMaxComputeImages] = {}, written[kMaxComputeImages] = {}, whole[kMaxComputeImages] = {};   // per image named: its first naming, and its accesses in this step joined (the light cubes name the last cube again)
  for (uint32_t i = 0; i < m && i < uint32_t(kMaxComputeImages); ++i) {
    first[i] = true, whole[i] = true;
    for (uint32_t j = 0; j < m && j < uint32_t(kMaxComputeImages); ++j) {
      if (op.images[j].image != op.images[i].image) continue;
      first[i] = first[i] && j >= i;
      written[i] = written[i] || op.images[j].write != 0, whole[i] = whole[i] && op.images[j].write == 2;
    }
  }
  if (op.content_key) {   // S112 RCOMPUTE2 review: a keyed step whose every written image holds its key from a recorded step (and nothing wrote it since: Transition) has nothing to do
    bool held = false;
    for (uint32_t i = 0; i < m && i < uint32_t(kMaxComputeImages); ++i) {
      if (!written[i]) continue;
      held = whole[i] && images[op.images[i].image].content_key == op.content_key;
      if (!held) break;
    }
    if (held) return;
  }
  VkDevice dev = device.device();
  if (cp_pool_serial[slot_index] != serial + 1) {   // the slot's first compute of this Render: its sets from the last use of the slot are done
    vkResetDescriptorPool(dev, cp_pools[slot_index], 0);
    cp_pool_serial[slot_index] = serial + 1;
  }
  VkDescriptorSetAllocateInfo alloc{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
  const uint32_t shape = cp_shape[op.program];   // S112 RCOMPUTE2 review: the program's own layout (the bindings it declares)
  const uint32_t nb = shape / (uint32_t(kMaxComputeImages) + 1), ni = shape % (uint32_t(kMaxComputeImages) + 1);
  alloc.descriptorPool = cp_pools[slot_index], alloc.descriptorSetCount = 1, alloc.pSetLayouts = &cp_set_layouts[shape];
  VkDescriptorSet set = VK_NULL_HANDLE;
  if (vkAllocateDescriptorSets(dev, &alloc, &set) != VK_SUCCESS) {
    Problem("compute_sets_full", "more than %u compute steps in one frame", kComputeSetsPerSlot);
    return;
  }
  VkDescriptorBufferInfo infos[1 + kMaxComputeBuffers];
  VkDescriptorImageInfo image_infos[kMaxComputeImages];
  VkWriteDescriptorSet writes[1 + kMaxComputeBuffers + kMaxComputeImages];
  uint32_t write_count = 0;
  const auto write = [&](uint32_t binding, VkDescriptorType type, const VkDescriptorBufferInfo* buffer, const VkDescriptorImageInfo* image) {
    VkWriteDescriptorSet& w = writes[write_count++];
    w = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
    w.dstSet = set, w.dstBinding = binding, w.descriptorCount = 1, w.descriptorType = type, w.pBufferInfo = buffer, w.pImageInfo = image;
  };
  infos[0] = {ring, 0, kComputeConstantBytes};
  write(0, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC, &infos[0], nullptr);
  for (uint32_t b = 0; n && b < nb; ++b) {   // the program's buffer bindings (ComputeOpProblem: an op names at least one buffer when its program declares any)
    const ComputeBuffer& cb = op.buffers[std::min(b, n - 1)];
    infos[1 + b] = {buffers[cb.buffer].buffer, cb.offset, cb.bytes ? VkDeviceSize(cb.bytes) : VK_WHOLE_SIZE};
    write(1 + b, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, &infos[1 + b], nullptr);
  }
  for (uint32_t i = 0; m && i < ni; ++i) {   // S112 RCOMPUTE2: the program's image bindings: mip 0, every layer (TargetView: a 2D array for several layers), in GENERAL
    ImageEntry& e = images[op.images[std::min(i, m - 1)].image];
    image_infos[i] = {VK_NULL_HANDLE, TargetView(e, 0, 0, e.layers), VK_IMAGE_LAYOUT_GENERAL};
    write(1 + uint32_t(kMaxComputeBuffers) + i, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, nullptr, &image_infos[i]);
  }
  vkUpdateDescriptorSets(dev, write_count, writes, 0, nullptr);
  for (uint32_t b = 0; b < n; ++b)
    BufferAccess(op.buffers[b].buffer, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, op.buffers[b].write ? (VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT) : VK_ACCESS_SHADER_READ_BIT);
  const bool image_plant = g_compute_plant.load(std::memory_order_relaxed) == 5;   // offline plant 5 (compute_unit twin 6): the images are not moved to GENERAL
  for (uint32_t i = 0; i < m && !image_plant; ++i) {   // each image once
    if (!first[i]) continue;
    ImageEntry& e = images[op.images[i].image];
    const VkAccessFlags access = !written[i] ? VK_ACCESS_SHADER_READ_BIT : whole[i] ? VK_ACCESS_SHADER_WRITE_BIT : (VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT);
    Transition(e, 0, e.layers, VK_IMAGE_LAYOUT_GENERAL, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, access, written[i] && whole[i], true);   // a whole write discards the old contents; every layer in ONE ranged barrier (S102 L1b)
  }
  FlushBarriers(cmd);
  const uint32_t offset = uint32_t(ring_base + op.constants);
  vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, cp_pipelines[op.program]);
  vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, cp_layouts[shape], 0, 1, &set, 1, &offset);
  vkCmdDispatch(cmd, op.groups[0], op.groups[1], op.groups[2]);
  if (options.counts) ++counts_cur.total.dispatches, ++counts_cur.total.pipeline_binds, ++counts_cur.total.descriptor_binds;
  for (uint32_t i = 0; i < m; ++i)   // S112 RCOMPUTE2 review: what the images it wrote now hold (a whole write by a keyed step: its key; any other write: none)
    if (first[i] && written[i]) images[op.images[i].image].content_key = whole[i] ? op.content_key : 0;
  if (op.content_key) cp_keyed_records.fetch_add(1, std::memory_order_relaxed);
  if (g_compute_plant.load(std::memory_order_relaxed) == 1 || g_light_cube_plant.load(std::memory_order_relaxed) == 1) {   // planted: what it wrote is "readable already": the barrier before its readers is left out (only validation sees it)
    for (uint32_t b = 0; b < n; ++b)
      if (op.buffers[b].write) buffers[op.buffers[b].buffer].vis_stages = ~0u, buffers[op.buffers[b].buffer].vis_access = ~0u;
    for (uint32_t i = 0; i < m; ++i)
      if (op.images[i].write)
        for (SubresourceState& s : images[op.images[i].image].states) s.layout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, s.stage = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, s.access = VK_ACCESS_SHADER_READ_BIT;
  }
}

// An indexed draw: plain, or indirect (ONE VkDrawIndexedIndirectCommand at DrawOp::indirect; its counts are the GPU's, so only the draw is counted).
void Renderer::Impl::IssueIndexed(VkCommandBuffer cmd, const DrawOp& d, int32_t base_vertex, CallCounts& pc) {
  if (d.indirect.buffer == kNoBuffer) {
    vkCmdDrawIndexed(cmd, d.count, d.instances, d.first, base_vertex, 0);
    ++pc.indexed_draws, pc.indices += uint64_t(d.count) * d.instances;
    return;
  }
  const BufferId id = d.indirect.buffer;
  if (id == kFrameGeometry || id >= buffers.high_water() || !buffers[id].live || !(buffers[id].usage & kBufUsageIndirect) || (d.indirect.offset & 3u) ||
      uint64_t(d.indirect.offset) + sizeof(VkDrawIndexedIndirectCommand) > buffers[id].bytes) {
    Problem("indirect_bad", "an indirect draw names buffer %u at %u: not a live buffer made with kBufUsageIndirect, or its record is not inside it", unsigned(id), d.indirect.offset);
    return;
  }
  vkCmdDrawIndexedIndirect(cmd, buffers[id].buffer, d.indirect.offset, 1, sizeof(VkDrawIndexedIndirectCommand));
  ++pc.indexed_draws;
}

// ApplyUploads' buffer-copy barriers: once a tracked buffer exists, an upload also waits for compute writes and indirect reads, and is made visible to them.
void Renderer::Impl::UploadStagesExtra(VkPipelineStageFlags& src, VkAccessFlags& src_access, VkPipelineStageFlags& dst, VkAccessFlags& dst_access) {
  if (!cp_any_tracked.load(std::memory_order_relaxed) || g_compute_plant.load(std::memory_order_relaxed) == 2) return;   // (offline plant 2, compute_unit twin 3: the upload barriers stay as they were)
  src |= VK_PIPELINE_STAGE_DRAW_INDIRECT_BIT, dst |= VK_PIPELINE_STAGE_DRAW_INDIRECT_BIT;
  dst_access |= VK_ACCESS_INDIRECT_COMMAND_READ_BIT;
  if (!device.caps().compute) return;
  src |= VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, dst |= VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT;
  src_access |= VK_ACCESS_SHADER_WRITE_BIT, dst_access |= VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT;
}
