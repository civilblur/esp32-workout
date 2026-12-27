// Copied from esp32-music-display components/home_assistant/src/model/value_placeholder.cpp at a4cb6b61; changed: nothing
#include "home_assistant/model/value_placeholder.h"

#include <algorithm>
#include <array>

namespace home_assistant {
namespace {

constexpr std::array<std::string_view, 4> kNumberDomains = {"sensor", "number", "input_number", "counter"};
constexpr std::string_view kNumberDots = "····";

std::string_view get_domain(std::string_view entity_id) { return entity_id.substr(0, entity_id.find('.')); }

}  // namespace

ValueFormat get_value_format(std::string_view entity_id, std::string_view device_class, std::string_view unit) {
  const std::string_view domain = get_domain(entity_id);
  if (domain == "time") return ValueFormat::time;
  if (domain == "date" || device_class == "date") return ValueFormat::date;
  if (domain == "datetime" || domain == "input_datetime" || device_class == "timestamp") return ValueFormat::timestamp;
  if (device_class == "enum") return ValueFormat::text;
  if (!unit.empty() || std::ranges::find(kNumberDomains, domain) != kNumberDomains.end()) return ValueFormat::number;
  return ValueFormat::text;
}

std::string to_value_text(std::string_view value, std::string_view unit) {
  if (unit.empty()) return std::string(value);
  const bool is_joined = unit == "%" || unit.starts_with("°");
  return std::string(value) + (is_joined ? "" : " ") + std::string(unit);
}

std::string to_value_placeholder(ValueFormat format, std::string_view unit) {
  switch (format) {
    case ValueFormat::number:
      return to_value_text(kNumberDots, unit);
    case ValueFormat::time:
      return "··:··:··";
    case ValueFormat::date:
      return "····-··-··";
    case ValueFormat::timestamp:
      return "····-··-·· ··:··:··";
    case ValueFormat::rgb:
      return "···, ···, ···";
    case ValueFormat::hex_colour:
      return "#······";
    case ValueFormat::coordinates:
      return "··.····, ··.····";
    case ValueFormat::text:
      break;
  }
  return "[ ······· ]";
}

std::string make_value_placeholder(std::string_view entity_id, std::string_view device_class, std::string_view unit) {
  return to_value_placeholder(get_value_format(entity_id, device_class, unit), unit);
}

}  // namespace home_assistant
