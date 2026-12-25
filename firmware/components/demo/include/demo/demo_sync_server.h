#pragma once
// The server workoutd in memory, behind shared::HttpClient, for host tests and the simulator. It answers POST
// /api/v1/pair, POST /api/v1/sync, GET /api/v1/device and GET /api/v1/changes under any base URL as protocol/README.md says, starting
// with the seed records as change numbers 1 to 22. Any other path is 404. A request with on_chunk is not streamed (no
// sync request has one). Nothing here logs.

#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <vector>

#include "journal/model/record.h"
#include "shared/port/http_client.h"
#include "shared/port/scheduler.h"

namespace demo {

class DemoSyncServer final : public shared::HttpClient {
 public:
  // What a backup of the database holds of the records.
  struct Snapshot {
    struct Entry {
      journal::Record record;
      int64_t change_no = 0;
    };
    std::vector<Entry> entries;  // by change number
  };

  explicit DemoSyncServer(shared::Scheduler& scheduler);

  void send_request(shared::HttpRequest request,
                    std::function<void(shared::Result<shared::HttpResponse>)> on_reply) override;

  // The code the web app shows. It pairs once; the 5th wrong try voids it. Either way it is then empty: set it again
  // to issue a new one.
  std::string pairing_code = "042917";
  bool is_reachable = true;                    // false: every request is network_unreachable, without effect
  uint32_t reply_delay_ms = 0;                 // 0: answered inline; else the reply is posted on the scheduler
  int64_t server_time_ms = 1798106400000;      // the server's clock: server_time_ms in a reply, and what `future` uses
  std::optional<journal::RecordId> refused_id;  // a batch holding it: 422 invalid_record, bad_data, its index
  bool has_unstable_db_id = false;              // true: a new db_id in every reply, as two servers behind one address
  // Above 0: a request whose token is refused and whose body is over this gets no reply (network_unreachable). The
  // server answers 401 without reading the body and closes, so the device's write fails before it can read the reply.
  size_t unread_body_limit = 0;

  // The next `count` requests are answered with `status` and an "internal" error body, without effect.
  void fail_next(int32_t count, int32_t status);
  void lose_next_reply();  // the next request takes effect; its reply is network_unreachable
  void revoke();           // every token issued so far is 401 unauthorized
  std::string issue_token();  // a paired device's token, for rigs

  Snapshot take_snapshot() const;
  void restore(const Snapshot& snapshot);  // its records and change numbers, and a new db_id
  std::string get_db_id() const;

  // Stored as an edit from the web app: the server's own writer, no seq, the next change number. By the conflict rule,
  // so a version that isn't newer than the stored one changes nothing.
  void add_web_record(journal::Record record);
  std::vector<journal::Record> get_records() const;  // the current version per id, by change number
  int64_t get_last_change_no() const;
  // "METHOD /path?query" of every request that arrived; never a body or a header.
  std::vector<std::string> get_request_lines() const;

 private:
  shared::HttpResponse answer(const shared::HttpRequest& request, std::string_view target);
  shared::HttpResponse answer_device(const shared::HttpRequest& request) const;
  shared::HttpResponse answer_pair(const shared::HttpRequest& request);
  shared::HttpResponse answer_push(const shared::HttpRequest& request);
  shared::HttpResponse answer_changes(const shared::HttpRequest& request, std::string_view query);
  bool is_authorized(const shared::HttpRequest& request) const;
  bool redeem(const std::string& code);
  bool apply(journal::Record record);  // by the conflict rule; true when it was stored
  std::string take_reply_db_id();

  shared::Scheduler& scheduler_;
  std::vector<Snapshot::Entry> entries_;  // by change number
  std::set<std::string, std::less<>> tokens_;
  std::vector<std::string> request_lines_;
  std::string counted_code_;  // the code wrong_count_ counts against
  int32_t wrong_count_ = 0;
  int32_t fail_count_ = 0;
  int32_t fail_status_ = 0;
  bool is_next_reply_lost_ = false;
  uint64_t db_id_count_ = 0;
  uint64_t token_count_ = 0;
  int64_t device_count_ = 0;
  std::string db_id_;
};

}  // namespace demo
