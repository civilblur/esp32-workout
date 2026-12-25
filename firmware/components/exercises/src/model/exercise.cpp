#include "exercises/model/exercise.h"

#include "ui_kit/text_case.h"

namespace exercises {
namespace {

constexpr int32_t kShortNameLetters = 5;

}  // namespace

int32_t get_default_dumbbell_count(Equipment equipment) { return equipment == Equipment::dumbbell ? 2 : 1; }

int32_t count_steps(std::string_view how) {
  int32_t steps = 0;
  bool has_words = false;  // on the line so far
  for (const char byte : how) {
    if (byte == '\n') {
      if (has_words) ++steps;
      has_words = false;
    } else if (byte != ' ' && byte != '\r' && byte != '\t') {
      has_words = true;
    }
  }
  return has_words ? steps + 1 : steps;
}

std::string make_short_name(std::string_view name) {
  std::string word;
  int32_t letters = 0;
  for (const char byte : name) {
    if (byte == ' ') {
      if (word.empty()) continue;
      break;
    }
    const bool starts_letter = (static_cast<uint8_t>(byte) & 0xC0U) != 0x80U;  // not a UTF-8 continuation byte
    if (starts_letter && ++letters > kShortNameLetters) break;
    word += byte;
  }
  return ui_kit::to_upper_latin1(word);
}

void rename_exercise(Exercise& exercise, std::string_view name) {
  if (exercise.short_name == make_short_name(exercise.name)) exercise.short_name = make_short_name(name);
  exercise.name = name;
}

void set_equipment(Exercise& exercise, Equipment equipment) {
  if (exercise.equipment == equipment) return;
  exercise.equipment = equipment;
  exercise.dumbbell_count = get_default_dumbbell_count(equipment);
  if (equipment != Equipment::dumbbell) exercise.handle_id.reset();
}

}  // namespace exercises
