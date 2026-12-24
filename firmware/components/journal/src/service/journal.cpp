#include "journal/service/journal.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <optional>
#include <utility>

#include "journal/model/record_line.h"
#include "shared/model/json.h"

namespace journal {
namespace {

constexpr std::string_view kMetaName = "meta.json";
constexpr int kMetaVersion = 1;

// "YYYY-MM.jl"
bool is_month_file(std::string_view name) {
  constexpr std::string_view kShape = "0000-00.jl";
  if (name.size() != kShape.size()) return false;
  for (size_t i = 0; i < name.size(); ++i) {
    const bool is_digit = name[i] >= '0' && name[i] <= '9';
    if (kShape[i] == '0' ? !is_digit : name[i] != kShape[i]) return false;
  }
  return true;
}

// The UTC month of a time.
std::string to_month_file(int64_t unix_ms) {
  const std::chrono::sys_time<std::chrono::milliseconds> time{std::chrono::milliseconds{unix_ms}};
  const std::chrono::year_month_day date{std::chrono::floor<std::chrono::days>(time)};
  char name[32];
  std::snprintf(name, sizeof name, "%04d-%02u.jl", static_cast<int>(date.year()),
                static_cast<unsigned>(date.month()));
  return name;
}

// The two halves of a record id, big-endian.
uint64_t get_id_half(const RecordId& id, size_t first) {
  uint64_t value = 0;
  for (size_t i = first; i < first + 8; ++i) value = (value << 8) | id.bytes[i];
  return value;
}

struct Meta {
  bool is_newer_format = false;
  std::optional<WriterId> writer;
  SyncMarks marks;
  uint64_t id_counter = 0;
};

// A positive number up to 2^53, or 0.
uint64_t get_meta_number(const cJSON* meta, const char* key) {
  const auto value = shared::get_json_number(meta, key);
  return value && *value > 0 && *value <= 9007199254740992.0 ? static_cast<uint64_t>(*value) : 0;
}

// A damaged file reads as no writer: like a missing one.
Meta parse_meta(std::string_view text) {
  Meta meta;
  const auto json = shared::parse_json(text);
  if (!json) return meta;
  const auto version = shared::get_json_number(json->get(), "v");
  if (!version) return meta;
  meta.is_newer_format = *version > kMetaVersion;
  if (const auto hex = shared::get_json_string(json->get(), "writer")) meta.writer = WriterId::parse_hex(*hex);
  meta.marks.acked_seq = get_meta_number(json->get(), "ack");
  if (const auto db_id = shared::get_json_string(json->get(), "db"); db_id && is_db_id(*db_id)) {
    meta.marks.db_id = *db_id;
  }
  meta.marks.pull_cursor = static_cast<int64_t>(get_meta_number(json->get(), "since"));
  meta.id_counter = get_meta_number(json->get(), "ids");
  return meta;
}

bool is_storable(const Record& record, std::string_view line) {
  const auto data = shared::parse_json(record.data);
  return data && cJSON_IsObject(data->get()) && line.find('\n') == line.size() - 1 &&
         decode_record_line(line.substr(0, line.size() - 1)).has_value();
}

}  // namespace

void Journal::SeqRange::add(uint64_t seq) {
  if (min == 0 || seq < min) min = seq;
  max = std::max(max, seq);
}

Journal::Journal(JournalFiles& files, bool is_read_only) : files_(files), is_read_only_(is_read_only) {}

shared::Result<void> Journal::open(const std::function<WriterId()>& make_writer_id,
                                   const std::function<void(const Record&)>& on_record) {
  auto names = files_.list_files();
  if (!names) return std::unexpected(names.error());
  std::sort(names->begin(), names->end());

  Meta meta;
  if (std::find(names->begin(), names->end(), kMetaName) != names->end()) {
    const auto text = files_.read_file(kMetaName);
    if (!text) return std::unexpected(text.error());
    meta = parse_meta(*text);
  }
  bool is_writable = !is_read_only_ && !meta.is_newer_format;
  bool has_month_file = false;

  std::map<WriterId, uint64_t> last_seqs;       // by writer
  std::map<uint64_t, uint64_t> last_counters;   // by id prefix
  std::optional<Record> newest_own;             // the newest record a journal wrote (seq > 0)
  std::map<std::string, std::map<WriterId, SeqRange>> seq_ranges;  // by month file: the writer is not known yet
  for (const std::string& name : *names) {
    if (!is_month_file(name)) continue;
    has_month_file = true;
    const auto text = files_.read_file(name);
    if (!text) return std::unexpected(text.error());
    const size_t last_newline = text->rfind('\n');
    const size_t complete = last_newline == std::string::npos ? 0 : last_newline + 1;
    // An append after a torn tail would share its line, so a tail that stays stops all writing.
    if (complete < text->size() && is_writable && !files_.truncate_file(name, complete)) is_writable = false;
    file_sizes_[name] = complete;

    for (size_t start = 0; start < complete;) {
      const size_t end = text->find('\n', start);
      const auto record = decode_record_line(std::string_view(*text).substr(start, end - start));
      start = end + 1;
      if (!record) {
        ++skipped_line_count_;
        continue;
      }
      uint64_t& last_seq = last_seqs[record->writer];
      last_seq = std::max(last_seq, record->seq);
      if (record->seq > 0) {  // own appends only: a pulled id must not move the id counter
        uint64_t& counter = last_counters[get_id_half(record->id, 0)];
        counter = std::max(counter, get_id_half(record->id, 8));
        seq_ranges[name][record->writer].add(record->seq);
        newest_change_ms_ = std::max(newest_change_ms_, record->changed_at_ms);
        if (!newest_own || record->changed_at_ms >= newest_own->changed_at_ms) newest_own = *record;
      }
      on_record(*record);
    }
  }

  if (meta.writer) {
    writer_ = *meta.writer;
    acked_seq_ = meta.marks.acked_seq;
    db_id_ = meta.marks.db_id;
    pull_cursor_ = meta.marks.pull_cursor;
  } else if (newest_own) {
    writer_ = newest_own->writer;
  } else if (is_writable) {
    writer_ = make_writer_id();
  }
  // meta's count also covers ids whose lines were damaged since.
  id_counter_ = std::max(last_counters[get_id_half(writer_, 0)], meta.writer ? meta.id_counter : 0);
  if (!meta.writer && is_writable) {
    const auto written = write_meta(get_sync_marks());
    // With records on flash the writer can be found again from them; a new journal has only the file.
    if (!written && !has_month_file) return std::unexpected(written.error());
  }
  last_seq_ = std::max(last_seqs[writer_], acked_seq_);
  for (const auto& [name, by_writer] : seq_ranges) {
    if (const auto own = by_writer.find(writer_); own != by_writer.end()) file_seqs_[name] = own->second;
  }
  status_.state = is_writable ? JournalState::ok : JournalState::read_only;
  refresh_usage();
  return {};
}

shared::Result<std::vector<Record>> Journal::append(std::vector<Record> records, AppendKind kind) {
  if (status_.state != JournalState::ok) return std::unexpected(shared::Error::unsupported);
  if (records.empty()) return records;

  const bool is_pulled = kind == AppendKind::pulled;
  std::string bytes;
  uint64_t seq = last_seq_;
  int64_t newest_change_ms = newest_change_ms_;
  for (Record& record : records) {
    if (!is_pulled) {
      record.writer = writer_;
      record.seq = ++seq;
    } else if (record.seq != 0 || (get_id_half(record.id, 0) == get_id_half(writer_, 0) &&
                                   get_id_half(record.id, 8) > id_counter_.load())) {
      // A web edit keeps the id this device made; one it never made would make the next own ids collide.
      return std::unexpected(shared::Error::input_invalid);
    }
    if (record.id == RecordId{}) return std::unexpected(shared::Error::input_invalid);
    if (record.kind != RecordKind::other) record.kind_name = to_kind_name(record.kind);
    const std::string line = encode_record_line(record);
    if (!is_storable(record, line)) return std::unexpected(shared::Error::input_invalid);
    bytes += line;
    if (!is_pulled) newest_change_ms = std::max(newest_change_ms, record.changed_at_ms);
  }

  // One read per append (get_usage walks the whole file system): the reserve check, and the status after the write.
  const auto usage = files_.get_usage();
  if (!usage) return std::unexpected(shared::Error::storage_failed);
  const int64_t reserve = kind == AppendKind::set ? kSetReserveBytes : kEditReserveBytes;
  const int64_t free_after = usage->free_bytes - static_cast<int64_t>(bytes.size());
  if (free_after < reserve) return std::unexpected(shared::Error::storage_full);

  const std::string name = to_month_file(records.front().changed_at_ms);
  size_t& size = file_sizes_[name];
  if (!files_.append_and_sync(name, bytes)) {
    // Part of the bytes may be in the file: the next append must not land behind them.
    const auto cut = files_.truncate_file(name, size);
    if (!cut && cut.error() != shared::Error::not_found) status_.state = JournalState::read_only;
    refresh_usage();
    return std::unexpected(shared::Error::storage_failed);
  }
  size += bytes.size();
  if (!is_pulled) {
    SeqRange& range = file_seqs_[name];
    range.add(records.front().seq);
    range.add(records.back().seq);
  }
  last_seq_ = seq;
  newest_change_ms_ = newest_change_ms;
  // The appended bytes, not the blocks they took: the next append reads those.
  set_usage({.total_bytes = usage->total_bytes, .free_bytes = free_after});
  return records;
}

RecordId Journal::make_record_id() {
  uint64_t last = id_counter_.load();
  do {
    if (last >= kMaxIdCounter) return {};
  } while (!id_counter_.compare_exchange_weak(last, last + 1));
  uint64_t counter = last + 1;
  RecordId id = writer_;
  for (size_t i = id.bytes.size(); i-- > 8; counter >>= 8) id.bytes[i] = static_cast<uint8_t>(counter);
  return id;
}

shared::Result<void> Journal::write_sync_marks(const SyncMarks& marks) {
  if (status_.state != JournalState::ok) return std::unexpected(shared::Error::unsupported);
  if (marks.acked_seq > last_seq_ || marks.pull_cursor < 0 || !is_db_id(marks.db_id)) {
    return std::unexpected(shared::Error::input_invalid);
  }
  const auto written = write_meta(marks);
  refresh_usage();
  if (!written) return std::unexpected(written.error());
  acked_seq_ = marks.acked_seq;
  db_id_ = marks.db_id;
  pull_cursor_ = marks.pull_cursor;
  return {};
}

shared::Result<std::vector<Record>> Journal::read_outbox(uint64_t after_seq, size_t max_count) const {
  if (status_.state == JournalState::unavailable) return std::unexpected(shared::Error::unsupported);
  std::vector<std::pair<SeqRange, std::string_view>> months;
  for (const auto& [name, range] : file_seqs_) {
    if (range.max > after_seq) months.emplace_back(range, name);
  }
  std::sort(months.begin(), months.end(), [](const auto& a, const auto& b) { return a.first.min < b.first.min; });

  const auto by_seq = [](const Record& a, const Record& b) { return a.seq < b.seq; };
  std::vector<Record> outbox;  // in seq order, at most max_count
  for (const auto& [range, name] : months) {
    if (outbox.size() == max_count && (outbox.empty() || range.min > outbox.back().seq)) break;
    const auto text = files_.read_file(name);
    if (!text) return std::unexpected(shared::Error::storage_failed);
    // Only the confirmed lines: the bytes of a failed append may still be behind them.
    const auto size = file_sizes_.find(name);
    const std::string_view lines = std::string_view(*text).substr(0, size == file_sizes_.end() ? 0 : size->second);
    for (size_t start = 0; start < lines.size();) {
      const size_t end = lines.find('\n', start);
      if (end == std::string_view::npos) break;
      auto record = decode_record_line(lines.substr(start, end - start));
      start = end + 1;
      if (!record || record->writer != writer_ || record->seq <= after_seq) continue;
      outbox.insert(std::upper_bound(outbox.begin(), outbox.end(), *record, by_seq), std::move(*record));
      if (outbox.size() > max_count) outbox.pop_back();
    }
  }
  return outbox;
}

shared::Result<void> Journal::write_meta(const SyncMarks& marks) {
  // db_id is hex (is_db_id): nothing to escape.
  const std::string text = R"({"v":)" + std::to_string(kMetaVersion) + R"(,"writer":")" + writer_.to_hex() +
                           R"(","ack":)" + std::to_string(marks.acked_seq) + R"(,"db":")" + marks.db_id +
                           R"(","since":)" + std::to_string(marks.pull_cursor) + R"(,"ids":)" +
                           std::to_string(id_counter_.load()) + "}";
  return files_.replace_file(kMetaName, text);
}

void Journal::refresh_usage() {
  if (const auto usage = files_.get_usage()) set_usage(*usage);
}

void Journal::set_usage(const Usage& usage) {
  status_.total_bytes = usage.total_bytes;
  status_.used_bytes = std::max<int64_t>(usage.total_bytes - usage.free_bytes, 0);
}

}  // namespace journal
