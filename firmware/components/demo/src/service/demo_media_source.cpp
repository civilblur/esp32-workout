// DemoMediaSource: see demo/demo_media_source.h.
#include "demo/demo_media_source.h"

#include <algorithm>
#include <array>
#include <functional>
#include <utility>

namespace demo {
namespace {

struct Song {
  const char* title;
  const char* artist;
  int32_t duration_s;
};
constexpr std::array<Song, 3> kSongs{
    {{"Midnight City", "M83", 243}, {"Reunion", "M83", 235}, {"Wait", "M83", 343}}};
constexpr uint32_t kTickMs = 1000;

}  // namespace

DemoMediaSource::DemoMediaSource(shared::Scheduler& scheduler) : scheduler_(scheduler) { post_tick(); }

media::MediaState DemoMediaSource::get_state() const {
  const Song& song = kSongs[song_];
  return {.is_available = true,
          .title = title_.empty() ? song.title : title_,
          .artist = title_.empty() ? song.artist : artist_,
          .is_playing = is_playing_,
          .position_s = position_s_,
          .duration_s = song.duration_s,
          .volume_pct = volume_pct_,
          .can_previous = true,
          .can_set_volume = true};
}

void DemoMediaSource::play_pause() {
  is_playing_ = !is_playing_;
  tell();
}

void DemoMediaSource::next() {
  skip(1);
  tell();
}

void DemoMediaSource::previous() {
  skip(kSongs.size() - 1);
  tell();
}

void DemoMediaSource::set_volume(int32_t pct) {
  volume_pct_ = std::clamp<int32_t>(pct, 0, 100);
  tell();
}

void DemoMediaSource::set_song_words(std::string title, std::string artist) {
  title_ = std::move(title);
  artist_ = std::move(artist);
  tell();
}

void DemoMediaSource::skip(size_t songs) {
  title_.clear();
  artist_.clear();
  song_ = (song_ + songs) % kSongs.size();
  position_s_ = 0;
}

void DemoMediaSource::tick() {
  if (!is_playing_) return;
  if (++position_s_ >= kSongs[song_].duration_s) skip(1);
  tell();
}

void DemoMediaSource::post_tick() {
  scheduler_.post_delayed_job(kTickMs, [this, alive = std::weak_ptr<bool>(alive_)] {
    if (alive.expired()) return;
    post_tick();  // first: what hears the tick may free this
    tick();
  });
}

void DemoMediaSource::tell() {
  const std::function<void()> changed = on_changed;
  if (changed) changed();
}

}  // namespace demo
