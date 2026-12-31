#include "journal/model/record.h"

#include <cstddef>
#include <utility>

namespace journal {
namespace {

constexpr std::string_view kHexDigits = "0123456789abcdef";

constexpr std::array<std::string_view, 11> kKindNames{"exercise", "routine", "rotation", "settings",
                                                      "weight_chip", "handle", "session", "set",
                                                      "ha_settings", "trigger", "rest_change"};
static_assert(kKindNames.size() == static_cast<size_t>(RecordKind::other));

}  // namespace

std::string RecordId::to_hex() const {
  std::string hex;
  hex.reserve(bytes.size() * 2);
  for (const uint8_t byte : bytes) {
    hex += kHexDigits[byte >> 4];
    hex += kHexDigits[byte & 0x0F];
  }
  return hex;
}

std::optional<RecordId> RecordId::parse_hex(std::string_view hex) {
  RecordId id;
  if (hex.size() != id.bytes.size() * 2) return std::nullopt;
  for (size_t i = 0; i < hex.size(); ++i) {
    const size_t digit = kHexDigits.find(hex[i]);
    if (digit == std::string_view::npos) return std::nullopt;
    id.bytes[i / 2] = static_cast<uint8_t>((id.bytes[i / 2] << 4) | digit);
  }
  return id;
}

std::string_view to_kind_name(RecordKind kind) {
  const auto index = static_cast<size_t>(kind);
  return index < kKindNames.size() ? kKindNames[index] : std::string_view{"other"};
}

RecordKind parse_kind_name(std::string_view name) {
  for (size_t i = 0; i < kKindNames.size(); ++i) {
    if (kKindNames[i] == name) return static_cast<RecordKind>(i);
  }
  return RecordKind::other;
}

Record make_own_record(const RecordId& id, RecordKind kind, RecordTime now, bool is_hidden, std::string data) {
  Record record;
  record.id = id;
  record.kind = kind;
  record.changed_at_ms = now.unix_ms;
  record.is_approx = now.is_approximate;
  record.is_hidden = is_hidden;
  record.data = std::move(data);
  return record;
}

bool is_newer(const Record& a, const Record& b) {
  if (a.changed_at_ms != b.changed_at_ms) return a.changed_at_ms > b.changed_at_ms;
  if (a.is_approx != b.is_approx) return b.is_approx;
  return a.writer > b.writer;  // byte order is the lower-case hex order
}

}  // namespace journal
