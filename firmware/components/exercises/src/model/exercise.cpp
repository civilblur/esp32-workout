#include "exercises/model/exercise.h"

#include "ui_kit/text_case.h"

namespace exercises {
namespace {

constexpr int32_t kShortNameLetters = 5;

}  // namespace

int32_t get_default_dumbbell_count(Equipment equipment) { return equipment == Equipment::dumbbell ? 2 : 1; }

namespace {

bool is_space(char byte) { return byte == ' ' || byte == '\t' || byte == '\r'; }

std::string_view trim(std::string_view text) {
  while (!text.empty() && is_space(text.front())) text.remove_prefix(1);
  while (!text.empty() && is_space(text.back())) text.remove_suffix(1);
  return text;
}

constexpr size_t kMaxNumberDigits = 2;

// "12. Words": the number with its mark, then the words after the spaces; none without a space after the mark.
HowToStep split_number(std::string_view line) {
  size_t digits = 0;
  while (digits < line.size() && digits <= kMaxNumberDigits && line[digits] >= '0' && line[digits] <= '9') ++digits;
  const bool has_number = digits > 0 && digits <= kMaxNumberDigits && digits + 1 < line.size() &&
                          (line[digits] == '.' || line[digits] == ')') && line[digits + 1] == ' ';
  if (!has_number) return {.number = {}, .text = std::string(line)};
  const std::string_view words = trim(line.substr(digits + 1));
  if (words.empty()) return {.number = {}, .text = std::string(line)};
  return {.number = std::string(line.substr(0, digits + 1)), .text = std::string(words)};
}

}  // namespace

std::vector<HowToStep> split_steps(std::string_view how) {
  std::vector<HowToStep> steps;
  while (!how.empty()) {
    const size_t end = how.find('\n');
    const std::string_view line = trim(how.substr(0, end));
    if (!line.empty()) steps.push_back(split_number(line));
    how.remove_prefix(end == std::string_view::npos ? how.size() : end + 1);
  }
  return steps;
}

int32_t count_steps(std::string_view how) { return static_cast<int32_t>(split_steps(how).size()); }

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
