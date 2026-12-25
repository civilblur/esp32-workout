#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "exercises/model/muscle_group.h"
#include "journal/model/record.h"

namespace exercises {

enum class Equipment : uint8_t { dumbbell, barbell, bodyweight, machine };

struct Exercise {
  journal::RecordId id;
  std::string name;
  std::string short_name;
  MuscleGroup primary = MuscleGroup::chest;
  std::vector<MuscleGroup> secondary;
  Equipment equipment = Equipment::dumbbell;
  int32_t weight_g = 0;
  int32_t sets = 3;
  int32_t reps = 10;
  int32_t rest_s = 90;
  std::string note;
  std::string how;  // GLOSSARY "Exercise how-to": one step per line; the device shows it, never edits it
  std::optional<journal::RecordId> handle_id;
  int32_t dumbbell_count = 2;
  std::string picture;  // a built-in picture key; empty: none
  bool is_hidden = false;
  std::string other_keys = "{}";  // data keys this firmware doesn't know, written back

  bool operator==(const Exercise&) const = default;
};

int32_t get_default_dumbbell_count(Equipment equipment);  // R45: 2 for dumbbell, else 1

// The steps of a how-to (GLOSSARY "Exercise how-to"): its lines that hold more than spaces.
int32_t count_steps(std::string_view how);

// E13: the first word, cut to 5 letters, upper case.
std::string make_short_name(std::string_view name);

// A new name; a short name that was the default (E13) follows it.
void rename_exercise(Exercise& exercise, std::string_view name);
// Another equipment brings its dumbbell count (R45), and only a dumbbell keeps a handle. The same one changes nothing.
void set_equipment(Exercise& exercise, Equipment equipment);

}  // namespace exercises
