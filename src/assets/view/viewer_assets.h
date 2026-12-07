// S115 V2WRITER (docs\research\s115\VIEWRDR.md section 5): the own backend's rf::AssetSource. The record the viewer writes (scene_writer.h) names
// its assets by pac + entry + variant; the drawer (LiveSceneDraw) loads them through this source on its loader thread. It answers with a copy of the
// model the viewer handed to its backend (view::Renderer::AddModel -> OnModelAdded), never a second load from the files: the picture is of the model
// the viewer holds, as its loader seam made it (mods, imported superstars, DLC, the stage key, the crowd pose, a created arena), and the loader thread
// never touches the seam (asset_load.h is not shared between threads).
#pragma once
#include <cstdint>
#include <map>
#include <memory>
#include <mutex>
#include <set>
#include <string>

#include "../asset_model.h"
#include "../../renderer_scene/record_frame.h"

namespace view {

// The models the viewer holds, by asset key (scene_writer.h AssetKey). Any thread.
class HeldModels {
 public:
  // Keeps a copy of `m` under `key`; returns its handle (0 = `key` empty: nothing kept). The newest hold of a key answers Find.
  uint64_t Hold(const std::string& key, const assets::Model& m);
  void Release(uint64_t handle);   // the viewer dropped that model (Clear / RemoveModel)
  std::shared_ptr<const assets::Model> Find(const std::string& key) const;
  // Moves when a key that was held before is held again (a reload under the same name: the drawer's cache still has the old model).
  uint64_t Epoch() const;
 private:
  struct Entry { std::string key; std::shared_ptr<const assets::Model> model; };
  mutable std::mutex mu_;
  std::map<uint64_t, Entry> by_handle_;
  std::set<std::string> ever_;
  uint64_t next_ = 1, epoch_ = 0;
};

// One hold, released when it goes: the backend keeps it in the model's GpuModelData, so view::Renderer::Clear / RemoveModel release it.
class HeldRef {
 public:
  HeldRef() = default;
  HeldRef(HeldModels* held, uint64_t handle) : held_(held), handle_(handle) {}
  HeldRef(const HeldRef&) = delete;
  HeldRef& operator=(const HeldRef&) = delete;
  HeldRef(HeldRef&& o) noexcept : held_(o.held_), handle_(o.handle_) { o.held_ = nullptr, o.handle_ = 0; }
  HeldRef& operator=(HeldRef&& o) noexcept {
    if (this != &o) Reset(), held_ = o.held_, handle_ = o.handle_, o.held_ = nullptr, o.handle_ = 0;
    return *this;
  }
  ~HeldRef() { Reset(); }
  void Reset() {
    if (held_ && handle_) held_->Release(handle_);
    held_ = nullptr, handle_ = 0;
  }
 private:
  HeldModels* held_ = nullptr;
  uint64_t handle_ = 0;
};

class ViewerAssets : public rdr_scene::rf::AssetSource {
 public:
  explicit ViewerAssets(const HeldModels& held) : held_(held) {}
  bool Load(const std::string& pac, const std::string& entry, uint32_t variant, assets::Model& out, std::string& error) override;
 private:
  const HeldModels& held_;
};

}  // namespace view
