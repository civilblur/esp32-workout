#include "logbook/model/log_record.h"

#include <array>

namespace logbook {
namespace {

constexpr uint16_t kErasedLength = 0xFFFF;
constexpr uint8_t kFlagUnix = 0x01;
constexpr uint8_t kFlagPreviousRun = 0x02;

constexpr std::array<uint32_t, 256> make_crc_table() {
  std::array<uint32_t, 256> table{};
  for (uint32_t index = 0; index < 256; ++index) {
    uint32_t value = index;
    for (int bit = 0; bit < 8; ++bit) value = (value & 1) != 0 ? (value >> 1) ^ 0xEDB88320u : value >> 1;
    table[index] = value;
  }
  return table;
}

constexpr std::array<uint32_t, 256> kCrcTable = make_crc_table();

void put_u16(std::span<uint8_t> out, size_t at, uint16_t value) {
  out[at] = static_cast<uint8_t>(value);
  out[at + 1] = static_cast<uint8_t>(value >> 8);
}

void put_u32(std::span<uint8_t> out, size_t at, uint32_t value) {
  for (size_t index = 0; index < 4; ++index) out[at + index] = static_cast<uint8_t>(value >> (8 * index));
}

uint16_t get_u16(std::span<const uint8_t> bytes, size_t at) {
  return static_cast<uint16_t>(bytes[at] | (bytes[at + 1] << 8));
}

uint32_t get_u32(std::span<const uint8_t> bytes, size_t at) {
  uint32_t value = 0;
  for (size_t index = 0; index < 4; ++index) value |= static_cast<uint32_t>(bytes[at + index]) << (8 * index);
  return value;
}

bool is_continuation_byte(char byte) { return (static_cast<unsigned char>(byte) & 0xC0) == 0x80; }

uint8_t to_flags(TimeBase base) {
  if (base == TimeBase::unix) return kFlagUnix;
  if (base == TimeBase::previous_run) return kFlagPreviousRun;
  return 0;
}

TimeBase to_time_base(uint8_t flags) {
  if ((flags & kFlagUnix) != 0) return TimeBase::unix;
  if ((flags & kFlagPreviousRun) != 0) return TimeBase::previous_run;
  return TimeBase::uptime;
}

}  // namespace

uint32_t to_crc32(std::span<const uint8_t> bytes, uint32_t crc) {
  crc = ~crc;
  for (const uint8_t byte : bytes) crc = kCrcTable[(crc ^ byte) & 0xFF] ^ (crc >> 8);
  return ~crc;
}

std::string_view cut_record_text(std::string_view text) {
  if (text.size() <= kRecordTextMaxBytes) return text;
  size_t length = kRecordTextMaxBytes;
  while (length > 0 && is_continuation_byte(text[length])) --length;  // never half a character
  return text.substr(0, length);
}

size_t get_record_bytes(std::string_view text) { return kRecordHeaderBytes + cut_record_text(text).size(); }

size_t encode_record(const LogRecord& record, std::span<uint8_t> out) {
  const std::string_view text = cut_record_text(record.text);
  const size_t size = kRecordHeaderBytes + text.size();
  if (out.size() < size) return 0;
  put_u16(out, 0, static_cast<uint16_t>(text.size()));
  out[2] = static_cast<uint8_t>(record.kind);
  out[3] = to_flags(record.time_base);
  put_u32(out, 4, record.time_s);
  for (size_t index = 0; index < text.size(); ++index) {
    const auto byte = static_cast<uint8_t>(text[index]);
    out[kRecordHeaderBytes + index] = byte < 0x20 || byte == 0x7F ? ' ' : byte;
  }
  uint32_t crc = to_crc32(out.first(8));
  crc = to_crc32(out.subspan(kRecordHeaderBytes, text.size()), crc);
  put_u32(out, 8, crc);
  return size;
}

RecordRead read_record(std::span<const uint8_t> bytes) {
  if (bytes.size() < kRecordHeaderBytes) return {};
  const uint16_t length = get_u16(bytes, 0);
  if (length == kErasedLength) return {};
  if (length > kRecordTextMaxBytes || kRecordHeaderBytes + length > bytes.size()) return {.state = RecordState::torn, .record = {}, .bytes = 0};
  uint32_t crc = to_crc32(bytes.first(8));
  crc = to_crc32(bytes.subspan(kRecordHeaderBytes, length), crc);
  if (crc != get_u32(bytes, 8)) return {.state = RecordState::torn, .record = {}, .bytes = 0};
  const std::span<const uint8_t> text = bytes.subspan(kRecordHeaderBytes, length);
  return {.state = RecordState::ok,
          .record = {.kind = static_cast<LogKind>(bytes[2]),
                     .time_base = to_time_base(bytes[3]),
                     .time_s = get_u32(bytes, 4),
                     .text = std::string_view(reinterpret_cast<const char*>(text.data()), text.size())},
          .bytes = kRecordHeaderBytes + length};
}

void encode_sector_header(uint32_t sequence, std::span<uint8_t> out) {
  put_u32(out, 0, kSectorMagic);
  put_u32(out, 4, sequence);
  put_u32(out, 8, kFormatVersion);
  put_u32(out, 12, to_crc32(out.first(12)));
}

std::optional<uint32_t> read_sector_header(std::span<const uint8_t> bytes) {
  if (bytes.size() < kSectorHeaderBytes) return std::nullopt;
  if (get_u32(bytes, 0) != kSectorMagic || get_u32(bytes, 8) != kFormatVersion) return std::nullopt;
  if (get_u32(bytes, 12) != to_crc32(bytes.first(12))) return std::nullopt;
  return get_u32(bytes, 4);
}

std::string_view to_log_kind_name(LogKind kind) {
  switch (kind) {
    case LogKind::boot: return "boot";
    case LogKind::crash: return "crash";
    case LogKind::crash_line: return "crash_line";
    case LogKind::wifi_up: return "wifi_up";
    case LogKind::wifi_lost: return "wifi_lost";
    case LogKind::fetch_failures: return "fetch_failures";
    case LogKind::clock_set: return "clock_set";
    case LogKind::setting: return "setting";
    case LogKind::daily: return "daily";
    case LogKind::restart: return "restart";
    case LogKind::skipped: return "skipped";
  }
  return "unknown";
}

}  // namespace logbook
