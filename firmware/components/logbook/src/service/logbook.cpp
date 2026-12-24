#include "logbook/service/logbook.h"

#include <algorithm>
#include <cstdio>

namespace logbook {
namespace {

constexpr size_t kTextBufferBytes = kRecordTextMaxBytes + 1;

bool is_capped(LogKind kind) {
  switch (kind) {
    case LogKind::wifi_up:
    case LogKind::wifi_lost:
    case LogKind::clock_set:
    case LogKind::setting:
    case LogKind::restart:
      return true;
    default:
      return false;
  }
}

std::string_view to_change_word(SettingChange change) {
  return change == SettingChange::written ? "set" : "erase";
}

// The bytes of the encoded record at the start of `bytes` (one the logbook wrote itself).
size_t get_encoded_bytes(std::span<const uint8_t> bytes) {
  return kRecordHeaderBytes + static_cast<size_t>(bytes[0] | (bytes[1] << 8));
}

}  // namespace

bool is_write_budget_valid(const WriteBudget& budget) {
  const auto is_count = [](int32_t value, int32_t max) { return value >= 0 && value <= max; };
  return is_count(budget.window_up_s, kBudgetWindowS) && is_count(budget.starts, kBudgetCountMax) &&
         is_count(budget.forced_flushes, kBudgetCountMax) && is_count(budget.crash_tails, kBudgetCountMax) &&
         is_count(budget.skipped_flushes, kBudgetCountMax) && is_count(budget.skipped_tails, kBudgetCountMax);
}

void add_budget_running_time(WriteBudget& budget, int32_t seconds) {
  if (seconds <= 0) return;
  budget.window_up_s += std::min(seconds, kBudgetWindowS);
  if (budget.window_up_s < kBudgetWindowS) return;
  budget.window_up_s = 0;
  budget.starts = 0;
  budget.forced_flushes = 0;
  budget.crash_tails = 0;
}

namespace {

constexpr uint32_t kSavedBudgetMarker = 0x54474442;  // "BDGT"

uint32_t get_words_check(const std::array<int32_t, 6>& words) {
  std::array<uint8_t, sizeof(int32_t) * 6> bytes{};
  for (size_t index = 0; index < words.size(); ++index) {
    const auto word = static_cast<uint32_t>(words[index]);
    for (size_t byte = 0; byte < 4; ++byte) bytes[index * 4 + byte] = static_cast<uint8_t>(word >> (8 * byte));
  }
  return to_crc32(bytes);
}

}  // namespace

void save_write_budget(const WriteBudget& budget, SavedWriteBudget& saved) {
  saved.words = {budget.window_up_s,     budget.starts,          budget.forced_flushes,
                 budget.crash_tails,     budget.skipped_flushes, budget.skipped_tails};
  saved.check = get_words_check(saved.words);
  saved.marker = kSavedBudgetMarker;
}

std::optional<WriteBudget> read_write_budget(const SavedWriteBudget& saved) {
  const std::array<int32_t, 6> words = saved.words;  // one copy, read once
  if (saved.marker != kSavedBudgetMarker || saved.check != get_words_check(words)) return std::nullopt;
  const WriteBudget budget{.window_up_s = words[0],
                           .starts = words[1],
                           .forced_flushes = words[2],
                           .crash_tails = words[3],
                           .skipped_flushes = words[4],
                           .skipped_tails = words[5]};
  if (!is_write_budget_valid(budget)) return std::nullopt;
  return budget;
}

bool take_crash_tail_budget(WriteBudget& budget) {
  if (budget.crash_tails >= kCrashTailsPerHourMax) {
    budget.skipped_tails = std::min(budget.skipped_tails + 1, kBudgetCountMax);
    return false;
  }
  ++budget.crash_tails;
  return true;
}

Logbook::Logbook(LogFlash& flash, const shared::Clock& clock, std::span<uint8_t> work) : flash_(flash), clock_(clock) {
  if (work.size() >= kLogbookWorkBytes) {
    pending_ = work.first(kPendingMaxBytes);
    scratch_ = work.subspan(kPendingMaxBytes, kSectorBytes);
  }
  const int64_t now_ms = clock_.get_uptime_ms();
  last_flush_ms_ = now_ms;
  hour_start_ms_ = now_ms;
  day_start_ms_ = now_ms;
}

shared::Result<void> Logbook::open() {
  is_open_ = false;
  const size_t size = flash_.get_size();
  if (scratch_.empty() || size < 2 * kSectorBytes || size % kSectorBytes != 0) {
    return std::unexpected(shared::Error::input_invalid);
  }
  sector_count_ = size / kSectorBytes;
  head_sector_.reset();
  head_sequence_ = 0;
  std::array<uint8_t, kSectorHeaderBytes> header{};
  for (size_t sector = 0; sector < sector_count_; ++sector) {
    if (auto read = flash_.read(get_sector_offset(sector), header); !read) return read;
    const std::optional<uint32_t> sequence = read_sector_header(header);
    if (sequence && (!head_sector_ || *sequence > head_sequence_)) {
      head_sector_ = sector;
      head_sequence_ = *sequence;
    }
  }
  write_offset_ = kSectorBytes;
  if (head_sector_) {
    if (auto scanned = scan_head(); !scanned) return scanned;
  }
  is_open_ = true;
  return {};
}

// Appending goes on after the head's last whole record: only when everything after it is erased (a torn record, or
// bytes a torn write left, mean a fresh sector).
shared::Result<void> Logbook::scan_head() {
  if (auto read = flash_.read(get_sector_offset(*head_sector_), scratch_); !read) return read;
  size_t offset = kSectorHeaderBytes;
  while (true) {
    const RecordRead record = read_record(scratch_.subspan(offset));
    if (record.state == RecordState::ok) {
      offset += record.bytes;
      continue;
    }
    const bool is_rest_erased =
        record.state == RecordState::end && std::all_of(scratch_.begin() + static_cast<std::ptrdiff_t>(offset),
                                                        scratch_.end(), [](uint8_t byte) { return byte == 0xFF; });
    write_offset_ = is_rest_erased ? offset : kSectorBytes;
    return {};
  }
}

// The sector after the head, erased, becomes the head; its header goes out with its first records.
shared::Result<void> Logbook::start_sector() {
  const size_t next = head_sector_ ? (*head_sector_ + 1) % sector_count_ : 0;
  if (auto erased = flash_.erase_sector(get_sector_offset(next)); !erased) return erased;
  head_sector_ = next;
  ++head_sequence_;
  write_offset_ = 0;
  return {};
}

void Logbook::add_record(LogKind kind, TimeBase base, uint32_t time_s, std::string_view text) {
  const size_t size = get_record_bytes(text);
  if (pending_bytes_ + size > pending_.size()) {
    ++skipped_count_;
    return;
  }
  pending_bytes_ += encode_record({.kind = kind, .time_base = base, .time_s = time_s, .text = text},
                                  pending_.subspan(pending_bytes_));
}

void Logbook::add_timed(LogKind kind, std::string_view text) {
  const int64_t unix_s = clock_.get_unix_s();
  if (unix_s >= kPlausibleUnixS) return add_record(kind, TimeBase::unix, static_cast<uint32_t>(unix_s), text);
  add_record(kind, TimeBase::uptime, static_cast<uint32_t>(clock_.get_uptime_ms() / 1000), text);
}

void Logbook::note(LogKind kind, std::string_view text) {
  if (is_capped(kind)) {
    if (events_this_hour_ >= kEventsPerHourMax) {
      ++skipped_count_;
      return;
    }
    ++events_this_hour_;
  }
  add_timed(kind, text);
}

void Logbook::note_boot(const BootFacts& facts) {
  char text[kTextBufferBytes];
  int length = std::snprintf(text, sizeof text, "boot reset=%.*s fw=%.*s", static_cast<int>(facts.reset_reason.size()),
                             facts.reset_reason.data(), static_cast<int>(facts.firmware.size()), facts.firmware.data());
  if (facts.crashes_in_a_row && length > 0 && static_cast<size_t>(length) < sizeof text) {
    std::snprintf(text + length, sizeof text - static_cast<size_t>(length), " crashes=%d",
                  static_cast<int>(*facts.crashes_in_a_row));
  }
  note(LogKind::boot, text);
}

void Logbook::note_crash(std::string_view summary) { note(LogKind::crash, summary); }

void Logbook::note_crash_line(uint32_t previous_uptime_s, std::string_view text) {
  add_record(LogKind::crash_line, TimeBase::previous_run, previous_uptime_s, text);
}

void Logbook::note_restart(std::string_view reason) {
  char text[kTextBufferBytes];
  std::snprintf(text, sizeof text, "restart %.*s", static_cast<int>(reason.size()), reason.data());
  note(LogKind::restart, text);
}

void Logbook::note_link(shared::LinkState link) {
  if (link == shared::LinkState::joining || reported_link_ == link) return;
  if (link == shared::LinkState::lost && !reported_link_) return;  // no link this run yet: nothing was lost
  reported_link_ = link;  // even past the cap, so the next change is told against the real state
  if (link == shared::LinkState::lost) {
    ++day_.wifi_lost;
    note(LogKind::wifi_lost, "wifi lost");
  } else {
    note(LogKind::wifi_up, "wifi up");
  }
}

void Logbook::note_fetch_failure(shared::Error error) {
  const auto index = static_cast<size_t>(error);
  if (index < fetch_failures_.size()) ++fetch_failures_[index];
}

void Logbook::note_clock_set(std::string_view source) {
  char text[kTextBufferBytes];
  std::snprintf(text, sizeof text, "clock set by %.*s", static_cast<int>(source.size()), source.data());
  note(LogKind::clock_set, text);
}

void Logbook::note_setting(std::string_view name_space, std::string_view key, SettingChange change) {
  char text[kTextBufferBytes];
  const std::string_view word = to_change_word(change);
  if (change == SettingChange::erased_all) {
    std::snprintf(text, sizeof text, "%.*s %.*s/*", static_cast<int>(word.size()), word.data(),
                  static_cast<int>(name_space.size()), name_space.data());
  } else {
    std::snprintf(text, sizeof text, "%.*s %.*s/%.*s", static_cast<int>(word.size()), word.data(),
                  static_cast<int>(name_space.size()), name_space.data(), static_cast<int>(key.size()), key.data());
  }
  note(LogKind::setting, text);
}

void Logbook::note_hour() {
  int32_t total = 0;
  for (const int32_t count : fetch_failures_) total += count;
  if (total > 0) {
    char text[kTextBufferBytes];
    int length = std::snprintf(text, sizeof text, "fetch failures %d:", static_cast<int>(total));
    const char* separator = " ";
    for (size_t index = 0; index < fetch_failures_.size(); ++index) {
      if (fetch_failures_[index] == 0 || length <= 0 || static_cast<size_t>(length) >= sizeof text) continue;
      const std::string_view name = shared::to_error_name(static_cast<shared::Error>(index));
      length += std::snprintf(text + length, sizeof text - static_cast<size_t>(length), "%s%.*s %d", separator,
                              static_cast<int>(name.size()), name.data(), static_cast<int>(fetch_failures_[index]));
      separator = ", ";
    }
    add_timed(LogKind::fetch_failures, text);
    day_.fetch_failures += total;
    fetch_failures_.fill(0);
  }
  if (skipped_count_ > 0) {
    char text[kTextBufferBytes];
    std::snprintf(text, sizeof text, "skipped %d records (over %d an hour or the buffer full)",
                  static_cast<int>(skipped_count_), static_cast<int>(kEventsPerHourMax));
    day_.skipped += skipped_count_;
    skipped_count_ = 0;
    add_timed(LogKind::skipped, text);
  }
  events_this_hour_ = 0;
}

void Logbook::note_day(int64_t now_ms) {
  const HealthReading health = get_health ? get_health() : HealthReading{};
  const int64_t uptime_h = now_ms / kSummaryPeriodMs;
  char text[kTextBufferBytes];
  std::snprintf(text, sizeof text,
                "daily up %dd %dh, wifi lost %d, fetch failures %d, skipped %d, internal lowest %u B, PSRAM lowest %u B",
                static_cast<int>(uptime_h / 24), static_cast<int>(uptime_h % 24), static_cast<int>(day_.wifi_lost),
                static_cast<int>(day_.fetch_failures), static_cast<int>(day_.skipped),
                static_cast<unsigned>(health.internal_lowest_bytes), static_cast<unsigned>(health.psram_lowest_bytes));
  add_timed(LogKind::daily, text);
  day_ = {};
}

shared::Result<void> Logbook::tick() {
  const int64_t now_ms = clock_.get_uptime_ms();
  if (budget_ != nullptr && now_ms - budget_counted_ms_ >= 1000) {
    const int64_t seconds = (now_ms - budget_counted_ms_) / 1000;
    add_budget_running_time(*budget_, static_cast<int32_t>(std::min<int64_t>(seconds, kBudgetWindowS)));
    budget_counted_ms_ += seconds * 1000;
  }
  if (now_ms - hour_start_ms_ >= kSummaryPeriodMs) {
    note_hour();
    hour_start_ms_ = now_ms;
  }
  if (now_ms - day_start_ms_ >= kDailyPeriodMs) {
    note_day(now_ms);
    day_start_ms_ = now_ms;
  }
  if (pending_bytes_ > 0 && now_ms - last_flush_ms_ >= kFlushPeriodMs) return flush();
  return {};
}

void Logbook::set_write_budget(WriteBudget* budget) {
  budget_ = budget;
  if (budget_ == nullptr) return;
  if (!is_write_budget_valid(*budget_)) *budget_ = {};
  budget_->starts = std::min(budget_->starts + 1, kBudgetCountMax);
  budget_counted_ms_ = clock_.get_uptime_ms();
}

shared::Result<void> Logbook::flush_forced() {
  if (budget_ != nullptr) {
    if (budget_->forced_flushes >= kForcedFlushesPerHourMax) {
      budget_->skipped_flushes = std::min(budget_->skipped_flushes + 1, kBudgetCountMax);
      return {};  // the records wait for tick
    }
    ++budget_->forced_flushes;
  }
  return flush();
}

// One write per sector the batch touches: the sector header (for a new sector) and its records, as one chunk.
shared::Result<void> Logbook::flush() {
  last_flush_ms_ = clock_.get_uptime_ms();
  if (pending_bytes_ == 0) return {};
  if (!is_open_) return std::unexpected(shared::Error::storage_failed);  // the records keep waiting
  if (budget_ != nullptr && (budget_->skipped_tails > 0 || budget_->skipped_flushes > 0)) {
    char text[kTextBufferBytes];
    std::snprintf(text, sizeof text, "skipped at starts: %d crash tails, %d forced writes (over %d and %d an hour)",
                  static_cast<int>(budget_->skipped_tails), static_cast<int>(budget_->skipped_flushes),
                  static_cast<int>(kCrashTailsPerHourMax), static_cast<int>(kForcedFlushesPerHourMax));
    budget_->skipped_tails = 0;
    budget_->skipped_flushes = 0;
    add_timed(LogKind::skipped, text);  // in this batch: told once
  }
  shared::Result<void> result;
  size_t position = 0;
  while (position < pending_bytes_) {
    const size_t first_bytes = get_encoded_bytes(pending_.subspan(position));
    if (write_offset_ + first_bytes > kSectorBytes) {
      if (result = start_sector(); !result) break;
    }
    const size_t chunk_offset = write_offset_;
    size_t length = 0;
    if (chunk_offset == 0) {
      encode_sector_header(head_sequence_, scratch_);
      length = kSectorHeaderBytes;
    }
    while (position < pending_bytes_) {
      const size_t bytes = get_encoded_bytes(pending_.subspan(position));
      if (chunk_offset + length + bytes > kSectorBytes) break;
      std::copy_n(pending_.begin() + static_cast<std::ptrdiff_t>(position), bytes,
                  scratch_.begin() + static_cast<std::ptrdiff_t>(length));
      length += bytes;
      position += bytes;
    }
    result = flash_.write(get_sector_offset(*head_sector_) + chunk_offset, scratch_.first(length));
    if (!result) {
      write_offset_ = kSectorBytes;  // what landed is unknown: the next batch starts a fresh sector
      break;
    }
    write_offset_ = chunk_offset + length;
  }
  pending_bytes_ = 0;
  return result;
}

shared::Result<void> Logbook::visit_records(const std::function<void(const LogRecord&)>& visit) {
  if (!is_open_) return std::unexpected(shared::Error::storage_failed);
  if (!head_sector_) return {};
  std::optional<uint32_t> last_sequence;
  for (size_t step = 1; step <= sector_count_; ++step) {
    const size_t sector = (*head_sector_ + step) % sector_count_;
    if (auto read = flash_.read(get_sector_offset(sector), scratch_); !read) return read;
    const std::optional<uint32_t> sequence = read_sector_header(scratch_);
    if (!sequence || *sequence > head_sequence_ || (last_sequence && *sequence <= *last_sequence)) continue;
    last_sequence = sequence;
    size_t offset = kSectorHeaderBytes;
    while (true) {
      const RecordRead record = read_record(scratch_.subspan(offset));
      if (record.state != RecordState::ok) break;
      visit(record.record);
      offset += record.bytes;
    }
  }
  return {};
}

void Logbook::visit_pending(const std::function<void(const LogRecord&)>& visit) const {
  size_t position = 0;
  while (position < pending_bytes_) {
    const RecordRead record = read_record(pending_.subspan(position, pending_bytes_ - position));
    if (record.state != RecordState::ok) return;
    visit(record.record);
    position += record.bytes;
  }
}

}  // namespace logbook
