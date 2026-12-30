#include <vector>

#include "doctest/doctest.h"
#include "session/ui/dumbbell_view.h"

using session::ui::make_dumbbell_view;

namespace {

const session::Handle kHandle = session::make_seed_handles().at(0);

session::ui::DumbbellView make_view(int32_t entered_g, int32_t small_plates = 8) {
  auto plates = session::make_seed_plates();
  for (auto& plate : plates) {
    if (plate.weight_g == 500) plate.count = small_plates;
  }
  return make_dumbbell_view(*session::plan_dumbbell(entered_g, kHandle, plates, 2), kHandle, 2);
}

}  // namespace

TEST_CASE("dumbbell_view: the mockup's 8 kg") {
  const auto view = make_view(8000);
  CHECK(view.entered == "8");
  CHECK(view.entered_label == "Entered (kg)");  // the unit in the labels, the numbers alone (as the web)
  CHECK(view.loaded_label == "Loaded (kg)");
  CHECK(view.unit.empty());
  CHECK(view.loaded == "8.25");
  CHECK_FALSE(view.is_exact);
  CHECK(view.each_side == "Each side 3.5 kg: 2.5 + 0.5 + 0.5");
  REQUIRE(view.drawing.side.size() == 3);
  CHECK(view.drawing.side[0].label == "2.5");
  CHECK_FALSE(view.drawing.side[1].is_missing);
  CHECK(view.drawing.handle_label == "Handle 1.25 kg");
  CHECK(view.handle == "Dumbbell handle, 1.25 kg");
  CHECK(view.dumbbells == "2");
  CHECK_FALSE(view.shortage);
  CHECK(view.other_label == "Lighter");
  CHECK(view.other_detail == "7.25 kg · 2.5 + 0.5 each side");
  CHECK(view.use_label == "Use 7.25 kg");
  CHECK(view.use_g == 7250);
  CHECK_FALSE(view.is_use_primary);
  CHECK(view.no_handle.empty());
}

TEST_CASE("dumbbell_view: short of plates") {
  const auto view = make_view(8000, 6);
  CHECK(view.shortage == "Short of 0.5 kg plates: need 8, you own 6");
  CHECK_FALSE(view.drawing.side[0].is_missing);
  CHECK(view.drawing.side[1].is_missing);
  CHECK(view.drawing.side[2].is_missing);
  CHECK(view.other_label == "Nearest you can load");
  CHECK(view.use_label == "Use 7.25 kg");
  CHECK(view.is_use_primary);
}

TEST_CASE("dumbbell_view: heavier, exact and the handle alone") {
  CHECK(make_view(7750).other_label == "Heavier");
  const auto exact = make_view(8250);
  CHECK(exact.is_exact);
  CHECK(exact.use_label.empty());
  const auto bare = make_view(1000);
  CHECK(bare.each_side == "Each side 0 kg");
  CHECK(bare.use_label.empty());
  CHECK(bare.drawing.side.empty());
  CHECK(bare.drawing.handle_label == "Handle 1.25 kg");  // the bracket on a bare handle too
  // The handle alone, with a heavier load beside it.
  CHECK(make_view(1500, 8).loaded == "1.25");
  CHECK(make_view(1500, 8).other_detail == "2.25 kg · 0.5 each side");
}

TEST_CASE("dumbbell_view: the handle bracket says the owned handle's weight") {
  session::Handle handle = kHandle;
  handle.weight_g = 2'500;
  const auto plates = session::make_seed_plates();
  const auto view = make_dumbbell_view(*session::plan_dumbbell(8000, handle, plates, 2), handle, 2);
  CHECK(view.drawing.handle_g == 2'500);
  CHECK(view.drawing.handle_label == "Handle 2.5 kg");
  CHECK(view.handle == "Dumbbell handle, 2.5 kg");
}

TEST_CASE("dumbbell_view: no handle") {
  CHECK(session::ui::make_no_handle_view().no_handle == "Add your handles and weight plates in Settings");
}
