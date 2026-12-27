// DumbbellMotion: see ui_kit/dumbbell_motion.h.
#include "ui_kit/dumbbell_motion.h"

#include <algorithm>

namespace ui_kit {
namespace {

int32_t mix(int32_t from, int32_t to, int32_t eased) {
  return from + static_cast<int32_t>(static_cast<int64_t>(to - from) * eased / kEaseFull);
}

}  // namespace

size_t count_kept_plates(std::span<const PlateTarget> from, std::span<const PlateTarget> to) {
  size_t kept = 0;
  while (kept < from.size() && kept < to.size() && from[kept].weight_g == to[kept].weight_g) ++kept;
  return kept;
}

int32_t ease_out(uint32_t elapsed_ms, uint32_t duration_ms) {
  if (duration_ms == 0 || elapsed_ms >= duration_ms) return kEaseFull;
  const int64_t rest = kEaseFull - static_cast<int64_t>(elapsed_ms) * kEaseFull / duration_ms;
  return kEaseFull - static_cast<int32_t>(rest * rest * rest / (static_cast<int64_t>(kEaseFull) * kEaseFull));
}

void DumbbellMotion::show(std::span<const PlateTarget> plates, int32_t end_x) {
  target_.assign(plates.begin(), plates.end());
  target_end_x_ = end_x;
  from_end_x_ = end_x;
  middle_end_x_ = end_x;
  is_collar_stepping_ = false;
  shown_.clear();
  for (size_t slot = 0; slot < plates.size(); ++slot) {
    const PlateTarget& plate = plates[slot];
    const Look look{plate.x, plate.w, kPlateOpaFull, plate.is_named ? kPlateOpaFull : 0};
    shown_.push_back({.plate = plate, .slot = slot, .part = Part::stays, .from = look, .to = look});
  }
  run_start_ms_ = 0;
  run_ms_ = 0;
}

DumbbellMotion::Look DumbbellMotion::get_look(const Shown& shown, uint32_t elapsed_ms) {
  const uint32_t length = shown.end_ms - shown.start_ms;
  const uint32_t local = elapsed_ms <= shown.start_ms ? 0 : std::min(elapsed_ms - shown.start_ms, length);
  const int32_t eased = ease_out(local, length);
  return {mix(shown.from.x, shown.to.x, eased), mix(shown.from.w, shown.to.w, eased),
          mix(shown.from.opa, shown.to.opa, eased), mix(shown.from.label_opa, shown.to.label_opa, eased)};
}

int32_t DumbbellMotion::get_base_end_x(uint32_t elapsed_ms) const {
  if (!is_collar_stepping_) return mix(from_end_x_, target_end_x_, ease_out(std::min(elapsed_ms, run_ms_), run_ms_));
  if (elapsed_ms < kPlatePhaseMs) return mix(from_end_x_, middle_end_x_, ease_out(elapsed_ms, kPlatePhaseMs));
  return mix(middle_end_x_, target_end_x_, ease_out(elapsed_ms - kPlatePhaseMs, kPlateRunMs - kPlatePhaseMs));
}

void DumbbellMotion::move_to(std::span<const PlateTarget> plates, int32_t end_x, uint32_t now_ms) {
  if (end_x == target_end_x_ && std::ranges::equal(plates, target_)) return;
  const uint32_t elapsed = now_ms - run_start_ms_;
  const int32_t end_now = get_frame(now_ms).end_x;
  const size_t kept = count_kept_plates(target_, plates);
  const auto make_to = [](const PlateTarget& plate) {
    return Look{plate.x, plate.w, kPlateOpaFull, plate.is_named ? kPlateOpaFull : 0};
  };
  // How far a plate may slide outside x: kPlateSlideUnits, less where the collar outside it would leave the drawing.
  const auto get_room = [this](int32_t x) {
    return std::clamp<int32_t>(x - collar_offset_ - min_end_x_, 0, kPlateSlideUnits);
  };

  std::vector<Shown> next;
  std::vector<Shown> going;  // were coming off already, and are still seen
  for (const Shown& shown : shown_) {
    const Look now = get_look(shown, elapsed);
    if (shown.part == Part::comes_off) {
      if (now.opa > 0) going.push_back({.plate = shown.plate, .slot = shown.slot, .part = Part::comes_off, .from = now});
    } else if (shown.slot < kept && shown.part == Part::goes_on && now.opa == 0) {
      // Still waiting outside, unseen: it waits for the plates coming off again.
      next.push_back({.plate = plates[shown.slot], .slot = shown.slot, .part = Part::goes_on, .from = now,
                      .to = make_to(plates[shown.slot])});
    } else if (shown.slot < kept) {
      next.push_back({.plate = plates[shown.slot], .slot = shown.slot, .part = Part::stays, .from = now,
                      .to = make_to(plates[shown.slot])});
    } else {
      next.push_back({.plate = shown.plate, .slot = shown.slot, .part = Part::comes_off, .from = now});
    }
  }
  // A plate coming off turns around only where every plate inside it stays (none going on or waiting to) and none inside
  // it is still coming off in sight: otherwise it would stand in their way.
  bool can_turn = std::ranges::none_of(next, [](const Shown& shown) { return shown.part == Part::goes_on; });
  for (size_t slot = kept; slot < plates.size(); ++slot) {
    const PlateTarget& plate = plates[slot];
    auto back = going.end();
    if (can_turn) {
      back = std::ranges::find_if(going, [&](const Shown& shown) {
        return shown.slot == slot && shown.plate.weight_g == plate.weight_g;
      });
    }
    const auto is_inside = [&](const Shown& shown) {
      return &shown != &*back && shown.part == Part::comes_off && shown.from.opa > 0 && shown.from.x > back->from.x;
    };
    if (back != going.end() && std::ranges::none_of(going, is_inside) && std::ranges::none_of(next, is_inside)) {
      next.push_back({.plate = plate, .slot = slot, .part = Part::stays, .from = back->from, .to = make_to(plate)});
      going.erase(back);
      continue;
    }
    can_turn = false;
    next.push_back({.plate = plate, .slot = slot, .part = Part::goes_on, .from = {plate.x, plate.w, 0, 0},
                    .to = make_to(plate)});
  }
  next.insert(next.end(), going.begin(), going.end());

  // One slide for all the plates coming off and one for all going on, so they keep their distances (and pass no plate).
  int32_t off_slide = kPlateSlideUnits;
  int32_t on_slide = kPlateSlideUnits;
  bool has_off = false;
  bool has_on = false;
  for (const Shown& shown : next) {
    if (shown.part == Part::comes_off) {
      has_off = true;
      off_slide = std::min(off_slide, get_room(shown.from.x));
    } else if (shown.part == Part::goes_on) {
      has_on = true;
      on_slide = std::min(on_slide, get_room(shown.to.x));
    }
  }
  // Plates come off in the first half of the run and go on in the second; the ones that stay move all along.
  for (Shown& shown : next) {
    if (shown.part == Part::comes_off) shown.to = Look{shown.from.x - off_slide, shown.from.w, 0, 0};
    if (shown.part == Part::goes_on && shown.from.opa == 0) shown.from.x = shown.to.x - on_slide;
    shown.start_ms = shown.part == Part::goes_on ? kPlatePhaseMs : 0;
    shown.end_ms = shown.part == Part::comes_off ? kPlatePhaseMs : kPlateRunMs;
  }
  // When plates come off or go on, the collar first steps out past every plate it must not stand over (the ones coming
  // off as they slide, the ones going on where they come from, the ones staying), then comes in to the new end. Each of
  // those plates moves with the same easing over its own half, so the collar stays outside it all the way.
  is_collar_stepping_ = has_off || has_on;
  int32_t middle = std::min(end_now, end_x);
  for (const Shown& shown : next) {
    middle = std::min(middle, std::min(shown.from.x, shown.to.x) - collar_offset_);
  }
  middle_end_x_ = middle;
  // The load's plates from the grip outwards, then the ones coming off.
  std::ranges::stable_sort(next, [](const Shown& a, const Shown& b) {
    const bool a_off = a.part == Part::comes_off, b_off = b.part == Part::comes_off;
    return a_off != b_off ? b_off : a.slot < b.slot;
  });

  from_end_x_ = end_now;
  target_end_x_ = end_x;
  target_.assign(plates.begin(), plates.end());
  shown_ = std::move(next);
  run_start_ms_ = now_ms;
  run_ms_ = kPlateRunMs;
}

DumbbellFrame DumbbellMotion::get_frame(uint32_t now_ms) const {
  DumbbellFrame frame;
  get_frame(now_ms, frame);
  return frame;
}

void DumbbellMotion::get_frame(uint32_t now_ms, DumbbellFrame& frame) const {
  const uint32_t elapsed = now_ms - run_start_ms_;
  frame.plates.clear();
  frame.end_x = get_base_end_x(elapsed);
  frame.is_moving = is_moving(now_ms);
  for (const Shown& shown : shown_) {
    const Look look = get_look(shown, elapsed);
    if (shown.part == Part::comes_off && look.opa <= 0) continue;  // gone
    frame.plates.push_back({.weight_g = shown.plate.weight_g, .is_missing = shown.plate.is_missing, .x = look.x,
                            .w = look.w, .opa = look.opa, .label_opa = look.label_opa});
  }
  // The collar never stands over a plate drawn (its path keeps it outside already but for rounding and the plates that
  // stay, which move over the whole run).
  for (const PlateFrame& plate : frame.plates) {
    if (plate.opa > 0) frame.end_x = std::min(frame.end_x, plate.x - collar_offset_);
  }
}

bool DumbbellMotion::is_moving(uint32_t now_ms) const { return run_ms_ > 0 && now_ms - run_start_ms_ < run_ms_; }

}  // namespace ui_kit
