#include "logbook/model/log_ring.h"

#include <doctest/doctest.h>

#include <array>
#include <string>
#include <vector>

#include "logbook/model/log_record.h"

namespace {

using logbook::LogLevel;
using logbook::LogLine;

std::string get_text(const logbook::LogRing& ring, uint32_t sequence) {
  const std::optional<LogLine> line = ring.get_line(sequence);
  return line ? std::string(line->get_text()) : std::string("<none>");
}

}  // namespace

// From esp32-music-display's shared/model/log_ring (its tests too).
TEST_CASE("the log ring keeps the level and the tag and message without the prefix, colours and line end") {
  std::array<LogLine, 4> slots{};
  logbook::LogRing ring{slots};
  ring.apply_log_text(5, "I (12345) wifi: connected\n");
  ring.apply_log_text(6, "\x1b[0;31mE (99) sl: departures 9140 failed\x1b[0m\r\n");
  ring.apply_log_text(7, "W (1) app: low memory\n");
  ring.apply_log_text(8, "plain text without a prefix\n");
  REQUIRE(ring.get_line_end() == 4);
  CHECK(get_text(ring, 0) == "wifi: connected");
  CHECK(ring.get_line(0)->level == LogLevel::info);
  CHECK(ring.get_line(0)->uptime_s == 5);
  CHECK(get_text(ring, 1) == "sl: departures 9140 failed");
  CHECK(ring.get_line(1)->level == LogLevel::error);
  CHECK(ring.get_line(2)->level == LogLevel::warning);
  CHECK(get_text(ring, 3) == "plain text without a prefix");
  CHECK(ring.get_line(3)->level == LogLevel::none);
  CHECK(logbook::to_log_level_letter(LogLevel::error) == 'E');
  CHECK(logbook::to_log_level_letter(LogLevel::none) == '-');
}

TEST_CASE("the log ring skips empty lines and overwrites the oldest once full") {
  std::array<LogLine, 3> slots{};
  logbook::LogRing ring{slots};
  ring.apply_log_text(1, "\n");
  ring.apply_log_text(1, "I (5) \n");
  CHECK(ring.get_line_end() == 0);
  for (int index = 0; index < 5; ++index) ring.apply_log_text(0, "I (1) t: line " + std::to_string(index));
  CHECK(ring.get_line_begin() == 2);
  CHECK(get_text(ring, 1) == "<none>");
  CHECK(get_text(ring, 2) == "t: line 2");
  CHECK(get_text(ring, 4) == "t: line 4");
  CHECK(get_text(ring, 5) == "<none>");
}

TEST_CASE("the log ring cuts a long line with an ellipsis at a whole character") {
  std::array<LogLine, 2> slots{};
  logbook::LogRing ring{slots};
  ring.apply_log_text(0, "I (1) " + std::string(200, 'a') + "\n");
  const std::string text = get_text(ring, 0);
  CHECK(text.size() == logbook::kLogLineTextMaxBytes);
  CHECK(text.ends_with("a…"));
  ring.apply_log_text(0, "I (1) " + std::string(114, 'a') + "日本語");
  CHECK(get_text(ring, 1) == std::string(114, 'a') + "…");
}

TEST_CASE("the log ring joins a line the Wi-Fi library writes in two calls, around another task's whole line") {
  std::array<LogLine, 8> slots{};
  logbook::LogRing ring{slots};
  constexpr uintptr_t kWifiTask = 1;
  constexpr uintptr_t kOtherTask = 2;
  ring.apply_log_part(10, kWifiTask, "W (1706) wifi:");
  CHECK(ring.get_line_end() == 0);
  ring.apply_log_part(10, kOtherTask, "I (1707) app: other task\n");
  ring.apply_log_part(10, kWifiTask, "Haven't to connect to a suitable AP now!\n");
  REQUIRE(ring.get_line_end() == 2);
  CHECK(get_text(ring, 0) == "app: other task");
  CHECK(get_text(ring, 1) == "wifi:Haven't to connect to a suitable AP now!");
  ring.apply_log_part(11, 1, "E (4) c:");
  ring.apply_stale_log_part(11 + logbook::kLogPendingMaxS);
  CHECK(get_text(ring, 2) == "c:");
}

TEST_CASE("the crash tail is the newest 8 KB of the ring, oldest first, read from the slots alone") {
  std::vector<LogLine> slots(logbook::kLogRingLineCount);
  logbook::LogRing ring{slots};
  const std::string body(98, 'x');  // a line of 100 bytes: "7:" and 98 x
  for (int index = 0; index < 3000; ++index) ring.apply_log_text(static_cast<uint32_t>(index), "I (1) " + std::to_string(index % 10) + ":" + body);
  const uint32_t end = ring.get_line_end();
  const uint32_t begin = logbook::find_crash_tail_begin(slots, end, logbook::kCrashTailMaxBytes);
  CHECK(end - begin == logbook::kCrashTailMaxBytes / 100);  // 81 lines of 100 bytes
  size_t bytes = 0;
  for (uint32_t sequence = begin; sequence < end; ++sequence) {
    const std::optional<LogLine> line = logbook::read_ring_line(slots, end, sequence);
    REQUIRE(line);
    bytes += line->text_bytes;
  }
  CHECK(bytes <= logbook::kCrashTailMaxBytes);
  CHECK(logbook::read_ring_line(slots, end, end - 1)->uptime_s == 2999);
}

TEST_CASE("the crash tail stops at a slot that does not hold its line (noise after a power cut)") {
  std::vector<LogLine> slots(16);
  logbook::LogRing ring{slots};
  for (int index = 0; index < 10; ++index) ring.apply_log_text(0, "I (1) t: line " + std::to_string(index));
  slots[6].sequence = 12345;  // damaged
  CHECK(logbook::find_crash_tail_begin(slots, 10, logbook::kCrashTailMaxBytes) == 7);
  slots[9].text_bytes = 200;  // longer than a slot holds
  CHECK(logbook::find_crash_tail_begin(slots, 10, logbook::kCrashTailMaxBytes) == 10);
  CHECK(logbook::find_crash_tail_begin(slots, 0xFFFFFFF0u, logbook::kCrashTailMaxBytes) == 0xFFFFFFF0u);
}

TEST_CASE("a record's text is cut at a whole character and its control characters become spaces") {
  std::array<uint8_t, 512> bytes{};
  const std::string long_text = std::string(159, 'a') + "ä" + "tail";  // ä across the cut
  const size_t size = logbook::encode_record({.kind = logbook::LogKind::crash_line, .time_s = 7, .text = long_text}, bytes);
  const logbook::RecordRead read = logbook::read_record(bytes);
  REQUIRE(read.state == logbook::RecordState::ok);
  CHECK(read.bytes == size);
  CHECK(read.record.text == std::string(159, 'a'));
  logbook::encode_record({.kind = logbook::LogKind::setting, .text = "a\tb\nc"}, bytes);
  CHECK(logbook::read_record(bytes).record.text == "a b c");
  CHECK(logbook::to_crc32(std::span<const uint8_t>(reinterpret_cast<const uint8_t*>("123456789"), 9)) == 0xCBF43926u);
}

TEST_CASE("the log ring never keeps a debug line of a tag that prints request headers") {
  std::array<LogLine, 8> slots{};
  logbook::LogRing ring{slots};
  ring.apply_log_text(1, "D (5) HTTP_CLIENT: Write header[3]: Authorization: Bearer t\r\n\n");
  ring.apply_log_text(1, "\x1b[0;37mV (5) HTTP_AUTH: Digest u r p\x1b[0m\n");
  ring.apply_log_part(1, 7, "D (6) transport_ws: Authorization: Basic t\n");
  // A line the hook cut before its line end waits as a piece, then is flushed by the writer's next line.
  ring.apply_log_part(2, 7, "D (7) HTTP_CLIENT: Write header[3]: POST /api HTTP/1.1\r\nAuthorization: Bea");
  ring.apply_log_part(2, 7, "I (8) HTTP_CLIENT: kept\n");
  ring.apply_log_part(3, 7, "D (9) wifi: kept too\n");
  REQUIRE(ring.get_line_end() == 2);
  CHECK(get_text(ring, 0) == "HTTP_CLIENT: kept");
  CHECK(get_text(ring, 1) == "wifi: kept too");
}
