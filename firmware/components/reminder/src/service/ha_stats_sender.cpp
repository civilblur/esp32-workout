// HaStatsSender: see reminder/service/ha_stats_sender.h.
#include "reminder/service/ha_stats_sender.h"

#include <utility>
#include <vector>

namespace reminder {
namespace {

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

HaStatsSender::HaStatsSender(home_assistant::HaConnection& connection, shared::KvStore& store,
                             std::function<home_assistant::HaLogin()> get_login)
    : connection_(connection), store_(store), get_login_(std::move(get_login)) {}

HaStatsSender::~HaStatsSender() { *alive_ = false; }

void HaStatsSender::write_log(std::string_view line) const {
  if (log) log(line);
}

void HaStatsSender::on_connected() {
  posted_ = {};
  post_stats();
}

void HaStatsSender::on_logged_out() {
  is_stats_refused_ = false;
  posted_ = {};
  if (get_kept_refusal().empty()) return;
  kept_refusal_ = std::string();
  if (!store_.erase_key(kStatsRefusedKey)) write_log("ha stats: the kept refusal not erased");
}

bool HaStatsSender::is_stats_refused() const {
  if (is_stats_refused_) return true;
  const std::string& kept = get_kept_refusal();
  return !kept.empty() && kept == make_login_key();
}

std::string HaStatsSender::make_login_key() const {
  if (!get_login_) return {};
  const home_assistant::HaLogin login = get_login_();
  return login.ha_url.empty() ? std::string() : hash_login(login);
}

// Read when first needed (the store is read only after the start).
const std::string& HaStatsSender::get_kept_refusal() const {
  if (!kept_refusal_) {
    const shared::Result<std::string> stored = store_.read_string(kStatsRefusedKey);
    kept_refusal_ = stored ? *stored : std::string();
  }
  return *kept_refusal_;
}

// The refusal kept for the saved login: the next start posts nothing for it.
void HaStatsSender::keep_refusal() {
  const std::string key = make_login_key();
  if (key.empty() || get_kept_refusal() == key) return;
  kept_refusal_ = key;
  if (!store_.write_string(kStatsRefusedKey, key)) write_log("ha stats: the refusal not kept");
}

void HaStatsSender::on_session_changed() { post_stats(); }

void HaStatsSender::post_stats() {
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
