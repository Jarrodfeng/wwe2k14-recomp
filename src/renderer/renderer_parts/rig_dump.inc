
// ---- S115 RIGTOOLS: the offline rigs' step dump and who box (rig_dump.h; docs\research\s115\RIGTOOLS.md) -------------------------------------------------
// Off unless a rig sets rigdump::g_steps / rigdump::g_who_on (tools\scene\host_rig.cpp), and compiled out of every build but RDR_DEV (rigdump::kOn: the callers in
// render.inc / record_pass.inc test it first). Nothing here changes what a render draws when they are off.

void Renderer::Impl::RigWhoBegin(FrameSlot& slot) {   // the frame's who pool (made once per slot, reset here; outside any render pass)
  if (!rigdump::WhoOn()) return;
  if (!slot.who) {
    VkQueryPoolCreateInfo qi{VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO};
    qi.queryType = VK_QUERY_TYPE_OCCLUSION, qi.queryCount = rigdump::kWhoCap;
    if (vkCreateQueryPool(device.device(), &qi, nullptr, &slot.who) != VK_SUCCESS) slot.who = VK_NULL_HANDLE;
  }
  slot.who_meta.clear(), slot.who_count = 0, slot.who_overflow = 0, slot.who_serial = serial;
  if (!slot.who) return;
  vkCmdResetQueryPool(slot.cmd, slot.who, 0, rigdump::kWhoCap);
  rig_who_slot = int(&slot - slots.data());
}

// The box in this pass's pixels; `mapped` = the pass has the output's shape (aspect within 1 %), so the box means the same picture area in it.
void Renderer::Impl::RigWhoRect(const PassPlan& pass, VkRect2D& rect, bool& mapped) const {
  const rigdump::WhoBox b = rigdump::g_who_box;
  const float aspect = float(pass.width) / float(std::max<uint32_t>(1u, pass.height));
  mapped = b.aspect > 0.f && std::fabs(aspect - b.aspect) <= 0.01f * b.aspect;
  const int64_t x0 = std::clamp<int64_t>(int64_t(std::floor(b.x0 * float(pass.width))), 0, int64_t(pass.width));
  const int64_t y0 = std::clamp<int64_t>(int64_t(std::floor(b.y0 * float(pass.height))), 0, int64_t(pass.height));
  const int64_t x1 = std::clamp<int64_t>(int64_t(std::ceil(b.x1 * float(pass.width))), x0, int64_t(pass.width));
  const int64_t y1 = std::clamp<int64_t>(int64_t(std::ceil(b.y1 * float(pass.height))), y0, int64_t(pass.height));
  rect.offset = {int32_t(x0), int32_t(y0)};
  rect.extent = {uint32_t(x1 - x0), uint32_t(y1 - y0)};
}

// The draw's own scissor (as the dynamic block sets it; `tiny` = the draw-mod's 1x1 scissor that RecordPass set for this draw) cut to the box. An empty cut is a 0 x 0
// scissor (the draw writes nothing; its query reads 0).
void Renderer::Impl::RigWhoScissor(VkCommandBuffer cmd, const DynamicState& dyn, float factor_x, float factor_y, const VkRect2D& box, bool tiny) const {
  int64_t sx0 = std::max(0, int32_t(float(dyn.scissor.x) * factor_x)), sy0 = std::max(0, int32_t(float(dyn.scissor.y) * factor_y));
  int64_t sx1 = sx0 + int64_t(std::ceil(float(dyn.scissor.width) * factor_x)), sy1 = sy0 + int64_t(std::ceil(float(dyn.scissor.height) * factor_y));
  if (tiny) sx0 = 0, sy0 = 0, sx1 = 1, sy1 = 1;   // (S115 RIGTOOLS review: the cut keeps the draw-mod's 1x1, never widens it to the box)
  const int64_t x0 = std::max<int64_t>(sx0, box.offset.x), y0 = std::max<int64_t>(sy0, box.offset.y);
  const int64_t x1 = std::max<int64_t>(x0, std::min<int64_t>(sx1, int64_t(box.offset.x) + int64_t(box.extent.width)));
  const int64_t y1 = std::max<int64_t>(y0, std::min<int64_t>(sy1, int64_t(box.offset.y) + int64_t(box.extent.height)));
  VkRect2D r{};
  r.offset = {int32_t(x0), int32_t(y0)};
  r.extent = {uint32_t(x1 - x0), uint32_t(y1 - y0)};
  vkCmdSetScissor(cmd, 0, 1, &r);
}

// Begins the draw's query (the caller ends it after the draw) and keeps what the row needs: the frame is gone when RigWhoRows reads the results.
void Renderer::Impl::RigWhoBeginDraw(VkCommandBuffer cmd, const Frame& frame, const DrawOp& draw, FrameSlot& slot, uint32_t pass_index, uint32_t op_index, uint32_t draw_index,
                                     ImageId target, uint32_t pass_w, uint32_t pass_h, const VkRect2D& box, bool mapped) {
  rigdump::WhoMeta m;
  m.pass = pass_index, m.op = op_index, m.draw = draw_index, m.target = uint32_t(target), m.pass_w = pass_w, m.pass_h = pass_h;
  m.box_px = mapped ? box.extent.width * box.extent.height : 0u;
  m.mapped = mapped ? 1 : 0;
  m.program = frame.states[draw.state].program;
  uint32_t n = 0;
  for (const TextureSlot& t : frame.texture_sets[draw.textures].slots) {
    if (t.image == kNoImage || n >= 4) continue;
    const ImageEntry& e = images[t.image];
    if (!(e.desc.usage & kUsageTarget) && !e.copy_dest) continue;
    bool seen = false;
    for (uint32_t k = 0; k < n; ++k) seen = seen || m.reads[k] == uint32_t(t.image);
    if (!seen) m.reads[n++] = uint32_t(t.image);
  }
  slot.who_meta.push_back(m);
  vkCmdBeginQuery(cmd, slot.who, slot.who_count++, device.caps().occlusion_precise ? VK_QUERY_CONTROL_PRECISE_BIT : 0);
}

rigdump::WhoResult Renderer::Impl::RigWhoRows() {
  rigdump::WhoResult out;
  if (rig_who_slot < 0 || size_t(rig_who_slot) >= slots.size()) return out;
  FrameSlot& slot = slots[size_t(rig_who_slot)];
  out.serial = slot.who_serial, out.overflow = slot.who_overflow;
  if (!slot.who || !slot.who_count) return out;
  std::vector<uint64_t> px(slot.who_count, 0);
  if (vkGetQueryPoolResults(device.device(), slot.who, 0, slot.who_count, px.size() * sizeof(uint64_t), px.data(), sizeof(uint64_t), VK_QUERY_RESULT_64_BIT | VK_QUERY_RESULT_WAIT_BIT) != VK_SUCCESS) return out;
  out.rows.reserve(slot.who_count);
  for (uint32_t q = 0; q < slot.who_count && q < slot.who_meta.size(); ++q) {
    rigdump::WhoRow r;
    static_cast<rigdump::WhoMeta&>(r) = slot.who_meta[q];
    r.samples = px[q];
    r.program_name = r.program < programs.size() && programs[r.program].name ? programs[r.program].name : "?";
    out.rows.push_back(std::move(r));
  }
  return out;
}

rigdump::WhoResult Renderer::WhoRows() {   // S115 RIGTOOLS: after the GPU is idle (the rig's thread; no Render may run beside it)
  WaitIdle();
  return impl_->RigWhoRows();
}

// One JSON line per Render: the compiled steps, which ran in THIS render (rig_ran, marked by the step loop), what each writes and reads, and the images' facts.
// A pass's sampled entry is [image, draws of the pass that bind it, the first 16 of those draws, the labels of the first 4 (rigdump::Label: the frame the front end recorded last)].
void Renderer::Impl::RigDumpSteps(const Frame& frame, RenderMode mode, uint32_t slot_index) {
  std::FILE* f = rigdump::StepsFile();
  if (!f) return;
  static const char* const kModes[] = {"full", "persistent", "display", "nopasses"};
  const std::vector<std::pair<uint32_t, std::string>> labels = rigdump::LabelsOn() ? rigdump::Labels() : std::vector<std::pair<uint32_t, std::string>>();
  const auto label_of = [&](uint32_t draw) -> std::string {
    const auto it = std::lower_bound(labels.begin(), labels.end(), draw, [](const std::pair<uint32_t, std::string>& p, uint32_t d) { return p.first < d; });
    if (it == labels.end() || it->first != draw) return std::string();
    std::string t = it->second;
    for (char& ch : t) if (ch == '"' || ch == '\\' || uint8_t(ch) < 32) ch = '_';
    return t;
  };
  std::string s;
  char b[512];
  std::snprintf(b, sizeof b, "{\"r\":%llu,\"slot\":%u,\"tick\":%llu,\"mode\":\"%s\",\"halfway\":%d,\"tick_copy\":%lld,\"steps\":[", static_cast<unsigned long long>(serial), slot_index,
                static_cast<unsigned long long>(frame.tick), kModes[std::min<uint32_t>(uint32_t(mode), 3u)], frame.halfway ? 1 : 0, frame.tick_copy == ~0u ? -1ll : (long long)frame.tick_copy);
  s += b;
  std::vector<uint32_t> seen;   // every image named by a step
  const auto note = [&](ImageId id) { if (id != kNoImage && std::find(seen.begin(), seen.end(), uint32_t(id)) == seen.end()) seen.push_back(uint32_t(id)); };
  const auto ids = [](const std::vector<uint32_t>& v) {
    std::string t = "[";
    for (size_t k = 0; k < v.size(); ++k) t += (k ? "," : "") + std::to_string(v[k]);
    return t + "]";
  };
  for (size_t k = 0; k < steps.size(); ++k) {
    const Step& st = steps[k];
    const int ran = k < rig_ran.size() ? int(rig_ran[k]) : 0;
    std::snprintf(b, sizeof b, "%s{\"s\":%zu,\"k\":\"%s\",\"i\":%u,\"p\":%d,\"ran\":%d", k ? "," : "", k,
                  st.kind == StepKind::Pass ? "pass" : st.kind == StepKind::Copy ? "copy" : st.kind == StepKind::Compute ? "compute" : "present", st.index, st.persistent ? 1 : 0, ran);
    s += b;
    if (st.kind == StepKind::Pass) {
      const PassPlan& plan = passes[st.index];
      std::vector<uint32_t> w, load;
      for (uint32_t c = 0; plan.targets && c < plan.targets->color_count; ++c) {
        w.push_back(uint32_t(plan.targets->color[c].image)), note(plan.targets->color[c].image);
        if (plan.load[c] == VK_ATTACHMENT_LOAD_OP_LOAD) load.push_back(uint32_t(plan.targets->color[c].image));
      }
      const ImageId depth = plan.targets ? plan.targets->depth.image : kNoImage;
      if (depth != kNoImage) {
        w.push_back(uint32_t(depth)), note(depth);
        if (plan.load[kMaxColorTargets] == VK_ATTACHMENT_LOAD_OP_LOAD) load.push_back(uint32_t(depth));
      }
      std::snprintf(b, sizeof b, ",\"w\":%s,\"load\":%s,\"pw\":%u,\"ph\":%u,\"ops\":[%u,%u],\"r\":[", ids(w).c_str(), ids(load).c_str(), plan.width, plan.height, plan.first_op, plan.end_op);
      s += b;
      for (uint32_t q = 0; q < plan.sampled_count; ++q) {
        const ImageId img = sampled[plan.first_sampled + q].image;
        note(img);
        std::vector<uint32_t> readers;
        uint32_t count = 0;
        for (uint32_t i = plan.first_op; i < plan.end_op; ++i) {
          if (frame.ops[i].kind != OpKind::Draw) continue;
          const DrawOp& d = frame.draws[frame.ops[i].index];
          bool binds = false;
          for (const TextureSlot& t : frame.texture_sets[d.textures].slots) binds = binds || t.image == img;
          if (!binds) continue;
          ++count;
          if (readers.size() < 16) readers.push_back(frame.ops[i].index);
        }
        std::string rl = "[";
        for (size_t z = 0; z < readers.size() && z < 4; ++z) rl += std::string(z ? "," : "") + "\"" + label_of(readers[z]) + "\"";
        rl += "]";
        s += std::string(q ? "," : "") + "[" + std::to_string(uint32_t(img)) + "," + std::to_string(count) + "," + ids(readers) + "," + rl + "]";
      }
      s += "]";
    } else if (st.kind == StepKind::Copy) {
      const CopyOp& c = frame.copies[st.index];
      note(c.source.image), note(c.dest.image);
      std::snprintf(b, sizeof b, ",\"r\":[[%u,1,[],[]]],\"w\":[%u],\"load\":[],\"src_rect\":[%d,%d,%u,%u],\"dst_rect\":[%d,%d,%u,%u],\"tick_copy\":%d", unsigned(c.source.image), unsigned(c.dest.image),
                    int(c.source_rect.x), int(c.source_rect.y), c.source_rect.width, c.source_rect.height, int(c.dest_rect.x), int(c.dest_rect.y), c.dest_rect.width, c.dest_rect.height, st.index == frame.tick_copy ? 1 : 0);
      s += b;
    } else if (st.kind == StepKind::Compute) {
      const ComputeOp& c = frame.computes[st.index];
      std::vector<uint32_t> w;
      std::string r = "[";
      for (uint32_t q = 0; q < c.image_count; ++q) {
        note(c.images[q].image);
        if (c.images[q].write) w.push_back(uint32_t(c.images[q].image));
        if (c.images[q].write != 2) r += std::string(r.size() > 1 ? "," : "") + "[" + std::to_string(uint32_t(c.images[q].image)) + ",1,[],[]]";
      }
      s += ",\"r\":" + r + "],\"w\":" + ids(w) + ",\"load\":[]";
    } else {
      const PresentOp& p = frame.presents[st.index];
      note(p.source.image);
      std::snprintf(b, sizeof b, ",\"r\":[[%u,1,[],[]]],\"w\":[],\"load\":[]", unsigned(p.source.image));
      s += b;
    }
    s += "}";
  }
  s += "],\"images\":[";
  bool first_image = true;
  for (const uint32_t id : seen) {
    if (id >= images.high_water()) continue;
    ImageEntry& e = images[ImageId(id)];
    std::string name = rigdump::ImageName(id);
    for (char& ch : name) if (ch == '"' || ch == '\\' || uint8_t(ch) < 32) ch = '_';
    std::snprintf(b, sizeof b, "%s[%u,%u,%u,%u,%u,%u,%u,%u,%d,%d,\"%s\"]", first_image ? "" : ",", id, e.width, e.height, unsigned(e.desc.width), unsigned(e.desc.height), unsigned(e.desc.format), unsigned(e.desc.usage),
                  unsigned(std::atomic_ref<uint8_t>(e.gpu_class).load(std::memory_order_relaxed)), e.carries_state ? 1 : 0, e.live ? 1 : 0, name.c_str());
    s += b;
    first_image = false;
  }
  s += "]}\n";
  std::fputs(s.c_str(), f);
  std::fflush(f);
}
