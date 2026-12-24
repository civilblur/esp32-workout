#pragma once
// A walk's steps, built the way a finger takes them (tools/sim.sh walk <name>): the shots go to
// build/sim-walks/<walk>/<NN>-<what>.png (tools/sim.sh walk runs from the repo root).
#include <array>
#include <functional>
#include <string>
#include <utility>
#include <vector>

#include "copy/copy.h"
#include "sim_finger.h"

namespace sim {

class WalkSteps {
 public:
  WalkSteps(std::string walk, copy::Language language)
      : dir_("build/sim-walks/" + std::move(walk) + "/"), language_(language) {}
  std::string word(copy::CopyId id) const { return std::string(copy::get_copy(id, language_)); }
  // A stop's row title in the stop search (GLOSSARY "Stop"): "Skarpnäck · Tunnelbana".
  // A stop's row title: "Slussen · T-bana" (the subway's short word, as the chips).
  std::string stop(const std::string& name, copy::CopyId mode) const {
    return name + " · " + word(mode == copy::CopyId::vehicle_subway ? copy::CopyId::vehicle_subway_short : mode);
  }
  WalkSteps& tap(std::string text, std::string shot = {}, uint32_t wait_ms = 400) {
    steps_.push_back({.tap_text = std::move(text), .wait_ms = wait_ms, .shot = to_shot(shot)});
    return *this;
  }
  // The keyboard's key with that text, never a label (the return key "Anslut" beside the page's "Anslut" button).
  WalkSteps& tap_key(std::string key, std::string shot = {}, uint32_t wait_ms = 400) {
    steps_.push_back({.tap_key = std::move(key), .wait_ms = wait_ms, .shot = to_shot(shot)});
    return *this;
  }
  // The step before must have logged this line (sim_log).
  WalkSteps& logged(std::string line) {
    steps_.back().expect_log = std::move(line);
    return *this;
  }
  // The text must not show (a key: the keyboard is hidden).
  WalkSteps& expect_no(std::string text) {
    steps_.push_back({.wait_ms = 0, .expect_no_text = std::move(text)});
    return *this;
  }
  WalkSteps& type(std::string text, std::string shot = {}, uint32_t wait_ms = 400) {
    steps_.push_back({.type_text = std::move(text), .wait_ms = wait_ms, .shot = to_shot(shot)});
    return *this;
  }
  // A finger dragging a list up (the list scrolls down): the settings list has more rows than the screen.
  WalkSteps& scroll_down(std::string shot = {}) {
    steps_.push_back({.drag = std::array<int32_t, 4>{240, 380, 240, 100}, .wait_ms = 600, .shot = to_shot(shot)});
    return *this;
  }
  // A finger pressing on text and dragging by (dx, dy) before it lifts (a drag never taps: tap_guard.h).
  WalkSteps& drag_from(std::string text, int32_t dx, int32_t dy, std::string shot = {}) {
    steps_.push_back({.drag = std::array<int32_t, 4>{0, 0, dx, dy}, .drag_text = std::move(text), .wait_ms = 600,
                      .shot = to_shot(shot)});
    return *this;
  }
  // The same, then back to where it began before it lifts: a drag that ends where it started still never taps.
  WalkSteps& drag_away_and_back(std::string text, int32_t dx, int32_t dy, std::string shot = {}) {
    steps_.push_back({.drag = std::array<int32_t, 4>{0, 0, dx, dy}, .drag_text = std::move(text),
                      .is_round_trip = true, .wait_ms = 600, .shot = to_shot(shot)});
    return *this;
  }
  // A finger dragging from one place to another (a short list above the keyboard).
  WalkSteps& drag(int32_t x0, int32_t y0, int32_t x1, int32_t y1, std::string shot = {}) {
    steps_.push_back({.drag = std::array<int32_t, 4>{x0, y0, x1, y1}, .wait_ms = 600, .shot = to_shot(shot)});
    return *this;
  }
  // A finger tap at a place, for text the screen shows twice (a page's red button and its alert's).
  WalkSteps& tap_at(int32_t x, int32_t y, std::string shot = {}, uint32_t wait_ms = 400) {
    steps_.push_back({.drag = std::array<int32_t, 4>{x, y, x, y}, .wait_ms = wait_ms, .shot = to_shot(shot)});
    return *this;
  }
  // The step's own action (a request from the phone page), then the wait and the shot.
  WalkSteps& run(std::function<void()> action, std::string shot = {}, uint32_t wait_ms = 400,
                 std::string expect_text = {}) {
    steps_.push_back({.run = std::move(action), .wait_ms = wait_ms, .expect_text = std::move(expect_text),
                      .shot = to_shot(shot)});
    return *this;
  }
  WalkSteps& expect(std::string text) {
    steps_.push_back({.wait_ms = 0, .expect_text = std::move(text)});
    return *this;
  }
  WalkSteps& wait(uint32_t wait_ms, std::string shot) {
    steps_.push_back({.wait_ms = wait_ms, .shot = to_shot(shot)});
    return *this;
  }
  // The Wi-Fi password: the letters, the digits page, the digits.
  WalkSteps& type_password(std::string shot) {
    type("demo");
    tap("123");
    return type("1234", std::move(shot));
  }
  // A stop: its first letters (the search answers 300 ms after the last key), then its row.
  WalkSteps& search(std::string letters, std::string stop, std::string typed_shot, std::string chosen_shot) {
    type(std::move(letters), std::move(typed_shot), 900);
    return tap(std::move(stop), std::move(chosen_shot), 900);
  }
  std::vector<SimStep> take() { return std::move(steps_); }

 private:
  std::string to_shot(const std::string& what) {
    if (what.empty()) return {};
    ++shot_count_;
    return dir_ + (shot_count_ < 10 ? "0" : "") + std::to_string(shot_count_) + "-" + what + ".png";
  }
  std::string dir_;
  copy::Language language_;
  std::vector<SimStep> steps_;
  int shot_count_ = 0;
};

}  // namespace sim
