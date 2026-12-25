#pragma once
// What the exercise editor shows (ExerciseEdit.dc.html) and its choice layers, as plain data: no LVGL.
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "exercises/model/muscle_group.h"
#include "journal/model/record.h"

namespace exercises::ui {

// Sets, reps or rest: the value this routine has, between - and +.
struct StepRow {
  std::string label;
  std::string value;
  bool can_less = true;
  bool can_more = true;
};

enum class Step : uint8_t { sets, reps, rest };

// A secondary group's toggle.
struct GroupToggle {
  MuscleGroup group = MuscleGroup::chest;
  std::string words;
  bool is_on = false;
};

struct ExerciseEditView {
  std::string back_label;  // the routine's name
  std::string name;
  MuscleGroup primary = MuscleGroup::chest;
  std::vector<MuscleGroup> secondary = {};
  std::string routine_section;
  StepRow sets = {}, reps = {}, rest = {};
  std::string every_section;
  std::string name_label;
  std::string equipment_label, equipment;
  std::string handle_label, handle;  // an empty label: no dumbbell, no row
  std::string primary_label, primary_name;
  std::string note_label, note;
  std::string how_label, how;  // the How to row: its value counts the steps, or says None
  std::string secondary_section;
  std::vector<GroupToggle> toggles = {};  // every group but the primary
  std::string remove_label, delete_label;
  std::string delete_question, delete_action;
  std::function<void()> on_back = {};
  std::function<void(Step step, int32_t delta)> on_step = {};
  std::function<void()> on_name = {};
  std::function<void()> on_equipment = {};
  std::function<void()> on_handle = {};
  std::function<void()> on_primary = {};
  std::function<void()> on_note = {};
  std::function<void()> on_how = {};  // opens the how-to layer
  std::function<void(MuscleGroup group, bool is_on)> on_secondary = {};
  std::function<void()> on_remove = {};
  std::function<void()> on_delete = {};
};

// The how-to layer's words (GLOSSARY "How-to layer"); the note and the steps are the exercise's own.
struct HowToView {
  std::string title;  // How to · the exercise's name
  std::string note_label, steps_label;
  std::string no_steps;  // in the steps' place while there are none
};

struct Choice {
  std::string words;
  bool is_own = false;  // the user's own words (a handle's name)
  bool is_selected = false;
  std::optional<MuscleGroup> group = std::nullopt;               // the primary layer's: its icon
  std::optional<journal::RecordId> handle_id = std::nullopt;     // the handle layer's; none: the default
};

// The Equipment, Handle or Primary group layer: one tap picks and closes.
struct ChoiceView {
  std::string title;
  std::vector<Choice> choices = {};
  std::function<void(int32_t index)> on_pick = {};
};

}  // namespace exercises::ui
