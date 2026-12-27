// Copied from esp32-music-display components/home_assistant/include/home_assistant/model/value_placeholder.h at a4cb6b61; changed: comment without the reference repo's UI spec
#pragma once

// Value placeholders: what a Home Assistant value shows while it is still loading, in the shape of the value to come
// (Departure Mono is monospaced, so `·` is a digit's width), so nothing shifts when it arrives. Unavailable or unknown
// values keep `--`.

#include <string>
#include <string_view>

namespace home_assistant {

// The shape of an entity's value.
enum class ValueFormat {
  number,       // `····` + the unit
  time,         // `··:··:··`
  date,         // `····-··-··`
  timestamp,    // `····-··-·· ··:··:··`
  rgb,          // `···, ···, ···`
  hex_colour,   // `#······`
  coordinates,  // `··.····, ··.····`
  text,         // `[ ······· ]`
};

// The format from what is known before the value: the entity id's domain, and the device_class and unit when known.
// A unit, or the domains sensor (but device_class date / timestamp / enum), number, input_number and counter: number;
// domains time / date: time / date; datetime, input_datetime and device_class timestamp: timestamp; device_class date:
// date; anything else (on/off, select, media players, …): text.
ValueFormat get_value_format(std::string_view entity_id, std::string_view device_class, std::string_view unit);

// The value with its unit, spaced as the status slots show it: no space before `%` and `°…` ("45%", "21.5°C"), else
// one ("612 ppm", "1.2 kWh"). No unit: the value alone.
std::string to_value_text(std::string_view value, std::string_view unit);

// The placeholder for a format; a number carries the unit (to_value_text), e.g. `···· ppm`, `····°C`.
std::string to_value_placeholder(ValueFormat format, std::string_view unit);

// The placeholder for an entity: to_value_placeholder(get_value_format(…), unit).
std::string make_value_placeholder(std::string_view entity_id, std::string_view device_class, std::string_view unit);

}  // namespace home_assistant
