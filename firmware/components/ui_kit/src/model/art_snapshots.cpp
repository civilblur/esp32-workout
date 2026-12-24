#include "ui_kit/art_snapshots.h"

#include <algorithm>
#include <utility>

namespace ui_kit::art {

SnapshotCache::Image SnapshotCache::use(const std::string& key, int32_t size_px) {
  for (Entry& entry : entries_) {
    if (entry.key != key || entry.size_px != size_px) continue;
    ++entry.users;
    entry.day = day_;
    return entry.image;
  }
  return nullptr;
}

std::vector<SnapshotCache::Image> SnapshotCache::make_room() {
  if (entries_.size() < max_images_) return {};
  return take_unused(true);
}

void SnapshotCache::add(const std::string& key, int32_t size_px, Image image) {
  entries_.push_back({key, size_px, image, 1, day_});
}

std::vector<SnapshotCache::Image> SnapshotCache::release(Image image) {
  for (Entry& entry : entries_) {
    if (entry.image != image) continue;
    if (entry.users > 0) --entry.users;
    break;
  }
  return take_unused(false);
}

std::vector<SnapshotCache::Image> SnapshotCache::forget_day() {
  ++day_;
  return take_unused(false);
}

int32_t SnapshotCache::get_users(Image image) const {
  for (const Entry& entry : entries_) {
    if (entry.image == image) return entry.users;
  }
  return 0;
}

// The images no picture shows that are not today's (any day's with is_any_day), out of the cache.
std::vector<SnapshotCache::Image> SnapshotCache::take_unused(bool is_any_day) {
  std::vector<Image> freed;
  std::erase_if(entries_, [&](const Entry& entry) {
    if (entry.users > 0 || (!is_any_day && entry.day == day_)) return false;
    freed.push_back(entry.image);
    return true;
  });
  return freed;
}

}  // namespace ui_kit::art
