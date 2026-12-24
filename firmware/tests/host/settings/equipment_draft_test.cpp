#include <doctest/doctest.h>

#include <algorithm>
#include <vector>

#include "session/model/session_record.h"
#include "settings/model/equipment_draft.h"

using journal::Record;
using journal::RecordId;
using journal::RecordKind;
using session::Handle;
using session::WeightChip;
using namespace settings;

namespace {

const journal::RecordTime kNow{1'798'200'000'000, false};

RecordId make_id(uint8_t n) {
  RecordId id;
  id.bytes[15] = n;
  return id;
}

history::TrainingState make_state() {
  history::TrainingState state;
  state.chips = {{.id = make_id(1), .weight_g = 500, .count = 8, .other_keys = R"({"colour":"black"})"},
                 {.id = make_id(2), .weight_g = 2500, .count = 4}};
  state.handles = {
      {.id = make_id(3), .name = "Dumbbell", .weight_g = 1250, .count = 2, .is_default = true,
       .other_keys = R"({"note":"x"})"},
      {.id = make_id(4), .name = "Light", .weight_g = 1000, .count = 1},
      {.id = make_id(5), .name = "Barbell", .weight_g = 5000, .count = 1},
      {.id = make_id(6), .name = "Gone", .weight_g = 9000, .count = 1, .is_hidden = true},
  };
  return state;
}

WeightChip decode_chip(const Record& record) {
  const auto chip = session::decode_weight_chip(record);
  REQUIRE(chip.has_value());
  return *chip;
}

Handle decode(const Record& record) {
  const auto handle = session::decode_handle(record);
  REQUIRE(handle.has_value());
  return *handle;
}

const Record& find(const std::vector<Record>& records, const RecordId& id) {
  const auto found = std::ranges::find(records, id, &Record::id);
  REQUIRE(found != records.end());
  return *found;
}

}  // namespace

TEST_CASE("equipment_draft.chips_start_heaviest_first_without_hidden") {
  history::TrainingState state = make_state();
  state.chips.push_back({.id = make_id(7), .weight_g = 1250, .count = 2, .is_hidden = true});
  const ChipsDraft draft = start_chips(state);
  REQUIRE(draft.chips.size() == 2);
  CHECK(draft.chips[0].weight_g == 2500);
  CHECK(draft.chips[1].weight_g == 500);
  CHECK_FALSE(draft.is_dirty);
  CHECK(to_chip_records(draft, state, kNow).empty());
}

TEST_CASE("equipment_draft.chip_count_limits") {
  ChipsDraft draft = start_chips(make_state());
  set_chip_count(draft, 0, -1);
  CHECK(draft.chips[0].count == 0);
  set_chip_count(draft, 0, 41);
  CHECK(draft.chips[0].count == 40);
  set_chip_count(draft, 9, 3);  // no such row
  CHECK(draft.chips.size() == 2);
}

TEST_CASE("equipment_draft.count_zero_hides_and_keeps_other_keys") {
  const history::TrainingState state = make_state();
  ChipsDraft draft = start_chips(state);
  set_chip_count(draft, 1, 0);
  CHECK(draft.is_dirty);
  const std::vector<Record> records = to_chip_records(draft, state, kNow);
  REQUIRE(records.size() == 1);
  CHECK(records[0].id == make_id(1));
  CHECK(records[0].kind == RecordKind::weight_chip);
  CHECK(records[0].is_hidden);
  CHECK(records[0].changed_at_ms == kNow.unix_ms);
  CHECK(decode_chip(records[0]).count == 0);
  CHECK(records[0].data.find("colour") != std::string::npos);
}

TEST_CASE("equipment_draft.changed_back_writes_nothing") {
  const history::TrainingState state = make_state();
  ChipsDraft draft = start_chips(state);
  set_chip_count(draft, 0, 5);
  set_chip_count(draft, 0, 4);
  CHECK(to_chip_records(draft, state, kNow).empty());
}

TEST_CASE("equipment_draft.adding_an_owned_weight_adds_to_it") {
  const history::TrainingState state = make_state();
  ChipsDraft draft = start_chips(state);
  add_chip(draft, 2500, [] { return make_id(99); });
  REQUIRE(draft.chips.size() == 2);
  CHECK(draft.chips[0].count == 5);
  const std::vector<Record> records = to_chip_records(draft, state, kNow);
  REQUIRE(records.size() == 1);
  CHECK(records[0].id == make_id(2));
  CHECK(decode_chip(records[0]).count == 5);
}

TEST_CASE("equipment_draft.a_new_weight_gets_its_own_record_in_order") {
  const history::TrainingState state = make_state();
  ChipsDraft draft = start_chips(state);
  add_chip(draft, 1250, [] { return make_id(99); });
  REQUIRE(draft.chips.size() == 3);
  CHECK(draft.chips[1].weight_g == 1250);
  CHECK(draft.chips[1].count == 1);
  CHECK(draft.is_dirty);
  const std::vector<Record> records = to_chip_records(draft, state, kNow);
  REQUIRE(records.size() == 1);
  CHECK(records[0].id == make_id(99));
  CHECK_FALSE(records[0].is_hidden);
  CHECK(records[0].data == R"({"weight_g":1250,"count":1})");

  set_chip_count(draft, 1, 0);  // never saved: nothing to hide
  CHECK(to_chip_records(draft, state, kNow).empty());
}

TEST_CASE("equipment_draft.adding_a_hidden_weight_unhides_its_record") {
  history::TrainingState state = make_state();
  state.chips.push_back(
      {.id = make_id(7), .weight_g = 1250, .count = 0, .is_hidden = true, .other_keys = R"({"a":1})"});
  ChipsDraft draft = start_chips(state);
  add_chip(draft, 1250, [] { return make_id(99); });
  const std::vector<Record> records = to_chip_records(draft, state, kNow);
  REQUIRE(records.size() == 1);
  CHECK(records[0].id == make_id(7));
  CHECK_FALSE(records[0].is_hidden);
  CHECK(decode_chip(records[0]).count == 1);
  CHECK(records[0].data.find(R"("a":1)") != std::string::npos);
}

TEST_CASE("equipment_draft.handle_setters_and_limits") {
  const history::TrainingState state = make_state();
  HandleDraft draft = start_handle(state, make_id(3));
  CHECK_FALSE(draft.is_new);
  CHECK_FALSE(draft.is_dirty);
  CHECK(to_handle_records(draft, state, kNow).empty());
  step_handle_weight(draft, 1);
  CHECK(draft.handle.weight_g == 1500);
  CHECK(draft.is_dirty);
  for (int i = 0; i < 60; ++i) step_handle_weight(draft, 1);
  CHECK(draft.handle.weight_g == 10'000);
  for (int i = 0; i < 60; ++i) step_handle_weight(draft, -1);
  CHECK(draft.handle.weight_g == 0);
  for (int i = 0; i < 20; ++i) step_handle_count(draft, 1);
  CHECK(draft.handle.count == 10);
  for (int i = 0; i < 20; ++i) step_handle_count(draft, -1);
  CHECK(draft.handle.count == 1);
  set_handle_name(draft, "Short");
  const std::vector<Record> records = to_handle_records(draft, state, kNow);
  REQUIRE(records.size() == 1);
  CHECK(records[0].kind == RecordKind::handle);
  CHECK(decode(records[0]).name == "Short");
  CHECK(decode(records[0]).is_default);
  CHECK(records[0].data.find("note") != std::string::npos);
}

TEST_CASE("equipment_draft.one_default_after_setting_another") {
  const history::TrainingState state = make_state();
  HandleDraft draft = start_handle(state, make_id(4));
  set_handle_default(draft, true);
  const std::vector<Record> records = to_handle_records(draft, state, kNow);
  REQUIRE(records.size() == 2);
  CHECK(decode(find(records, make_id(4))).is_default);
  CHECK_FALSE(decode(find(records, make_id(3))).is_default);
  CHECK(find(records, make_id(3)).data.find("note") != std::string::npos);
}

TEST_CASE("equipment_draft.turning_the_default_off_moves_it_to_the_heaviest") {
  const history::TrainingState state = make_state();
  HandleDraft draft = start_handle(state, make_id(3));
  set_handle_default(draft, false);
  const std::vector<Record> records = to_handle_records(draft, state, kNow);
  REQUIRE(records.size() == 2);
  CHECK_FALSE(decode(find(records, make_id(3))).is_default);
  CHECK(decode(find(records, make_id(5))).is_default);
}

TEST_CASE("equipment_draft.deleting_the_default_moves_it_to_the_heaviest_shown") {
  const history::TrainingState state = make_state();
  HandleDraft draft = start_handle(state, make_id(3));
  delete_handle(draft);
  const std::vector<Record> records = to_handle_records(draft, state, kNow);
  REQUIRE(records.size() == 2);
  CHECK(find(records, make_id(3)).is_hidden);
  CHECK(decode(find(records, make_id(3))).name == "Dumbbell");
  CHECK(decode(find(records, make_id(5))).is_default);  // not the heavier hidden one
}

TEST_CASE("equipment_draft.deleting_another_handle_writes_only_it") {
  const history::TrainingState state = make_state();
  HandleDraft draft = start_handle(state, make_id(4));
  delete_handle(draft);
  const std::vector<Record> records = to_handle_records(draft, state, kNow);
  REQUIRE(records.size() == 1);
  CHECK(records[0].is_hidden);
}

TEST_CASE("equipment_draft.new_handle") {
  history::TrainingState state = make_state();
  HandleDraft draft = start_new_handle(state, make_id(50));
  CHECK(draft.is_new);
  CHECK_FALSE(draft.is_dirty);
  CHECK(draft.handle.name.empty());
  CHECK(draft.handle.weight_g == 1250);
  CHECK(draft.handle.count == 2);
  CHECK_FALSE(draft.handle.is_default);
  set_handle_name(draft, "Travel");
  const std::vector<Record> records = to_handle_records(draft, state, kNow);
  REQUIRE(records.size() == 1);
  CHECK(records[0].id == make_id(50));
  CHECK(records[0].data == R"({"name":"Travel","weight_g":1250,"count":2,"is_default":false})");

  state.handles.clear();
  CHECK(start_new_handle(state, make_id(50)).handle.is_default);  // the only one is the default
}
