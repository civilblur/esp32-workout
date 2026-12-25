#pragma once
// The serial console's commands (design "Device checks without the user"): one line each, parsed here (pure), run on
// the main loop by app/src/ui/serial_dispatch.cpp, except `log-dump` and `crash`, which the serial reader runs itself
// (components/board/src/adapter/serial_reader.cpp). No command is stronger than a finger: touches go through an input
// device like the panel's.
//   tap X Y                      a tap at X,Y as the screen shows it
//   drag X0 Y0 X1 Y1 MS          a drag from X0,Y0 to X1,Y1 over MS ms
//   tap-text TEXT                a tap on the first visible label showing exactly TEXT (app/find_label.h)
//   type TEXT                    TEXT typed on the visible keyboard or number pad, a key tap per letter (spaces kept)
//   wifi-join SSID_HEX [PW_HEX]  joins that network (hex, so spaces and any byte pass; never logged with its values)
//   memory                       one memory line
//   log-dump                     the log ring and the event log (logbook::print_log_dump), off the main loop
// With test commands only (CONFIG_WORKOUT_TEST_COMMANDS):
//   erase-user-data              every NVS namespace of the app, the saved Wi-Fi included, then a restart
//   crash                        a deliberate panic (abort), for the crash count, the safe start and the crash tail
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace app {

enum class SerialCommandKind { tap, drag, tap_text, type, wifi_join, memory, erase_user_data, log_dump, crash };

// numbers: tap {x, y}; drag {x0, y0, x1, y1, ms}. text: tap_text's and type's text. ssid and password: wifi_join's, decoded.
struct SerialCommand {
  SerialCommandKind kind;
  std::array<int32_t, 5> numbers{};
  std::string text;
  std::string ssid;
  std::string password;
};

inline constexpr size_t kSerialLineMaxBytes = 256;  // a longer line is dropped whole
inline constexpr int32_t kSerialDragMaxMs = 5000;

// None for an unknown word, a test command without has_test_commands, wrong or missing numbers, bad hex, or a line
// over kSerialLineMaxBytes. A trailing '\r' is ignored.
std::optional<SerialCommand> parse_serial_command(std::string_view line, bool has_test_commands);

// The command's first word ("tap-text"), for the log lines that answer it.
std::string_view to_command_word(SerialCommandKind kind);

}  // namespace app
