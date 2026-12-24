#include "app/model/serial_command.h"

#include <charconv>
#include <span>
#include <vector>

namespace app {
namespace {

struct CommandWord {
  std::string_view word;
  SerialCommandKind kind;
  bool is_test_only;
};

constexpr CommandWord kCommandWords[] = {
    {"tap", SerialCommandKind::tap, false},
    {"drag", SerialCommandKind::drag, false},
    {"tap-text", SerialCommandKind::tap_text, false},
    {"type", SerialCommandKind::type, false},
    {"wifi-join", SerialCommandKind::wifi_join, false},
    {"memory", SerialCommandKind::memory, false},
    {"log-dump", SerialCommandKind::log_dump, false},
    {"erase-user-data", SerialCommandKind::erase_user_data, true},
    {"crash", SerialCommandKind::crash, true},
};

// The words after the command, split at single spaces (empty words dropped).
std::vector<std::string_view> split_words(std::string_view rest) {
  std::vector<std::string_view> words;
  while (!rest.empty()) {
    const size_t space = rest.find(' ');
    const std::string_view word = rest.substr(0, space);
    if (!word.empty()) words.push_back(word);
    if (space == std::string_view::npos) break;
    rest.remove_prefix(space + 1);
  }
  return words;
}

std::optional<int32_t> to_number(std::string_view text, int32_t max) {
  int32_t value = 0;
  const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), value);
  if (error != std::errc{} || end != text.data() + text.size() || value < 0 || value > max) return std::nullopt;
  return value;
}

// Numbers only, each 0..max, exactly numbers.size() of them.
bool read_numbers(std::string_view rest, std::span<int32_t> numbers, int32_t max) {
  const std::vector<std::string_view> words = split_words(rest);
  if (words.size() != numbers.size()) return false;
  for (size_t index = 0; index < words.size(); ++index) {
    const std::optional<int32_t> value = to_number(words[index], max);
    if (!value) return false;
    numbers[index] = *value;
  }
  return true;
}

std::optional<std::string> decode_hex(std::string_view hex) {
  if (hex.size() % 2 != 0) return std::nullopt;
  std::string bytes;
  for (size_t index = 0; index < hex.size(); index += 2) {
    uint8_t byte = 0;
    const auto [end, error] = std::from_chars(hex.data() + index, hex.data() + index + 2, byte, 16);
    if (error != std::errc{} || end != hex.data() + index + 2) return std::nullopt;
    bytes.push_back(static_cast<char>(byte));
  }
  return bytes;
}

bool read_arguments(SerialCommand& command, std::string_view rest) {
  constexpr int32_t kCoordinateMax = 10'000;
  switch (command.kind) {
    case SerialCommandKind::tap:
      return read_numbers(rest, std::span(command.numbers).first(2), kCoordinateMax);
    case SerialCommandKind::drag:
      return read_numbers(rest, std::span(command.numbers), kCoordinateMax) && command.numbers[4] <= kSerialDragMaxMs;
    case SerialCommandKind::tap_text:
    case SerialCommandKind::type:
      command.text = std::string(rest);
      return !command.text.empty();
    case SerialCommandKind::wifi_join: {
      const std::vector<std::string_view> words = split_words(rest);
      if (words.empty() || words.size() > 2) return false;
      std::optional<std::string> ssid = decode_hex(words[0]);
      std::optional<std::string> password = words.size() == 2 ? decode_hex(words[1]) : std::string{};
      if (!ssid || ssid->empty() || !password) return false;
      command.ssid = std::move(*ssid);
      command.password = std::move(*password);
      return true;
    }
    case SerialCommandKind::memory:
    case SerialCommandKind::erase_user_data:
    case SerialCommandKind::log_dump:
    case SerialCommandKind::crash:
      return rest.empty();
  }
  return false;
}

}  // namespace

std::optional<SerialCommand> parse_serial_command(std::string_view line, bool has_test_commands) {
  if (line.size() > kSerialLineMaxBytes) return std::nullopt;
  if (!line.empty() && line.back() == '\r') line.remove_suffix(1);
  const size_t space = line.find(' ');
  const std::string_view word = line.substr(0, space);
  const std::string_view rest = space == std::string_view::npos ? std::string_view{} : line.substr(space + 1);
  for (const CommandWord& known : kCommandWords) {
    if (known.word != word) continue;
    if (known.is_test_only && !has_test_commands) return std::nullopt;
    SerialCommand command;
    command.kind = known.kind;
    if (!read_arguments(command, rest)) return std::nullopt;
    return command;
  }
  return std::nullopt;
}

std::string_view to_command_word(SerialCommandKind kind) {
  for (const CommandWord& known : kCommandWords) {
    if (known.kind == kind) return known.word;
  }
  return "?";
}

}  // namespace app
