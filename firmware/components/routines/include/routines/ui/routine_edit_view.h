#pragma once
// What the routine editor shows (RoutineEdit.dc.html) and its layers (RoutineEditAdd.dc.html), as plain data: no LVGL.
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include "exercises/model/muscle_group.h"
#include "journal/model/record.h"
#include "routines/model/routine_draft.h"

namespace routines::ui {

// A row of the main list or of a variant: an exercise, or the variant block's place.
struct EditRow {
  EntryRef ref;
  bool is_variant_block = false;
  std::string name;
  std::string value;  // "3 × 8"; the block's "B1 or B2"
  std::vector<exercises::MuscleGroup> primary = {}, secondary = {};
  // How far move_item takes it to pass the next row shown; 0: it is at that end.
  int32_t up_delta = 0;
  int32_t down_delta = 0;
  bool is_moved = false;  // the last one moved, in reorder mode

  bool operator==(const EditRow&) const = default;
};

struct EditVariant {
  int32_t block = 0;
  std::string tag;        // "B1"
  std::string next_word;  // "Next" on the variant done next; else empty
  std::string add_label;  // "Add to B1"
  std::vector<EditRow> rows = {};
};

struct RoutineEditView {
  std::string back_label, save_label, unsaved_label;
  std::string error;  // the line under the header after a refused save
  std::string discard_question, discard_label;
  std::string routine_section, name_label, name, type_label, type;
  std::string exercises_section, reorder_label, add_exercise_label;
  std::string variants_section, add_variant_label;
  std::string delete_label;  // empty: a new routine
  std::string delete_question, delete_action;
  bool is_dirty = false;
  bool can_save = false;
  bool has_failed = false;
  bool is_reordering = false;
  std::vector<EditRow> rows = {};
  std::vector<EditVariant> variants = {};
  std::function<void()> on_back = {};
  std::function<void()> on_save = {};
  std::function<void()> on_name = {};
  std::function<void()> on_type = {};
  std::function<void()> on_reorder = {};
  std::function<void(int32_t block)> on_add = {};
  std::function<void(EntryRef ref, int32_t delta)> on_move = {};
  std::function<void(EntryRef ref)> on_exercise = {};  // a tap on an exercise's row
  std::function<void()> on_add_variant = {};
  std::function<void()> on_delete = {};
};

struct ExerciseChoice {
  journal::RecordId id;
  std::string name;
  std::string tag;  // "In B" when the routine has it already; else empty
  std::vector<exercises::MuscleGroup> primary = {}, secondary = {};
};

struct AddExerciseView {
  std::string title;
  std::string new_label;
  std::vector<ExerciseChoice> rows = {};  // by name
  std::function<void()> on_new = {};
  std::function<void(journal::RecordId)> on_pick = {};
};

struct TypeChoice {
  std::string key;  // what is stored
  std::string words;
  bool is_custom = false;  // the user's own words
  bool is_selected = false;
};

struct TypeView {
  std::string title;
  std::vector<TypeChoice> choices = {};
  std::function<void(std::string key)> on_pick = {};
};

}  // namespace routines::ui
