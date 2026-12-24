#pragma once
// The art snapshots' bookkeeping (GLOSSARY "Art snapshot"), without LVGL so the host tests check it: which image a
// picture at a size uses, how many pictures on screen show each, and which images to free. ui_kit/art.cpp owns the
// images (LVGL draw buffers) and frees what these calls return.
//
// One image per picture and size, shared by every picture on screen that shows it. A new day (forget_day) frees the
// images no picture shows and marks the others, which go when their last picture is deleted; today's images stay
// while unused, so a screen built again the same day reuses its image. Past max_images, the unused ones go first.
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace ui_kit::art {

class SnapshotCache {
 public:
  using Image = const void*;  // the caller's image (an lv_draw_buf_t*): only compared and handed back

  explicit SnapshotCache(size_t max_images) : max_images_(max_images) {}

  // The image of key at size_px, counted as shown once more; nullptr when there is none yet.
  Image use(const std::string& key, int32_t size_px);
  // Room for a new image: the images to free before making it (unused ones, when the cache is full).
  std::vector<Image> make_room();
  // A new image of key at size_px, shown once.
  void add(const std::string& key, int32_t size_px, Image image);
  // A picture showing image was deleted: the images to free now (unused and not today's).
  std::vector<Image> release(Image image);
  // The day changed: the images to free now (unused).
  std::vector<Image> forget_day();

  size_t get_count() const { return entries_.size(); }
  int32_t get_users(Image image) const;

 private:
  struct Entry {
    std::string key;
    int32_t size_px = 0;
    Image image = nullptr;
    int32_t users = 0;  // pictures on screen showing it
    uint32_t day = 0;   // the day it was made or last used
  };
  std::vector<Image> take_unused(bool is_any_day);

  size_t max_images_;
  uint32_t day_ = 0;
  std::vector<Entry> entries_;
};

}  // namespace ui_kit::art
