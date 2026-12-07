// S115 V2WRITER: see viewer_assets.h.
#include "viewer_assets.h"

#include "scene_writer.h"   // AssetKey

namespace view {

uint64_t HeldModels::Hold(const std::string& key, const assets::Model& m) {
  if (key.empty()) return 0;
  auto copy = std::make_shared<const assets::Model>(m);   // (copied outside the lock: an arena is large)
  std::lock_guard<std::mutex> lk(mu_);
  if (!ever_.insert(key).second) ++epoch_;
  const uint64_t h = next_++;
  by_handle_[h] = Entry{key, std::move(copy)};
  return h;
}

void HeldModels::Release(uint64_t handle) {
  std::shared_ptr<const assets::Model> drop;   // (freed outside the lock)
  std::lock_guard<std::mutex> lk(mu_);
  const auto it = by_handle_.find(handle);
  if (it == by_handle_.end()) return;
  drop = std::move(it->second.model);
  by_handle_.erase(it);
}

std::shared_ptr<const assets::Model> HeldModels::Find(const std::string& key) const {
  std::lock_guard<std::mutex> lk(mu_);
  for (auto it = by_handle_.rbegin(); it != by_handle_.rend(); ++it)
    if (it->second.key == key) return it->second.model;
  return nullptr;
}

uint64_t HeldModels::Epoch() const {
  std::lock_guard<std::mutex> lk(mu_);
  return epoch_;
}

bool ViewerAssets::Load(const std::string& pac, const std::string& entry, uint32_t variant, assets::Model& out, std::string& error) {
  const std::shared_ptr<const assets::Model> m = held_.Find(AssetKey(pac, entry, variant));
  if (!m) { error = "the viewer holds no model for pac \"" + pac + "\" entry \"" + entry + "\" variant " + std::to_string(variant); return false; }
  out = *m;
  return true;
}

}  // namespace view
