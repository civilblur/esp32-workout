#include <doctest/doctest.h>

#include "settings/ui/equipment_view.h"

using namespace settings;
using namespace settings::ui;

TEST_CASE("equipment_view.plates") {
  PlatesDraft draft;
  draft.plates = {{.weight_g = 2500, .count = 40}, {.weight_g = 500, .count = 0}};
  const EquipmentView view = make_plates_view(draft);
  CHECK(view.title == "Weight plates");
  CHECK(view.action == "Add plate");
  CHECK(view.save == "Save");
  CHECK(view.unsaved == "Unsaved changes");
  CHECK_FALSE(view.is_dirty);
  REQUIRE(view.rows.size() == 2);
  CHECK(view.rows[0].label == "2.5 kg");
  CHECK(view.rows[0].value == "40");
  CHECK(view.rows[0].can_less);
  CHECK_FALSE(view.rows[0].can_more);
  CHECK(view.rows[1].label == "0.5 kg");
  CHECK_FALSE(view.rows[1].can_less);
}

TEST_CASE("equipment_view.handles") {
  history::TrainingState state;
  state.handles = {{.name = "Dumbbell handle", .weight_g = 1250, .count = 2, .is_default = true},
                   {.name = "Old", .is_hidden = true},
                   {.name = "Light", .weight_g = 1000, .count = 1}};
  const EquipmentView view = make_handles_view(state);
  CHECK(view.title == "Handles");
  CHECK(view.action == "Add handle");
  CHECK(view.save.empty());  // nothing to save on the list
  REQUIRE(view.rows.size() == 2);
  CHECK(view.rows[0].label == "Dumbbell handle");
  CHECK(view.rows[0].value == "1.25 kg · 2");
  CHECK(view.rows[0].tag == "Default");
  CHECK(view.rows[1].tag.empty());
}

TEST_CASE("equipment_view.handle") {
  HandleDraft draft{.handle = {.name = "Dumbbell handle", .weight_g = 0, .count = 10, .is_default = true}};
  EquipmentView view = make_handle_view(draft);
  CHECK(view.title == "Handle");
  CHECK(view.action == "Delete handle");
  CHECK(view.question == "Delete Dumbbell handle?");
  CHECK(view.confirm == "Delete");
  REQUIRE(view.rows.size() == 4);
  CHECK(view.rows[0].label == "Name");
  CHECK(view.rows[0].value == "Dumbbell handle");
  CHECK(view.rows[1].label == "Weight (kg)");  // the unit in the label (owner 2026-12-29)
  CHECK(view.rows[1].value == "0");
  CHECK_FALSE(view.rows[1].can_less);
  CHECK(view.rows[2].label == "Count");
  CHECK_FALSE(view.rows[2].can_more);
  CHECK(view.rows[3].label == "Default");
  CHECK(view.rows[3].options == std::vector<std::string>{"No", "Yes"});
  CHECK(view.rows[3].selected == 1);

  draft.is_new = true;
  view = make_handle_view(draft);
  CHECK(view.title == "New handle");
  CHECK(view.action.empty());
}

TEST_CASE("equipment_view.add_plate") {
  const AddPlateView view = make_add_plate_view(250);
  CHECK(view.title == "Add plate");
  CHECK(view.weight == "0.25 kg");
  CHECK(view.add == "Add");
  CHECK_FALSE(view.can_less);
  CHECK(view.can_more);
  CHECK_FALSE(make_add_plate_view(25'000).can_more);
}
