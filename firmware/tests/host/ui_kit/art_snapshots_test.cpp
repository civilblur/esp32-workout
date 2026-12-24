#include "ui_kit/art_snapshots.h"

#include <set>
#include <string>
#include <vector>

#include "doctest/doctest.h"

using ui_kit::art::SnapshotCache;

namespace {

// Fake images: distinct addresses, made and freed as art.cpp would, so a leak or a double free shows.
struct Images {
  std::vector<int> storage = std::vector<int>(64);
  size_t next = 0;
  std::set<SnapshotCache::Image> live;

  SnapshotCache::Image make() {
    const SnapshotCache::Image image = &storage.at(next++);
    live.insert(image);
    return image;
  }
  void free(const std::vector<SnapshotCache::Image>& images) {
    for (const SnapshotCache::Image image : images) CHECK(live.erase(image) == 1);  // freed once, and only made ones
  }
};

// make_art's path: reuse the image, else make room and add a new one.
SnapshotCache::Image show(SnapshotCache& cache, Images& images, const std::string& key, int32_t size_px) {
  if (const SnapshotCache::Image image = cache.use(key, size_px)) return image;
  images.free(cache.make_room());
  const SnapshotCache::Image image = images.make();
  cache.add(key, size_px, image);
  return image;
}

}  // namespace

TEST_CASE("the same picture at the same size is one image, shared and counted") {
  SnapshotCache cache(6);
  Images images;
  const auto first = show(cache, images, "lucia_crown", 120);
  const auto second = show(cache, images, "lucia_crown", 120);  // the screen built again, another tab
  CHECK(first == second);
  CHECK(cache.get_count() == 1);
  CHECK(cache.get_users(first) == 2);
  CHECK(show(cache, images, "lucia_crown", 202) != first);  // another size: its own image
  CHECK(cache.get_count() == 2);
}

TEST_CASE("an unused image of today stays for the next screen; a new day frees it") {
  SnapshotCache cache(6);
  Images images;
  const auto image = show(cache, images, "cake", 120);
  images.free(cache.release(image));  // the screen deleted
  CHECK(cache.get_count() == 1);      // kept: today's
  CHECK(show(cache, images, "cake", 120) == image);
  images.free(cache.release(image));
  images.free(cache.forget_day());
  CHECK(cache.get_count() == 0);
  CHECK(images.live.empty());
}

TEST_CASE("an image still shown on a new day goes when its last picture is deleted") {
  SnapshotCache cache(6);
  Images images;
  const auto image = show(cache, images, "christmas_tree", 120);
  show(cache, images, "christmas_tree", 120);
  images.free(cache.forget_day());
  CHECK(cache.get_count() == 1);  // still on screen
  images.free(cache.release(image));
  CHECK(cache.get_count() == 1);  // one picture left
  images.free(cache.release(image));
  CHECK(cache.get_count() == 0);
  CHECK(images.live.empty());
}

TEST_CASE("a day shared by two dates reuses its image when shown again that day (the Easter days)") {
  SnapshotCache cache(6);
  Images images;
  const auto image = show(cache, images, "easter", 120);
  images.free(cache.forget_day());  // still shown across midnight
  CHECK(show(cache, images, "easter", 120) == image);  // the new day's screen: the same picture
  images.free(cache.release(image));                   // the old screen deleted
  CHECK(cache.get_count() == 1);                       // today's, shown
  CHECK(cache.get_users(image) == 1);
}

TEST_CASE("no leak over many day changes: one image a day, all freed") {
  SnapshotCache cache(6);
  Images images;
  const std::vector<std::string> days{"cake", "lucia_crown", "christmas_tree", "fireworks", "easter",
                                      "hearts", "semla", "pumpkin", "bonfire", "maypole"};
  for (int32_t round = 0; round < 3; ++round) {
    for (const std::string& day : days) {
      // A day: the screen built three times (refreshes, tab changes), each time the old one deleted after the new.
      SnapshotCache::Image shown = show(cache, images, day, 120);
      for (int32_t build = 0; build < 2; ++build) {
        const SnapshotCache::Image next = show(cache, images, day, 120);
        images.free(cache.release(shown));
        shown = next;
      }
      CHECK(cache.get_count() <= 2);  // today's, and yesterday's while its screen is still up
      images.free(cache.forget_day());
      images.free(cache.release(shown));  // the old day's screen deleted after the change
      CHECK(images.live.size() == cache.get_count());
    }
  }
  images.free(cache.forget_day());
  CHECK(cache.get_count() == 0);
  CHECK(images.live.empty());
}

TEST_CASE("past the limit the unused images go first, never one on screen") {
  SnapshotCache cache(2);
  Images images;
  const auto shown = show(cache, images, "cake", 120);
  const auto unused = show(cache, images, "cake", 202);
  images.free(cache.release(unused));
  show(cache, images, "cake", 66);  // full: the unused one goes, the shown one stays
  CHECK(images.live.count(unused) == 0);
  CHECK(images.live.count(shown) == 1);
  CHECK(cache.get_users(shown) == 1);
}
