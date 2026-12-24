// Copied from esp32-music-display's shared/model/log_ring.cpp (the line clean-up and the joining of pieces).
#include "logbook/model/log_ring.h"

#include <algorithm>

#include "shared/model/secret_log_tags.h"

namespace logbook {
namespace {

constexpr char kEscape = '\x1b';
constexpr std::string_view kEllipsis = "…";     // the one glyph, 3 bytes in UTF-8
constexpr size_t kTimestampMaxBytes = 24;       // `(12345)` or `(HH:MM:SS.mmm)`, with room

// The index after an ANSI escape sequence starting at index (ESC '[' parameters, then a final byte 0x40–0x7E).
size_t skip_escape(std::string_view text, size_t index) {
  ++index;  // ESC
  if (index < text.size() && text[index] == '[') ++index;
  while (index < text.size()) {
    const auto byte = static_cast<unsigned char>(text[index++]);
    if (byte >= 0x40 && byte <= 0x7E) break;
  }
  return index;
}

size_t skip_leading_escapes(std::string_view text) {
  size_t index = 0;
  while (index < text.size() && text[index] == kEscape) index = skip_escape(text, index);
  return index;
}

bool is_continuation_byte(char byte) { return (static_cast<unsigned char>(byte) & 0xC0) == 0x80; }

// A debug or verbose line of a tag in shared::kSecretLogTags: it may hold the bearer token.
bool is_secret_line(std::string_view raw_text) {
  const LogLevel level = to_log_level(raw_text);
  if (level != LogLevel::debug && level != LogLevel::verbose) return false;
  const size_t close_index = raw_text.find(") ");
  if (close_index == std::string_view::npos) return false;
  const std::string_view tagged = raw_text.substr(close_index + 2);
  return std::ranges::any_of(shared::kSecretLogTags, [tagged](std::string_view tag) {
    return tagged.starts_with(tag) && tagged.substr(tag.size()).starts_with(':');
  });
}

}  // namespace

LogLevel to_log_level(std::string_view raw_text) {
  const std::string_view text = raw_text.substr(skip_leading_escapes(raw_text));
  if (text.size() < 3 || text[1] != ' ' || text[2] != '(') return LogLevel::none;
  switch (text[0]) {
    case 'E': return LogLevel::error;
    case 'W': return LogLevel::warning;
    case 'I': return LogLevel::info;
    case 'D': return LogLevel::debug;
    case 'V': return LogLevel::verbose;
    default: return LogLevel::none;
  }
}

char to_log_level_letter(LogLevel level) {
  switch (level) {
    case LogLevel::error: return 'E';
    case LogLevel::warning: return 'W';
    case LogLevel::info: return 'I';
    case LogLevel::debug: return 'D';
    case LogLevel::verbose: return 'V';
    case LogLevel::none: break;
  }
  return '-';
}

void LogRing::apply_log_text(uint32_t uptime_s, std::string_view raw_text) {
  if (slots_.empty() || is_secret_line(raw_text)) return;
  size_t index = skip_leading_escapes(raw_text);
  const LogLevel level = to_log_level(raw_text);
  if (level != LogLevel::none) {
    // `I (12345) `: the letter, the timestamp in brackets, one space.
    const size_t close_index = raw_text.find(')', index + 3);
    if (close_index != std::string_view::npos && close_index - index <= kTimestampMaxBytes) {
      index = close_index + 1;
      if (index < raw_text.size() && raw_text[index] == ' ') ++index;
    }
  }
  LogLine& line = slots_[line_end_ % slots_.size()];
  // The slot's line, about to go: the oldest kept.
  const bool is_holding_line = line_end_ >= slots_.size() && line.sequence == line_end_ - slots_.size();
  size_t length = 0;
  size_t written_bytes = 0;
  bool is_cut = false;
  while (index < raw_text.size()) {
    char byte = raw_text[index];
    if (byte == kEscape) {
      index = skip_escape(raw_text, index);
      continue;
    }
    ++index;
    if (byte == '\n' || byte == '\r') continue;
    if (static_cast<unsigned char>(byte) < 0x20) byte = ' ';
    if (length == kLogLineTextMaxBytes) {
      is_cut = true;
      break;
    }
    line.text[length++] = byte;
    ++written_bytes;
  }
  if (is_cut) {
    length = kLogLineTextMaxBytes - kEllipsis.size();
    while (length > 0 && is_continuation_byte(line.text[length])) --length;  // never half a character
    for (const char byte : kEllipsis) line.text[length++] = byte;
  }
  while (length > 0 && line.text[length - 1] == ' ') --length;
  if (length == 0) {
    // Nothing to keep; the slot is reused by the next line. Spaces may have gone over the oldest line in it.
    if (is_holding_line && written_bytes > 0) line.sequence = UINT32_MAX;
    return;
  }
  line.sequence = line_end_;
  line.uptime_s = uptime_s;
  line.level = level;
  line.text_bytes = static_cast<uint8_t>(length);
  ++line_end_;
}

void LogRing::apply_pending_text() {
  if (!pending_.is_waiting) return;
  pending_.is_waiting = false;
  apply_log_text(pending_.uptime_s, std::string_view(pending_.text.data(), pending_.text_bytes));
  pending_.text_bytes = 0;
}

void LogRing::set_pending_text(uint32_t uptime_s, uintptr_t writer_id, std::string_view part) {
  if (!pending_.is_waiting) {
    pending_.is_waiting = true;
    pending_.uptime_s = uptime_s;
    pending_.writer_id = writer_id;
    pending_.text_bytes = 0;
  }
  const size_t room = pending_.text.size() - pending_.text_bytes;
  const size_t copied = std::min(room, part.size());
  std::copy_n(part.data(), copied, pending_.text.data() + pending_.text_bytes);
  pending_.text_bytes += copied;
}

void LogRing::apply_log_part(uint32_t uptime_s, uintptr_t writer_id, std::string_view part) {
  if (part.empty()) return;
  const bool is_line_end = part.back() == '\n';
  if (pending_.is_waiting && pending_.writer_id != writer_id) {
    if (is_line_end) return apply_log_text(uptime_s, part);  // a whole line from another task: kept at once
    apply_pending_text();
  } else if (pending_.is_waiting && to_log_level(part) != LogLevel::none) {
    apply_pending_text();  // the same writer starts a new line: the waiting one had no line end
  }
  if (!pending_.is_waiting && is_line_end) return apply_log_text(uptime_s, part);
  set_pending_text(uptime_s, writer_id, part);
  if (is_line_end) apply_pending_text();
}

void LogRing::apply_stale_log_part(uint32_t now_s) {
  if (pending_.is_waiting && now_s >= pending_.uptime_s + kLogPendingMaxS) apply_pending_text();
}

uint32_t LogRing::get_line_begin() const {
  const auto slot_count = static_cast<uint32_t>(slots_.size());
  return line_end_ > slot_count ? line_end_ - slot_count : 0;
}

std::optional<LogLine> LogRing::get_line(uint32_t sequence) const {
  return read_ring_line(slots_, line_end_, sequence);
}

std::optional<LogLine> read_ring_line(std::span<const LogLine> slots, uint32_t line_end, uint32_t sequence) {
  if (slots.empty() || sequence >= line_end) return std::nullopt;
  const auto slot_count = static_cast<uint32_t>(slots.size());
  if (line_end > slot_count && sequence < line_end - slot_count) return std::nullopt;
  const LogLine& line = slots[sequence % slots.size()];
  if (line.sequence != sequence || line.text_bytes == 0 || line.text_bytes > kLogLineTextMaxBytes) return std::nullopt;
  return line;
}

uint32_t find_crash_tail_begin(std::span<const LogLine> slots, uint32_t line_end, size_t max_text_bytes) {
  uint32_t begin = line_end;
  size_t text_bytes = 0;
  for (size_t count = 0; count < slots.size() && begin > 0; ++count) {
    const std::optional<LogLine> line = read_ring_line(slots, line_end, begin - 1);
    if (!line || text_bytes + line->text_bytes > max_text_bytes) break;
    text_bytes += line->text_bytes;
    --begin;
  }
  return begin;
}

}  // namespace logbook
