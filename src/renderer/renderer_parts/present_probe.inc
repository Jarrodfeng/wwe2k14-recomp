
// S114 MALIDIAG (present_probe.h): the boot picture check's GPU half. The host arms it; the next Render that records a present draws the present's picture a
// second time into an image of our own (RecordProbeTwin, from RecordPresent) and copies, after the present pass (and the cap's blit), F's centre, F's box pixel
// and the twin's centre into one 16-byte host-visible buffer; the reading is taken when that frame's slot fence has been waited by a later Render (never a wait
// of its own). One look in flight at a time, from presented frame 30 until a reading decides (present_probe.h Looker): each costs the twin's pass and these
// copies on its frame only. The swapchain's images are never read and their usage never widened.

bool Renderer::Impl::EnsureProbeBuffer() {
  if (probe_buffer) return probe_memory.mapped != nullptr;
  VkDevice dev = device.device();
  VkBufferCreateInfo info{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
  info.size = 16;
  info.usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT;
  if (vkCreateBuffer(dev, &info, nullptr, &probe_buffer) != VK_SUCCESS) {
    probe_buffer = VK_NULL_HANDLE;
    return false;
  }
  VkMemoryRequirements needs{};
  vkGetBufferMemoryRequirements(dev, probe_buffer, &needs);
  if (!allocator.Alloc(needs, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, VK_MEMORY_PROPERTY_HOST_CACHED_BIT, true, probe_memory)) {
    vkDestroyBuffer(dev, probe_buffer, nullptr);
    probe_buffer = VK_NULL_HANDLE;
    return false;
  }
  vkBindBufferMemory(dev, probe_buffer, probe_memory.memory, probe_memory.offset);
  return probe_memory.mapped != nullptr;
}

void Renderer::Impl::ReleaseProbeTwin() {
  VkDevice dev = device.device();
  ProbeTwin& t = probe_twin;
  if (t.framebuffer) vkDestroyFramebuffer(dev, t.framebuffer, nullptr);
  if (t.view) vkDestroyImageView(dev, t.view, nullptr);
  if (t.image) vkDestroyImage(dev, t.image, nullptr);
  if (t.memory) vkFreeMemory(dev, t.memory, nullptr);
  if (t.pass) vkDestroyRenderPass(dev, t.pass, nullptr);
  t = ProbeTwin{};
}

// RecordPresent, right after its pass ended, while a check is armed: `draw` (the present's own bind + state + draw) again, into an image of ours with the
// swapchain's draw size and format, in a pass compatible with the swapchain's (Swapchain::MakeProbePass: the same format and dependencies, so the present's
// pipeline is valid in it) with the present's load op (`dont_care`: the no-clear present drawing a picture). The twin's centre goes to the probe buffer at 8.
// Its image lives until CollectProbe (the frame's fence was waited) or Shutdown.
void Renderer::Impl::RecordProbeTwin(VkCommandBuffer cmd, bool dont_care, const present_probe::DrawPicture& draw) {
  Probe& p = probe;
  p.twin_drawn = false;
  ReleaseProbeTwin();   // (a twin still held is idle: the last check's frame was collected before this check could be armed)
  const VkFormat format = swapchain.format();
  const bool bgra = format == VK_FORMAT_B8G8R8A8_UNORM || format == VK_FORMAT_B8G8R8A8_SRGB;
  if (!bgra && format != VK_FORMAT_R8G8B8A8_UNORM && format != VK_FORMAT_R8G8B8A8_SRGB) return;   // the reading's 4 bytes are 8-bit RGBA / BGRA only (UNDECIDED otherwise)
  const VkExtent2D ext = swapchain.extent();
  if (!ext.width || !ext.height || !EnsureProbeBuffer()) return;
  VkDevice dev = device.device();
  ProbeTwin& t = probe_twin;
  t.pass = swapchain.MakeProbePass(dont_care ? VK_ATTACHMENT_LOAD_OP_DONT_CARE : VK_ATTACHMENT_LOAD_OP_CLEAR);
  VkImageCreateInfo info{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
  info.imageType = VK_IMAGE_TYPE_2D;
  info.format = format;
  info.extent = {ext.width, ext.height, 1};
  info.mipLevels = 1;
  info.arrayLayers = 1;
  info.samples = VK_SAMPLE_COUNT_1_BIT;
  info.tiling = VK_IMAGE_TILING_OPTIMAL;
  info.usage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
  info.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
  bool ok = t.pass && vkCreateImage(dev, &info, nullptr, &t.image) == VK_SUCCESS;
  if (ok) {
    VkMemoryRequirements need{};
    vkGetImageMemoryRequirements(dev, t.image, &need);
    VkMemoryAllocateInfo alloc{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
    alloc.allocationSize = need.size;
    const int type = device.FindMemoryType(need.memoryTypeBits, 0, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    alloc.memoryTypeIndex = uint32_t(type);
    ok = type >= 0 && vkAllocateMemory(dev, &alloc, nullptr, &t.memory) == VK_SUCCESS && vkBindImageMemory(dev, t.image, t.memory, 0) == VK_SUCCESS;
  }
  if (ok) {
    VkImageViewCreateInfo view{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
    view.image = t.image;
    view.viewType = VK_IMAGE_VIEW_TYPE_2D;
    view.format = format;
    view.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    ok = vkCreateImageView(dev, &view, nullptr, &t.view) == VK_SUCCESS;
  }
  if (ok) {
    VkFramebufferCreateInfo fb{VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO};
    fb.renderPass = t.pass;
    fb.attachmentCount = 1;
    fb.pAttachments = &t.view;
    fb.width = ext.width;
    fb.height = ext.height;
    fb.layers = 1;
    ok = vkCreateFramebuffer(dev, &fb, nullptr, &t.framebuffer) == VK_SUCCESS;
  }
  if (!ok) {   // no twin: the reading says the present's output was not read (UNDECIDED, no switch)
    ReleaseProbeTwin();
    return;
  }
  VkClearValue clear{};
  VkRenderPassBeginInfo begin{VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO};
  begin.renderPass = t.pass;
  begin.framebuffer = t.framebuffer;
  begin.renderArea.extent = ext;
  begin.clearValueCount = 1;
  begin.pClearValues = &clear;
  vkCmdBeginRenderPass(cmd, &begin, VK_SUBPASS_CONTENTS_INLINE);
  draw();
  vkCmdEndRenderPass(cmd);
  VkImageMemoryBarrier to_src{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
  to_src.srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
  to_src.dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
  to_src.oldLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;   // the pass's final layout (MakeProbePass)
  to_src.newLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
  to_src.srcQueueFamilyIndex = to_src.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
  to_src.image = t.image;
  to_src.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
  vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr, 1, &to_src);
  CountBarrier(1);
  VkBufferImageCopy region{};
  region.bufferOffset = 8;
  region.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
  region.imageOffset = {int32_t(ext.width / 2), int32_t(ext.height / 2), 0};   // the panel centre = the picture's centre whatever the quarter turn (the fit is centred)
  region.imageExtent = {1, 1, 1};
  vkCmdCopyImageToBuffer(cmd, t.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, probe_buffer, 1, &region);
  CountCopy();
  p.twin_drawn = true, p.pass_bgra = bgra;
}

void Renderer::Impl::RecordProbe(VkCommandBuffer cmd, const PresentOp& present, bool presented, uint32_t image_index, uint32_t slot_index) {
  Probe& p = probe;
  p.armed = false;
  p.recorded = true, p.ready = false, p.slot = slot_index, p.serial = serial;
  p.reading = present_probe::Reading{};
  p.reading.acquired = presented;
  p.reading.acquire_result = swapchain.last_acquire_result();
  p.reading.image_index = image_index;
  const bool twin = p.twin_drawn && presented;   // RecordPresent drew the twin and recorded its pixel's copy (RecordProbeTwin)
  p.twin_drawn = false;
  p.reading.pass.read = twin;
  if (!EnsureProbeBuffer()) {   // nothing to read into: answered at once, no pixel read
    p.reading.pass.read = false;
    p.ready = true;
    return;
  }
  std::memset(probe_memory.mapped, 0, 16);   // (no frame in flight uses it: the last check's frame was waited before its reading was handed out; this frame's copies run after its submit)
  bool copied = twin;
  if (present.source.image != kNoImage && present.source.image < images.high_water()) {
    ImageEntry& f = images[present.source.image];
    if (f.live && f.desc.samples == 1 && f.desc.kind == ImageKind::Image2D && (f.desc.format == Format::RGBA8 || f.desc.format == Format::BGRA8) && f.width && f.height && !f.states.empty()) {
      const uint32_t dw = f.desc.width ? f.desc.width : f.width, dh = f.desc.height ? f.desc.height : f.height;   // the box point is in the desc's pixels; a scaled F is bigger
      const uint32_t bx = std::min(f.width - 1, uint32_t(uint64_t(p.box_x) * f.width / dw)), by = std::min(f.height - 1, uint32_t(uint64_t(p.box_y) * f.height / dh));
      const VkImageLayout before = f.states[0].layout;
      Transition(f, 0, 1, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_READ_BIT, false);
      FlushBarriers(cmd);
      VkBufferImageCopy regions[2]{};
      for (VkBufferImageCopy& r : regions) r.imageSubresource = {f.aspect, 0, 0, 1}, r.imageExtent = {1, 1, 1};
      regions[0].bufferOffset = 0, regions[0].imageOffset = {int32_t(f.width / 2), int32_t(f.height / 2), 0};
      regions[1].bufferOffset = 4, regions[1].imageOffset = {int32_t(bx), int32_t(by), 0};
      vkCmdCopyImageToBuffer(cmd, f.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, probe_buffer, 2, regions);
      CountCopy();
      if (before == VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL) {   // back as the present left it (the next frame's first use transitions from there)
        Transition(f, 0, 1, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_VERTEX_SHADER_BIT, VK_ACCESS_SHADER_READ_BIT, false);
        FlushBarriers(cmd);
      }
      p.reading.f_centre.read = p.reading.f_box.read = true;
      p.f_bgra = f.desc.format == Format::BGRA8;
      copied = true;
    }
  }
  if (!copied) {   // nothing recorded: answered now (the reading says what could not be read)
    p.ready = true;
    return;
  }
  VkMemoryBarrier to_host{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
  to_host.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
  to_host.dstAccessMask = VK_ACCESS_HOST_READ_BIT;
  vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_HOST_BIT, 0, 1, &to_host, 0, nullptr, 0, nullptr);
  CountBarrier(0);
}

// Render, right after the wait for the check frame's slot fence. `lost`: the device is lost, the copies never ran: no pixel is read.
void Renderer::Impl::CollectProbe(bool lost) {
  Probe& p = probe;
  present_probe::Reading& r = p.reading;
  if (lost || !probe_memory.mapped) {
    r.f_centre.read = r.f_box.read = r.pass.read = false;
  } else {
    const uint8_t* m = probe_memory.mapped;
    const auto take = [m](present_probe::Pixel& out, size_t at, bool bgra) {
      if (!out.read) return;
      out.r = m[at + (bgra ? 2 : 0)], out.g = m[at + 1], out.b = m[at + (bgra ? 0 : 2)], out.a = m[at + 3];
    };
    take(r.f_centre, 0, p.f_bgra);
    take(r.f_box, 4, p.f_bgra);
    take(r.pass, 8, p.pass_bgra);
  }
  ReleaseProbeTwin();   // its frame is finished (this slot's fence was just waited; a lost device was waited idle)
  p.ready = true;
}

bool Renderer::ArmPresentProbe(uint32_t box_x, uint32_t box_y) {
  Impl::Probe& p = impl_->probe;
  if (p.armed || p.recorded) return false;
  p.armed = true, p.box_x = box_x, p.box_y = box_y;
  return true;
}

bool Renderer::TakePresentProbe(present_probe::Reading& out) {
  Impl::Probe& p = impl_->probe;
  if (!p.recorded || !p.ready) return false;
  out = p.reading;
  p.recorded = p.ready = false;
  return true;
}

present_probe::DeviceFacts Renderer::ProbeFacts() const {
  present_probe::DeviceFacts d;
  const VkPhysicalDeviceProperties& props = impl_->device.properties();
  d.name = props.deviceName;
  d.driver = props.driverVersion, d.vendor = props.vendorID, d.api = props.apiVersion;
  d.dyn_mask = impl_->device.caps().dyn_mask;
  d.present_noclear = impl_->options.present_noclear;
  return d;
}

void Renderer::SetPresentNoClear(bool noclear) { impl_->options.present_noclear = noclear; }
