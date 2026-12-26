// The dumbbell drawing's plate motion as numbers (ui_kit/dumbbell_motion.h): which plates stay, come off and go on,
// the off-then-on timing, retargeting from what is shown, and the exact end.
#include <cstdint>
#include <cstdlib>
#include <vector>

#include "doctest/doctest.h"
#include "ui_kit/dumbbell_motion.h"

using ui_kit::DumbbellFrame;
using ui_kit::DumbbellMotion;
using ui_kit::PlateFrame;
using ui_kit::PlateTarget;

namespace {

constexpr uint32_t kRun = ui_kit::kPlateRunMs;
constexpr uint32_t kPhase = ui_kit::kPlatePhaseMs;
constexpr int32_t kSlide = ui_kit::kPlateSlideUnits;
constexpr int32_t kFull = ui_kit::kPlateOpaFull;

// A side from the grip outwards: 2.5 kg plates 26 wide, 0.5 kg ones 18, 4 apart, from x 160 leftwards.
std::vector<PlateTarget> make_side(const std::vector<int32_t>& weights_g, bool is_missing = false) {
  std::vector<PlateTarget> side;
  int32_t edge = 160;
  for (const int32_t weight_g : weights_g) {
    const int32_t w = weight_g >= 2500 ? 26 : 18;
    side.push_back({.weight_g = weight_g, .is_missing = is_missing, .x = edge - w, .w = w, .is_named = true});
    edge -= w + 4;
  }
  return side;
}

int32_t get_end(const std::vector<PlateTarget>& side) { return (side.empty() ? 160 : side.back().x - 4) - 6; }

// The frame shows exactly these plates where they end.
void check_at_rest(const DumbbellFrame& frame, const std::vector<PlateTarget>& side) {
  REQUIRE(frame.plates.size() == side.size());
  for (size_t index = 0; index < side.size(); ++index) {
    const PlateFrame& plate = frame.plates[index];
    CHECK(plate.weight_g == side[index].weight_g);
    CHECK(plate.is_missing == side[index].is_missing);
    CHECK(plate.x == side[index].x);
    CHECK(plate.w == side[index].w);
    CHECK(plate.opa == kFull);
    CHECK(plate.label_opa == (side[index].is_named ? kFull : 0));
  }
  CHECK(frame.end_x == get_end(side));
  CHECK(frame.reach_x == frame.end_x);
  CHECK_FALSE(frame.is_moving);
}

// Two frames show the same plates in the same places, as bright.
void check_same(const DumbbellFrame& a, const DumbbellFrame& b) {
  REQUIRE(a.plates.size() == b.plates.size());
  for (size_t index = 0; index < a.plates.size(); ++index) {
    CHECK(a.plates[index].weight_g == b.plates[index].weight_g);
    CHECK(a.plates[index].x == b.plates[index].x);
    CHECK(a.plates[index].w == b.plates[index].w);
    CHECK(a.plates[index].opa == b.plates[index].opa);
    CHECK(a.plates[index].label_opa == b.plates[index].label_opa);
  }
  CHECK(a.end_x == b.end_x);
  CHECK(a.reach_x == b.reach_x);
}

DumbbellMotion make_shown(const std::vector<PlateTarget>& side) {
  DumbbellMotion motion;
  motion.show(side, get_end(side));
  return motion;
}

const PlateFrame* find_plate(const DumbbellFrame& frame, int32_t weight_g, size_t nth = 0) {
  for (const PlateFrame& plate : frame.plates) {
    if (plate.weight_g != weight_g) continue;
    if (nth == 0) return &plate;
    --nth;
  }
  return nullptr;
}

}  // namespace

TEST_CASE("dumbbell_motion: the plates both sides share from the grip outwards stay") {
  const auto light = make_side({2500, 500});
  CHECK(ui_kit::count_kept_plates(light, make_side({2500, 500, 500})) == 2);
  CHECK(ui_kit::count_kept_plates(make_side({2500, 500, 500}), light) == 2);
  CHECK(ui_kit::count_kept_plates(make_side({2500, 500, 500, 500}), make_side({2500, 2500})) == 1);
  CHECK(ui_kit::count_kept_plates(make_side({500}), make_side({2500, 500})) == 0);
  CHECK(ui_kit::count_kept_plates({}, light) == 0);
  CHECK(ui_kit::count_kept_plates(light, light) == 2);
  // The look is not the plate: a plate turned missing stays on.
  CHECK(ui_kit::count_kept_plates(light, make_side({2500, 500}, true)) == 2);
}

TEST_CASE("dumbbell_motion: ease-out from 0 to full, fast first, exact at the end") {
  CHECK(ui_kit::ease_out(0, kRun) == 0);
  CHECK(ui_kit::ease_out(kRun, kRun) == ui_kit::kEaseFull);
  CHECK(ui_kit::ease_out(kRun + 50, kRun) == ui_kit::kEaseFull);
  CHECK(ui_kit::ease_out(0, 0) == ui_kit::kEaseFull);
  CHECK(ui_kit::ease_out(kRun / 2, kRun) == 896);  // 1 - 0.5³
  int32_t last = -1;
  for (uint32_t ms = 0; ms <= kRun; ms += 10) {
    const int32_t eased = ui_kit::ease_out(ms, kRun);
    CHECK(eased >= last);
    CHECK(eased >= static_cast<int32_t>(ms * ui_kit::kEaseFull / kRun));  // ahead of an even pace
    last = eased;
  }
}

TEST_CASE("dumbbell_motion: shown at once, nothing moves") {
  const auto side = make_side({2500, 500, 500});
  const DumbbellMotion motion = make_shown(side);
  check_at_rest(motion.get_frame(0), side);
  check_at_rest(motion.get_frame(12345), side);
  CHECK_FALSE(motion.is_moving(0));
}

TEST_CASE("dumbbell_motion: a plate goes on from the end over the whole run") {
  const auto from = make_side({2500, 500});
  const auto to = make_side({2500, 500, 500});
  DumbbellMotion motion = make_shown(from);
  motion.move_to(to, get_end(to), 1000);
  CHECK(motion.is_moving(1000));

  const DumbbellFrame start = motion.get_frame(1000);
  REQUIRE(start.plates.size() == 3);
  CHECK(start.plates[2].x == to[2].x - kSlide);  // outwards of its place
  CHECK(start.plates[2].opa == 0);
  CHECK(start.plates[2].label_opa == 0);
  CHECK(start.end_x == get_end(from));
  CHECK(start.plates[0].x == to[0].x);  // the others stay put
  CHECK(start.plates[1].x == to[1].x);

  const DumbbellFrame middle = motion.get_frame(1000 + kPhase);
  CHECK(middle.plates[2].x > to[2].x - kSlide);
  CHECK(middle.plates[2].x < to[2].x);
  CHECK(middle.plates[2].opa > 0);
  CHECK(middle.plates[2].opa < kFull);
  CHECK(middle.end_x < get_end(from));
  CHECK(middle.end_x > get_end(to));
  CHECK(middle.is_moving);

  check_at_rest(motion.get_frame(1000 + kRun), to);
  CHECK_FALSE(motion.is_moving(1000 + kRun));
}

TEST_CASE("dumbbell_motion: a plate comes off outwards and is gone before it is deleted") {
  const auto from = make_side({2500, 500, 500});
  const auto to = make_side({2500, 500});
  DumbbellMotion motion = make_shown(from);
  motion.move_to(to, get_end(to), 500);

  const DumbbellFrame start = motion.get_frame(500);
  REQUIRE(start.plates.size() == 3);
  check_same(start, make_shown(from).get_frame(0));  // the tap's frame is the old load

  int32_t last_x = from[2].x;
  int32_t last_opa = kFull;
  for (uint32_t ms = 20; ms < kRun; ms += 20) {
    const DumbbellFrame frame = motion.get_frame(500 + ms);
    const PlateFrame* leaving = find_plate(frame, 500, 1);
    if (leaving == nullptr) break;  // faded out: not drawn any more
    CHECK(leaving->x <= last_x);    // outwards
    CHECK(leaving->opa <= last_opa);
    last_x = leaving->x;
    last_opa = leaving->opa;
  }
  check_at_rest(motion.get_frame(500 + kRun), to);
}

TEST_CASE("dumbbell_motion: off, then on, half the run each") {
  const auto from = make_side({2500, 500, 500, 500, 500});
  const auto to = make_side({2500, 2500});
  DumbbellMotion motion = make_shown(from);
  motion.move_to(to, get_end(to), 0);

  // While the 0.5s come off, the new 2.5 waits outside, unseen.
  const DumbbellFrame off = motion.get_frame(kPhase / 2);
  const PlateFrame* incoming = find_plate(off, 2500, 1);
  REQUIRE(incoming != nullptr);
  CHECK(incoming->opa == 0);
  CHECK(incoming->x == to[1].x - kSlide);
  const PlateFrame* outgoing = find_plate(off, 500);
  REQUIRE(outgoing != nullptr);
  CHECK(outgoing->opa > 0);
  CHECK(outgoing->opa < kFull);

  // At half the run the 0.5s are gone; then the 2.5 goes on.
  const DumbbellFrame half = motion.get_frame(kPhase);
  CHECK(find_plate(half, 500) == nullptr);
  CHECK(find_plate(half, 2500, 1)->opa == 0);
  const DumbbellFrame on = motion.get_frame(kPhase + kPhase / 2);
  CHECK(find_plate(on, 2500, 1)->opa > 0);
  CHECK(find_plate(on, 2500, 1)->x > to[1].x - kSlide);

  check_at_rest(motion.get_frame(kRun), to);
}

TEST_CASE("dumbbell_motion: a new target starts from what is shown, nothing jumps") {
  const auto a = make_side({2500, 500});
  const auto b = make_side({2500, 500, 500, 500});
  const auto c = make_side({2500, 2500});
  DumbbellMotion motion = make_shown(a);
  motion.move_to(b, get_end(b), 0);
  for (const uint32_t at : {10U, 60U, 140U, 151U, 299U}) {
    DumbbellMotion retargeted = motion;
    const DumbbellFrame before = retargeted.get_frame(at);
    retargeted.move_to(c, get_end(c), at);
    // The frame at the tap is the one just before it, but for plates not seen (fully faded) that are left out.
    DumbbellFrame after = retargeted.get_frame(at);
    DumbbellFrame seen_before = before;
    std::erase_if(seen_before.plates, [](const PlateFrame& plate) { return plate.opa == 0; });
    std::erase_if(after.plates, [](const PlateFrame& plate) { return plate.opa == 0; });
    CHECK(seen_before.end_x == after.end_x);
    CHECK(seen_before.reach_x == after.reach_x);
    REQUIRE(seen_before.plates.size() == after.plates.size());
    for (const PlateFrame& plate : seen_before.plates) {
      bool is_found = false;
      for (const PlateFrame& other : after.plates) {
        is_found = is_found || (other.weight_g == plate.weight_g && other.x == plate.x && other.w == plate.w &&
                                other.opa == plate.opa && other.label_opa == plate.label_opa);
      }
      CHECK(is_found);
    }
    check_at_rest(retargeted.get_frame(at + kRun), c);
  }
}

TEST_CASE("dumbbell_motion: a plate on its way off that the new load wants back turns around") {
  const auto with = make_side({2500, 500, 500});
  const auto without = make_side({2500, 500});
  DumbbellMotion motion = make_shown(with);
  motion.move_to(without, get_end(without), 0);
  const PlateFrame going = *find_plate(motion.get_frame(90), 500, 1);
  motion.move_to(with, get_end(with), 90);
  // One outer 0.5, never two: the one coming off is the one going back on.
  for (uint32_t ms = 90; ms <= 90 + kRun; ms += 15) {
    const DumbbellFrame frame = motion.get_frame(ms);
    CHECK(frame.plates.size() == 3);
  }
  const PlateFrame back = *find_plate(motion.get_frame(90 + 30), 500, 1);
  CHECK(back.x > going.x);      // inwards again
  CHECK(back.opa > going.opa);  // brighter again
  check_at_rest(motion.get_frame(90 + kRun), with);
}

TEST_CASE("dumbbell_motion: a fast run of taps leaves no backlog") {
  DumbbellMotion motion = make_shown(make_side({2500}));
  std::vector<PlateTarget> last;
  uint32_t at = 0;
  for (const std::vector<int32_t>& weights :
       std::vector<std::vector<int32_t>>{{2500, 500}, {2500, 500, 500}, {2500, 500, 500, 500}, {2500, 2500},
                                         {2500, 2500, 500}, {2500, 500}}) {
    last = make_side(weights);
    motion.move_to(last, get_end(last), at);
    at += 40;
  }
  const uint32_t last_tap = at - 40;
  CHECK(motion.is_moving(last_tap + kRun - 1));
  check_at_rest(motion.get_frame(last_tap + kRun), last);
  CHECK_FALSE(motion.is_moving(last_tap + kRun));
}

TEST_CASE("dumbbell_motion: the same target again changes nothing, the run keeps its end") {
  const auto from = make_side({2500});
  const auto to = make_side({2500, 500});
  DumbbellMotion motion = make_shown(from);
  motion.move_to(to, get_end(to), 0);
  const DumbbellFrame before = motion.get_frame(100);
  motion.move_to(to, get_end(to), 100);
  check_same(before, motion.get_frame(100));
  check_at_rest(motion.get_frame(kRun), to);
}

TEST_CASE("dumbbell_motion: a plate's look changes at once, its place does not") {
  const auto owned = make_side({2500, 500});
  const auto missing = make_side({2500, 500}, true);
  DumbbellMotion motion = make_shown(owned);
  motion.move_to(missing, get_end(missing), 0);
  const DumbbellFrame frame = motion.get_frame(0);
  CHECK(frame.plates[0].is_missing);
  CHECK(frame.plates[1].is_missing);
  check_at_rest(motion.get_frame(kRun), missing);
}

TEST_CASE("dumbbell_motion: plates that stay move to their new places (a narrowed side)") {
  auto from = make_side({2500, 500});
  auto to = make_side({2500, 500});
  to[1].x -= 10;
  to[1].w = 12;
  to[1].is_named = false;
  DumbbellMotion motion = make_shown(from);
  motion.move_to(to, get_end(to) - 10, 0);
  const DumbbellFrame middle = motion.get_frame(kPhase);
  CHECK(middle.plates[1].x < from[1].x);
  CHECK(middle.plates[1].x > to[1].x);
  CHECK(middle.plates[1].w < from[1].w);
  CHECK(middle.plates[1].label_opa < kFull);
  CHECK(middle.plates[1].label_opa > 0);
  const DumbbellFrame end = motion.get_frame(kRun);
  CHECK(end.plates[1].x == to[1].x);
  CHECK(end.plates[1].label_opa == 0);
}

TEST_CASE("dumbbell_motion: the sleeve reaches every plate as it shows, without a jump") {
  const auto from = make_side({2500});
  const auto to = make_side({2500, 500});
  DumbbellMotion motion = make_shown(from);
  motion.move_to(to, get_end(to), 0);
  // At the tap the new plate is unseen outside the end collar: the sleeve has not moved yet.
  CHECK(motion.get_frame(0).reach_x == get_end(from));
  int32_t last = get_end(from);
  for (uint32_t ms = 10; ms <= kRun; ms += 10) {
    const DumbbellFrame frame = motion.get_frame(ms);
    CHECK(frame.reach_x <= frame.end_x);
    CHECK(std::abs(frame.reach_x - last) <= 8);  // 10 ms apart: never the 24 of a plate's slide
    last = frame.reach_x;
  }
  CHECK(motion.get_frame(kRun).reach_x == get_end(to));
}

TEST_CASE("dumbbell_motion: a tick counter that wraps keeps time") {
  const auto from = make_side({2500});
  const auto to = make_side({2500, 500});
  DumbbellMotion motion = make_shown(from);
  const uint32_t near_wrap = 0xFFFFFFFFU - 50;
  motion.move_to(to, get_end(to), near_wrap);
  CHECK(motion.is_moving(near_wrap + 100));  // past the wrap
  check_at_rest(motion.get_frame(near_wrap + kRun), to);
}
