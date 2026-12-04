// S112 CLOTHPUSH (docs\research\s112\CLOTHPUSH.md): the frame's ONE pose of a cloth chunk drawn from the game's own vertices (cloth_rows.h PickClothChunk: ClothDraw::Rows), owned by the
// front end. NOT a translation unit of its own: front_end.cpp #includes this file once, inside namespace rdr_scene, after front_end_flashes.h, because it reaches FrontEnd::ModelData (private
// to front_end.cpp; the same reason as front_end_flashes.h). Do not list it in CMakeLists.txt, do not include it elsewhere.
//
// Who asks: the caster passes in Stage::Maps (live_maps.h LiveMapsHook::CasterClothCast, through StageCtx::cloth: RecordShadow, RecordRim, RecordPlane) and the colour pass (FrontEnd::Record's
// pose loop). Stage::Maps runs before the colour pass, so in a game frame the first caster pass makes the push and every later pass (the other casters, the colour pass and its twin pass) gets the
// same range. The pose is made from the chunk's FULL vertex (ModelData::Mesh::cpu: uv, tangent, weights; the casters keep positions only) and pushed under the posed budget (PosedPush), so the
// frame's one copy is counted where every posed byte is. Over the budget (or with the ring off) it goes into the chunk's own buffer (ModelData::cloth_bufs, the buffer the palette pose of the same
// chunk uses) and every pass of the frame reads that buffer: an UpdateBuffer made while the frame is recorded is applied before the frame's commands (renderer render.inc: ApplyUploads, then
// Compile), so the map passes read this frame's pose exactly as the colour pass does.

// The chunk `chunk_no` of the mesh (src_key, part = src_record) of model `asset`, drawn by frame object `obj_no` (stage_hook.h ClothPoses). false = no such cloth chunk in the model, or it is not
// drawn from the rows this frame: the caller draws its palette pose.
bool FrontEnd::ClothPosed(rdr::FrameBuilder& fb, const SceneFrame& frame, uint32_t obj_no, uint32_t asset, int src_key, uint32_t part, uint32_t chunk_no, rdr::BufferRange& out) {
  if (size_t(asset) >= models_.size() || !models_[size_t(asset)]->live) return false;
  ModelData& m = *models_[size_t(asset)];
  for (size_t i = 0; i < m.meshes.size(); ++i) {
    const ModelData::Mesh& me = m.meshes[i];
    if (me.cloth && me.src_key == src_key && uint32_t(me.src_record) == part && me.chunk_no == chunk_no) return ClothPosedRange(fb, frame, obj_no, m, uint32_t(i), out);
  }
  return false;
}

// Mesh `mesh` of `m` (a cloth chunk) drawn by frame object `obj_no`: the Record's pose of it, made and pushed at the first ask. false = its pick is not Rows (Skinned / OldPose / NoRows, or not a
// cloth chunk of a cloth piece) or the row is unusable: every pass then draws the palette pose (the colour pass on the CPU, the casters on the GPU from their own buffers).
bool FrontEnd::ClothPosedRange(rdr::FrameBuilder& fb, const SceneFrame& frame, uint32_t obj_no, ModelData& m, uint32_t mesh, rdr::BufferRange& out) {
  if (cloth_posed_epoch_ != fb.Epoch()) cloth_posed_.clear(), cloth_posed_epoch_ = fb.Epoch();   // a ring offset is valid inside its own frame only (Record also clears at its start)
  const ModelData::Mesh& me = m.meshes[mesh];
  const auto key = std::make_tuple(obj_no, me.src_key, uint32_t(me.src_record), me.chunk_no);   // not the first file vertex: two chunks of one mesh can share it
  if (g_cloth_plant.load(std::memory_order_relaxed) != 5) {   // (plant 5, TEST ONLY: every ask poses and pushes again)
    const auto found = cloth_posed_.find(key);
    if (found != cloth_posed_.end()) {
      out = found->second;
      return true;
    }
  }
  const ClothChunkPick pick = PickClothChunk(frame.cloth_rows, obj_no, me.cloth, me.src_key, uint32_t(me.src_record), me.cpu_src, m.materials[size_t(me.material)].shader);   // the one rule (cloth_rows.h)
  if (!pick.row) return false;
  std::vector<assets::Vertex> posed = me.cpu;
  if (!PoseClothFromRows(pick.row, frame.cloth_verts, me.cpu_src, posed)) return false;   // the game's file-space vertices as they are (S112 TASSELS3)
  const uint32_t bytes = uint32_t(posed.size() * sizeof(assets::Vertex));
  uint32_t off = 0;
  if (g_posed_ring.load(std::memory_order_relaxed) && PosedPush(fb, posed.data(), bytes, off)) {
    out = {rdr::kFrameGeometry, off};
  } else {
    rdr::BufferId& buf = m.cloth_bufs[(uint64_t(obj_no) << 32) | mesh];   // the chunk's own buffer, keyed as the palette pose keys it (FrontEnd::Record)
    if (buf == rdr::kNoBuffer) buf = renderer_.CreateBuffer(bytes, posed.data());
    else renderer_.UpdateBuffer(buf, 0, posed.data(), bytes, rdr::kBufCloth);
    out = {buf, 0};
  }
  cloth_posed_[key] = out;
  return true;
}
