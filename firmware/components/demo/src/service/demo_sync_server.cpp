#include "demo/demo_sync_server.h"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <utility>

#include "journal/model/record_line.h"
#include "journal/model/seed_records.h"
#include "shared/model/json.h"

namespace demo {
namespace {

// The server's limits (server/src/protocol.rs).
constexpr int kMaxBatch = 100;
constexpr size_t kMaxBodyBytes = 1'048'576;
constexpr size_t kMaxDataBytes = 16'384;
constexpr int64_t kFutureMs = 300'000;
constexpr int64_t kPullDefault = 200;
constexpr int64_t kPullMax = 500;
constexpr size_t kMaxKindLength = 32;
constexpr size_t kMaxDeviceName = 64;
constexpr int32_t kMaxWrongCodes = 5;
constexpr std::string_view kWebWriterHex = "ebebebebebebebebebebebebebebebeb";  // the server's own writer
constexpr uint64_t kFirstDbNumber = 0xd1;  // the first db_id is the fixtures'

std::string to_text(const shared::Json& json) { return json ? shared::to_json_text(*json) : std::string{}; }

shared::HttpResponse make_response(int32_t status, std::string body) {
  shared::HttpResponse response;
  response.status_code = status;
  response.body = std::move(body);
  return response;
}

shared::HttpResponse make_error(int32_t status, const char* error, const char* detail,
                                std::optional<int32_t> index = std::nullopt) {
  const shared::Json body{cJSON_CreateObject()};
  cJSON_AddStringToObject(body.get(), "error", error);
  cJSON_AddStringToObject(body.get(), "detail", detail);
  if (index) cJSON_AddNumberToObject(body.get(), "index", *index);
  return make_response(status, to_text(body));
}

shared::HttpResponse make_record_fault(int32_t index, const char* code) {
  return make_error(422, "invalid_record", code, index);
}

shared::HttpResponse make_unauthorized() { return make_error(401, "unauthorized", "authentication required"); }

// The body as an object of JSON, or the fault of a body that isn't one.
std::expected<shared::Json, shared::HttpResponse> read_body(const shared::HttpRequest& request) {
  // The client names the content type only when it sends a body.
  if (request.body.empty()) return std::unexpected(make_error(415, "not_json", "expected a JSON content type"));
  auto json = shared::parse_json(request.body);
  if (!json) return std::unexpected(make_error(400, "bad_json", "the body is not JSON"));
  if (!cJSON_IsObject(json->get())) return std::unexpected(make_error(422, "bad_json", "not the expected shape"));
  return std::move(*json);
}

bool is_whole(const cJSON* item) { return cJSON_IsNumber(item) && std::floor(item->valuedouble) == item->valuedouble; }

const cJSON* get_member(const cJSON* object, const char* key) { return cJSON_GetObjectItemCaseSensitive(object, key); }

// Every field there and of its type, as the server's deserializer asks before any check of a value.
bool is_record_shape(const cJSON* item) {
  if (!cJSON_IsObject(item)) return false;
  const cJSON* seq = get_member(item, "seq");
  return cJSON_IsString(get_member(item, "id")) && cJSON_IsString(get_member(item, "kind")) &&
         is_whole(get_member(item, "changed_at_ms")) && cJSON_IsBool(get_member(item, "approx")) &&
         cJSON_IsString(get_member(item, "writer")) && (seq == nullptr || cJSON_IsNull(seq) || is_whole(seq)) &&
         cJSON_IsBool(get_member(item, "hidden")) && get_member(item, "data") != nullptr;
}

bool is_kind(std::string_view kind) {
  return !kind.empty() && kind.size() <= kMaxKindLength &&
         std::all_of(kind.begin(), kind.end(), [](char c) { return (c >= 'a' && c <= 'z') || c == '_'; });
}

bool is_usable_writer(const std::string& hex) {
  const auto writer = journal::RecordId::parse_hex(hex);
  return writer && *writer != journal::WriterId{};  // all zeros: the seed writer
}

// The first fault of record `index`, in the server's order; nothing when it has none.
const char* find_record_fault(const cJSON* item, const std::string& batch_writer, int64_t& last_seq) {
  if (!journal::RecordId::parse_hex(*shared::get_json_string(item, "id"))) return "bad_id";
  if (!is_kind(*shared::get_json_string(item, "kind"))) return "bad_kind";
  if (*shared::get_json_number(item, "changed_at_ms") < 0) return "bad_time";
  if (*shared::get_json_string(item, "writer") != batch_writer) return "writer_mismatch";
  const auto seq = static_cast<int64_t>(shared::get_json_number(item, "seq").value_or(0));
  if (seq <= 0) return "bad_seq";
  if (seq <= last_seq) return "seq_order";
  last_seq = seq;
  const cJSON* data = get_member(item, "data");
  if (!cJSON_IsObject(data)) return "bad_data";
  if (shared::to_json_text(*data).size() > kMaxDataBytes) return "data_too_large";
  return nullptr;
}

std::optional<int64_t> parse_number(std::string_view text) {
  int64_t value = 0;
  const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), value);
  if (error != std::errc{} || end != text.data() + text.size()) return std::nullopt;
  return value;
}

// "/path?query" of a URL with any scheme, host and port.
std::string_view get_target(std::string_view url) {
  const size_t scheme = url.find("://");
  const size_t path = url.find('/', scheme == std::string_view::npos ? 0 : scheme + 3);
  return path == std::string_view::npos ? std::string_view{"/"} : url.substr(path);
}

std::string_view to_method_name(shared::HttpMethod method) {
  switch (method) {
    case shared::HttpMethod::get:
      return "GET";
    case shared::HttpMethod::post:
      return "POST";
    case shared::HttpMethod::put:
      return "PUT";
  }
  return "?";
}

std::string to_hex_16(uint64_t number) {
  std::string hex(16, '0');
  for (size_t i = hex.size(); i-- > 0; number >>= 4) hex[i] = "0123456789abcdef"[number & 0x0FU];
  return hex;
}

std::string make_db_id(uint64_t count) { return "db00000000000000" + to_hex_16(kFirstDbNumber + count); }

}  // namespace

DemoSyncServer::DemoSyncServer(shared::Scheduler& scheduler) : scheduler_(scheduler), db_id_(make_db_id(0)) {
  for (journal::Record& record : journal::get_seed_records()) apply(std::move(record));
}

void DemoSyncServer::send_request(shared::HttpRequest request,
                                  std::function<void(shared::Result<shared::HttpResponse>)> on_reply) {
  if (request.is_wanted && !request.is_wanted()) return;  // dropped unsent
  shared::Result<shared::HttpResponse> result = std::unexpected(shared::Error::network_unreachable);
  if (is_reachable) {
    const std::string_view target = get_target(request.url);
    request_lines_.push_back(std::string(to_method_name(request.method)) + ' ' + std::string(target));
    shared::HttpResponse response;
    if (fail_count_ > 0) {
      --fail_count_;
      response = make_error(fail_status_, "internal", "internal error");
    } else {
      response = answer(request, target);
    }
    const bool is_ok = response.status_code >= 200 && response.status_code < 300;
    const bool is_over = request.max_bytes != 0 && response.body.size() > request.max_bytes;
    const bool is_cut_off = unread_body_limit != 0 && request.body.size() > unread_body_limit &&
                            response.status_code == 401;
    if (std::exchange(is_next_reply_lost_, false) || is_cut_off) {
      // The request has taken effect (a refused one had none); only the reply is lost.
    } else if (is_over && is_ok) {
      result = std::unexpected(shared::Error::too_large);
    } else {
      if (is_over) response.body.clear();
      result = std::move(response);
    }
  }
  if (reply_delay_ms == 0) {
    on_reply(std::move(result));
    return;
  }
  scheduler_.post_delayed_job(reply_delay_ms, [on_reply = std::move(on_reply), result = std::move(result)] {
    on_reply(result);
  });
}

shared::HttpResponse DemoSyncServer::answer(const shared::HttpRequest& request, std::string_view target) {
  const size_t question = target.find('?');
  const std::string_view path = target.substr(0, question);
  const std::string_view query =
      question == std::string_view::npos ? std::string_view{} : target.substr(question + 1);
  if (path == "/api/v1/device") {
    return request.method == shared::HttpMethod::get ? answer_device(request) : make_response(405, "");
  }
  const bool is_pair = path == "/api/v1/pair";
  const bool is_push = path == "/api/v1/sync";
  if (path == "/api/v1/changes") {
    return request.method == shared::HttpMethod::get ? answer_changes(request, query) : make_response(405, "");
  }
  if (!is_pair && !is_push) return make_error(404, "not_found", "no such resource");
  if (request.method != shared::HttpMethod::post) return make_response(405, "");
  return is_pair ? answer_pair(request) : answer_push(request);
}

shared::HttpResponse DemoSyncServer::answer_device(const shared::HttpRequest& request) const {
  if (!is_authorized(request)) return make_unauthorized();
  return make_response(200, "{\"device_id\":1,\"name\":\"SIBYL SYSTEM OS\"}");
}

shared::HttpResponse DemoSyncServer::answer_pair(const shared::HttpRequest& request) {
  const auto body = read_body(request);
  if (!body) return body.error();
  const auto code = shared::get_json_string(body->get(), "code");
  const auto name = shared::get_json_string(body->get(), "name");
  if (!code || !name) return make_error(422, "bad_json", "not the expected shape");
  // Characters, not bytes; checked first, so a bad name is not a try of the code.
  const auto length = static_cast<size_t>(
      std::count_if(name->begin(), name->end(), [](char c) { return (static_cast<uint8_t>(c) & 0xC0) != 0x80; }));
  if (length < 1 || length > kMaxDeviceName) return make_error(422, "bad_name", "name: 1-64 characters");
  if (!redeem(*code)) return make_error(401, "bad_code", "wrong or expired pairing code");

  const shared::Json reply{cJSON_CreateObject()};
  cJSON_AddStringToObject(reply.get(), "token", issue_token().c_str());
  cJSON_AddNumberToObject(reply.get(), "device_id", static_cast<double>(++device_count_));
  return make_response(201, to_text(reply));
}

shared::HttpResponse DemoSyncServer::answer_push(const shared::HttpRequest& request) {
  if (!is_authorized(request)) return make_unauthorized();
  if (request.body.size() > kMaxBodyBytes) return make_error(413, "batch_too_large", "body is over 1 MiB");
  const auto body = read_body(request);
  if (!body) return body.error();

  const auto writer = shared::get_json_string(body->get(), "writer");
  const cJSON* items = shared::get_json_array(body->get(), "records");
  bool is_shape = writer && is_whole(get_member(body->get(), "sent_at_ms")) && items != nullptr;
  const cJSON* item = nullptr;
  if (is_shape) {
    cJSON_ArrayForEach(item, items) is_shape = is_shape && is_record_shape(item);
  }
  if (!is_shape) return make_error(422, "bad_json", "not the expected shape");

  const int count = cJSON_GetArraySize(items);
  if (count > kMaxBatch) return make_error(413, "batch_too_large", "more than 100 records");
  if (count == 0) return make_error(422, "empty_batch", "no records");
  if (!is_usable_writer(*writer)) return make_error(422, "bad_writer", "writer is not a usable id");

  std::vector<journal::Record> records;
  int64_t last_seq = 0;
  int32_t index = 0;
  cJSON_ArrayForEach(item, items) {
    if (const char* fault = find_record_fault(item, *writer, last_seq)) return make_record_fault(index, fault);
    auto record = journal::decode_record_json(shared::to_json_text(*item));
    if (!record || record->id == refused_id) return make_record_fault(index, "bad_data");
    records.push_back(std::move(*record));
    ++index;
  }
  if (*writer == kWebWriterHex) return make_error(422, "bad_writer", "writer is reserved for the server");

  int32_t stored = 0;
  int32_t future = 0;
  for (journal::Record& record : records) {
    if (record.changed_at_ms > server_time_ms + kFutureMs) ++future;
    if (apply(std::move(record))) ++stored;
  }
  const shared::Json reply{cJSON_CreateObject()};
  cJSON_AddNumberToObject(reply.get(), "acked_seq", static_cast<double>(last_seq));
  cJSON_AddNumberToObject(reply.get(), "stored", stored);
  cJSON_AddNumberToObject(reply.get(), "kept", count - stored);
  cJSON_AddNumberToObject(reply.get(), "future", future);
  cJSON_AddNumberToObject(reply.get(), "server_time_ms", static_cast<double>(server_time_ms));
  cJSON_AddStringToObject(reply.get(), "db_id", take_reply_db_id().c_str());
  cJSON_AddNumberToObject(reply.get(), "change_no", static_cast<double>(get_last_change_no()));
  return make_response(200, to_text(reply));
}

shared::HttpResponse DemoSyncServer::answer_changes(const shared::HttpRequest& request, std::string_view query) {
  if (!is_authorized(request)) return make_unauthorized();
  int64_t since = 0;
  int64_t limit = kPullDefault;
  std::optional<std::string_view> excluded_hex;
  while (!query.empty()) {
    const std::string_view pair = query.substr(0, query.find('&'));
    query.remove_prefix(std::min(query.size(), pair.size() + 1));
    const size_t equals = pair.find('=');
    const std::string_view key = pair.substr(0, equals);
    const std::string_view value = equals == std::string_view::npos ? std::string_view{} : pair.substr(equals + 1);
    if (key == "exclude_writer") excluded_hex = value;
    if (key != "since" && key != "limit") continue;
    const auto number = parse_number(value);
    if (!number) return make_error(400, "bad_query", "not a number");
    (key == "since" ? since : limit) = *number;
  }
  if (since < 0) return make_error(400, "bad_since", "since must be 0 or more");
  if (limit < 1 || limit > kPullMax) return make_error(400, "bad_limit", "limit must be 1-500");
  std::optional<journal::WriterId> excluded;
  if (excluded_hex) {
    excluded = journal::RecordId::parse_hex(*excluded_hex);
    if (!excluded) return make_error(400, "bad_writer", "exclude_writer is not an id");
  }

  const shared::Json reply{cJSON_CreateObject()};
  cJSON* records = cJSON_AddArrayToObject(reply.get(), "records");
  int64_t next = since;
  int64_t scanned = 0;
  bool has_more = false;
  for (const Snapshot::Entry& entry : entries_) {
    if (entry.change_no <= since) continue;
    if (scanned == limit) {
      has_more = true;
      break;
    }
    ++scanned;
    next = entry.change_no;  // an excluded row moves it too
    if (entry.record.writer == excluded) continue;
    journal::Record record = entry.record;
    record.seq = 0;  // the pushing device's own; a pulled record has none
    std::string text = journal::encode_record_json(record);
    text.insert(text.size() - 1, ",\"change_no\":" + std::to_string(entry.change_no));
    cJSON_AddItemToArray(records, cJSON_CreateRaw(text.c_str()));
  }
  cJSON_AddNumberToObject(reply.get(), "next", static_cast<double>(next));
  cJSON_AddBoolToObject(reply.get(), "more", has_more);
  cJSON_AddStringToObject(reply.get(), "db_id", take_reply_db_id().c_str());
  return make_response(200, to_text(reply));
}

bool DemoSyncServer::is_authorized(const shared::HttpRequest& request) const {
  return tokens_.contains(request.bearer_token);
}

bool DemoSyncServer::redeem(const std::string& code) {
  if (pairing_code.empty()) return false;
  if (pairing_code != counted_code_) {
    counted_code_ = pairing_code;
    wrong_count_ = 0;
  }
  const bool is_right = code == pairing_code;
  if (is_right || ++wrong_count_ >= kMaxWrongCodes) {
    pairing_code.clear();
    counted_code_.clear();
  }
  return is_right;
}

bool DemoSyncServer::apply(journal::Record record) {
  const int64_t change_no = get_last_change_no() + 1;
  const auto stored = std::find_if(entries_.begin(), entries_.end(),
                                   [&record](const Snapshot::Entry& entry) { return entry.record.id == record.id; });
  if (stored != entries_.end()) {
    if (!journal::is_newer(record, stored->record)) return false;
    entries_.erase(stored);
  }
  entries_.push_back({std::move(record), change_no});
  return true;
}

std::string DemoSyncServer::take_reply_db_id() {
  if (has_unstable_db_id) db_id_ = make_db_id(++db_id_count_);
  return db_id_;
}

void DemoSyncServer::fail_next(int32_t count, int32_t status) {
  fail_count_ = count;
  fail_status_ = status;
}

void DemoSyncServer::lose_next_reply() { is_next_reply_lost_ = true; }

void DemoSyncServer::revoke() { tokens_.clear(); }

std::string DemoSyncServer::issue_token() {
  std::string token;
  while (token.size() < 48) token += "7a";
  token += to_hex_16(++token_count_);
  tokens_.insert(token);
  return token;
}

DemoSyncServer::Snapshot DemoSyncServer::take_snapshot() const { return Snapshot{entries_}; }

void DemoSyncServer::restore(const Snapshot& snapshot) {
  entries_ = snapshot.entries;
  db_id_ = make_db_id(++db_id_count_);
}

std::string DemoSyncServer::get_db_id() const { return db_id_; }

void DemoSyncServer::add_web_record(journal::Record record) {
  record.writer = *journal::RecordId::parse_hex(kWebWriterHex);
  record.seq = 0;
  apply(std::move(record));
}

std::vector<journal::Record> DemoSyncServer::get_records() const {
  std::vector<journal::Record> records;
  records.reserve(entries_.size());
  for (const Snapshot::Entry& entry : entries_) records.push_back(entry.record);
  return records;
}

int64_t DemoSyncServer::get_last_change_no() const { return entries_.empty() ? 0 : entries_.back().change_no; }

std::vector<std::string> DemoSyncServer::get_request_lines() const { return request_lines_; }

}  // namespace demo
