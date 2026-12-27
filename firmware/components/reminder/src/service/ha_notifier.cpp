// HaNotifier: see reminder/service/ha_notifier.h.
#include "reminder/service/ha_notifier.h"

#include <algorithm>
#include <charconv>
#include <cstdio>
#include <utility>
#include <vector>

#include "cJSON.h"
#include "home_assistant/model/http_log.h"
#include "home_assistant/model/notify_call.h"
#include "shared/model/json.h"

namespace reminder {
namespace {

std::optional<int32_t> parse_number(std::string_view text) {
  int32_t value = 0;
  const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), value);
  if (error != std::errc{} || end != text.data() + text.size()) return std::nullopt;
  return value;
}

// FNV-1a, 64 bits, as 16 hex digits: the kept refusal names its login without holding its URL or user name.
std::string hash_login(const home_assistant::HaLogin& login) {
  uint64_t hash = 14'695'981'039'346'656'037ULL;
  const auto add = [&hash](std::string_view text) {
    for (const char character : text) {
      hash ^= static_cast<uint8_t>(character);
      hash *= 1'099'511'628'211ULL;
    }
  };
  add(login.ha_url);
  add(std::string_view("\n", 1));  // the URL and the user name kept apart
  add(login.username);
  static constexpr char kHex[] = "0123456789abcdef";
  std::string key(16, '0');
  for (size_t i = key.size(); i > 0; --i) {
    key[i - 1] = kHex[hash & 0xFU];
    hash >>= 4;
  }
  return key;
}

}  // namespace

std::string format_day(const calendar::Date& day) {
  char text[16];
  // int casts: int32_t is long on the device (xtensa), and %d wants int.
  std::snprintf(text, sizeof text, "%04d-%02d-%02d", static_cast<int>(day.year), static_cast<int>(day.month),
                static_cast<int>(day.day));
  return text;
}

std::optional<calendar::Date> parse_day(std::string_view text) {
  if (text.size() != 10 || text[4] != '-' || text[7] != '-') return std::nullopt;
  const auto year = parse_number(text.substr(0, 4));
  const auto month = parse_number(text.substr(5, 2));
  const auto day = parse_number(text.substr(8, 2));
  if (!year || !month || !day) return std::nullopt;
  const calendar::Date date{*year, *month, *day};
  if (!calendar::is_valid(date)) return std::nullopt;
  return date;
}

HaNotifier::HaNotifier(home_assistant::HaConnection& connection, shared::KvStore& store, const shared::Clock& clock,
                       std::function<home_assistant::HaLogin()> get_login)
    : connection_(connection), store_(store), clock_(clock), get_login_(std::move(get_login)) {}

HaNotifier::~HaNotifier() { *alive_ = false; }

HaNotifier::Kind& HaNotifier::get_kind(Notice notice) { return kinds_[notice == Notice::reminder ? 0 : 1]; }

// The day kept in NVS, read once (the store is read only when a notice comes, after the start).
void HaNotifier::load(Kind& kind) {
  if (kind.is_loaded) return;
  kind.is_loaded = true;
  const shared::Result<std::string> stored = store_.read_string(kind.key);
  if (!stored) return;
  if (const std::optional<calendar::Date> day = parse_day(*stored)) kind.sent_day = calendar::to_day_number(*day);
}

void HaNotifier::write_log(std::string_view line) const {
  if (log) log(line);
}

void HaNotifier::on_notice(Notice notice, std::string text, calendar::Date today,
                           std::optional<std::string> notify_action) {
  if (notice == Notice::none) return;
  const std::string service = home_assistant::get_notify_service(notify_action);
  if (service.empty() || connection_.get_status() != home_assistant::HaStatus::connected) return;
  Kind& kind = get_kind(notice);
  load(kind);
  const int32_t day = calendar::to_day_number(today);
  if (kind.is_sending || kind.sent_day == day) return;
  if (retry_at_ms_ && clock_.get_uptime_ms() < *retry_at_ms_) return;
  std::string body = home_assistant::encode_notify_body(text);
  if (body.empty()) return;
  kind.is_sending = true;
  const size_t index = notice == Notice::reminder ? 0 : 1;
  connection_.post_resource(
      std::string(home_assistant::kNotifyPath) + service, std::move(body),
      [this, alive = std::weak_ptr<bool>(alive_), index, today](shared::Result<std::vector<uint8_t>> reply) {
        if (alive.expired()) return;
        Kind& sent = kinds_[index];
        sent.is_sending = false;
        if (!reply) {
          // Refused by Home Assistant (a removed phone): 1, 2, 4 … 60 min; else (the network) a minute.
          const bool is_refused =
              reply.error() == shared::Error::remote_rejected || reply.error() == shared::Error::forbidden;
          int64_t gap_ms = kNotifyRetryGapMs;
          if (is_refused) {
            for (int32_t i = 0; i < refused_count_ && gap_ms < kNotifyRefusedGapMaxMs; ++i) gap_ms *= 2;
            gap_ms = std::min(gap_ms, kNotifyRefusedGapMaxMs);
            ++refused_count_;
          }
          retry_at_ms_ = clock_.get_uptime_ms() + gap_ms;
          write_log("ha notify: " + std::string(sent.name) + " not sent (" +
                    std::string(shared::to_error_name(reply.error())) + ")");
          return;
        }
        retry_at_ms_.reset();
        refused_count_ = 0;
        // Kept in memory too: a failed write still sends once per day this run.
        sent.sent_day = calendar::to_day_number(today);
        if (!store_.write_string(sent.key, format_day(today))) {
          write_log("ha notify: the " + std::string(sent.name) + " day not saved");
        }
        write_log("ha notify: " + std::string(sent.name) + " sent");
      },
      // The service's name is the owner's phone (mobile_app_<its name>): the HTTP client never logs it.
      std::string(home_assistant::kNotifyLoggedPath));
}

void HaNotifier::on_connected() {
  retry_at_ms_.reset();
  posted_ = {};
  post_stats();
}

void HaNotifier::on_logged_out() {
  is_stats_refused_ = false;
  posted_ = {};
  if (get_kept_refusal().empty()) return;
  kept_refusal_ = std::string();
  if (!store_.erase_key(kStatsRefusedKey)) write_log("ha stats: the kept refusal not erased");
}

bool HaNotifier::is_stats_refused() const {
  if (is_stats_refused_) return true;
  const std::string& kept = get_kept_refusal();
  return !kept.empty() && kept == make_login_key();
}

std::string HaNotifier::make_login_key() const {
  if (!get_login_) return {};
  const home_assistant::HaLogin login = get_login_();
  return login.ha_url.empty() ? std::string() : hash_login(login);
}

// Read when first needed (the store is read only after the start).
const std::string& HaNotifier::get_kept_refusal() const {
  if (!kept_refusal_) {
    const shared::Result<std::string> stored = store_.read_string(kStatsRefusedKey);
    kept_refusal_ = stored ? *stored : std::string();
  }
  return *kept_refusal_;
}

// The refusal kept for the saved login: the next start posts nothing for it.
void HaNotifier::keep_refusal() {
  const std::string key = make_login_key();
  if (key.empty() || get_kept_refusal() == key) return;
  kept_refusal_ = key;
  if (!store_.write_string(kStatsRefusedKey, key)) write_log("ha stats: the refusal not kept");
}

void HaNotifier::on_session_changed() { post_stats(); }

void HaNotifier::post_stats() {
  if (is_stats_refused() || !make_stats || connection_.get_status() != home_assistant::HaStatus::connected) return;
  if (is_stats_posting_) {
    is_stats_asked_again_ = true;  // after the answer
    return;
  }
  const history::HaStats stats = make_stats();
  const std::array<const std::optional<std::string>*, 2> bodies{&stats.last_session, &stats.week};
  const std::array<std::string_view, 2> paths{history::kLastSessionSensorPath, history::kWeekSensorPath};
  size_t index = 0;
  while (index < bodies.size() && (!*bodies[index] || **bodies[index] == posted_[index])) ++index;
  if (index == bodies.size()) return;
  posted_[index] = **bodies[index];
  is_stats_posting_ = true;
  is_stats_asked_again_ = false;
  const std::string_view path = paths[index];
  connection_.post_resource(
      std::string(path), posted_[index],
      [this, alive = std::weak_ptr<bool>(alive_), index, path](shared::Result<std::vector<uint8_t>> reply) {
        if (alive.expired()) return;
        is_stats_posting_ = false;
        if (reply) {
          post_stats();  // the next body that changed, made now
          return;
        }
        if (reply.error() == shared::Error::forbidden) {
          if (is_stats_refused_) return;
          is_stats_refused_ = true;
          write_log("ha stats: refused, the Home Assistant user is not an administrator");
          keep_refusal();
          if (on_stats_refused) on_stats_refused();
          return;
        }
        posted_[index].clear();  // sent again at the next change or connect
        write_log("ha stats: " + std::string(path.substr(path.rfind('.') + 1)) + " not sent (" +
                  std::string(shared::to_error_name(reply.error())) + ")");
        if (is_stats_asked_again_) post_stats();
      });
}

}  // namespace reminder
