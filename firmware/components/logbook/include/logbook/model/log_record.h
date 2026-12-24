#pragma once
// The event log's bytes in flash (GLOSSARY "Event log", "Log record"); tools/log_dump.py reads the same layout. Pure.
//
// The `log` partition is a ring of 4 KB sectors. A sector starts with a 16-byte header:
//   u32 magic "LGBK" | u32 sequence (one more than the sector written before it) | u32 format (1) | u32 CRC-32 of the 12
// and then its records, back to back, none across a sector's end:
//   u16 text bytes | u8 kind | u8 flags (bit 0: Unix time; bit 1: the previous run's uptime) | u32 time in seconds |
//   u32 CRC-32 of these 8 bytes and the text | the text (UTF-8, at most kRecordTextMaxBytes)
// All little-endian. Erased flash reads 0xFF: a text length of 0xFFFF is where the sector's records end. A record whose
// length or CRC is wrong (a write torn by a power cut) ends its sector's records; nothing is ever written after one.
// CRC-32: IEEE 802.3, as zlib's crc32.
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>

namespace logbook {

inline constexpr size_t kSectorBytes = 4096;
inline constexpr size_t kSectorHeaderBytes = 16;
inline constexpr size_t kRecordHeaderBytes = 12;
inline constexpr size_t kRecordTextMaxBytes = 160;
inline constexpr uint32_t kSectorMagic = 0x4B42474C;  // "LGBK" in flash order
inline constexpr uint32_t kFormatVersion = 1;

// What a record says. The numbers are in flash: never reuse one.
enum class LogKind : uint8_t {
  boot = 1,         // reset reason, firmware version, crashes in a row
  crash = 2,        // the crash summary from the core dump
  crash_line = 3,   // one line of the crash tail (GLOSSARY "Crash tail"), timed by the previous run's uptime
  wifi_up = 4,
  wifi_lost = 5,
  fetch_failures = 6,  // an hour's count
  clock_set = 7,    // SNTP, a server's date header, or already set at the start
  setting = 8,      // which key changed, never its value
  daily = 9,        // counters, lowest internal RAM and PSRAM, uptime
  restart = 10,     // a software restart
  skipped = 11,     // records left out: over the hourly cap or the buffer full
};

// What the record's time counts.
enum class TimeBase : uint8_t { uptime, unix, previous_run };

struct LogRecord {
  LogKind kind = LogKind::boot;
  TimeBase time_base = TimeBase::uptime;
  uint32_t time_s = 0;
  std::string_view text;
};

uint32_t to_crc32(std::span<const uint8_t> bytes, uint32_t crc = 0);

// The text as a record keeps it: cut to kRecordTextMaxBytes at a whole UTF-8 character.
std::string_view cut_record_text(std::string_view text);

// The bytes the record takes in flash.
size_t get_record_bytes(std::string_view text);

// Writes the record (its text cut, control characters as spaces); returns its bytes, 0 when `out` is too small.
size_t encode_record(const LogRecord& record, std::span<uint8_t> out);

enum class RecordState { ok, end, torn };

struct RecordRead {
  RecordState state = RecordState::end;
  LogRecord record;  // its text points into the bytes read
  size_t bytes = 0;
};

// The record at the start of `bytes` (the rest of its sector): end at erased flash or too few bytes for a header,
// torn for a length past the sector or a wrong CRC.
RecordRead read_record(std::span<const uint8_t> bytes);

void encode_sector_header(uint32_t sequence, std::span<uint8_t> out);  // out holds kSectorHeaderBytes
// The sector's sequence; nullopt for erased flash, a torn header or anything that is not a logbook sector.
std::optional<uint32_t> read_sector_header(std::span<const uint8_t> bytes);

// "boot", "crash", …, for the dump; "unknown" for a number this firmware does not know.
std::string_view to_log_kind_name(LogKind kind);

}  // namespace logbook
