#pragma once
// The live session state the board shows (spec "Devices: the server's state plus their own pending taps"): online,
// the server's `live` message with this board's pending own writes on top; offline, its own decision (L1-L7 over its
// records). Taps act on what is shown: `+1 MIN` names the shown rest's set, LOG SET joins the shown session when the
// routine matches. Main loop only. Pure.
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "history/model/training_state.h"
#include "journal/model/record.h"
#include "session/model/live_state.h"

namespace app {

struct ShownLiveStatePorts {
  std::function<std::string()> get_db_id;   // the paired database's (the sync marks'); a live message of another is
                                            // ignored
  std::function<uint64_t()> get_acked_seq;  // the sync's ack: own records up to it are on the server
  std::function<bool()> is_paired;          // a current pairing (token and address); none: taken as paired
  std::function<bool()> is_pushing;         // a push is in flight (its reply not handled yet); none: never
  // Runs `job` on the main loop after `delay_ms` (a held live message's limit); none: a hold waits for the push.
  std::function<void(uint32_t delay_ms, std::function<void()> job)> post_delayed;
};

class ShownLiveState {
 public:
  // Pending own writes kept at most (the oldest go first); a session's taps are far fewer.
  static constexpr size_t kMaxPending = 256;
  // A live message held for a push is taken after this even while the push waits (a slow POST, the stream going on):
  // at worst an own +1 MIN counts twice until the next message.
  static constexpr uint32_t kMaxHoldMs = 2'000;

  explicit ShownLiveState(ShownLiveStatePorts ports) : ports_(std::move(ports)) {}
  ~ShownLiveState() { *alive_ = false; }
  ShownLiveState(const ShownLiveState&) = delete;
  ShownLiveState& operator=(const ShownLiveState&) = delete;

  // Of another database than the sync marks': kept, and taken once the marks name its db_id (on_marks_written: after a
  // pairing or a database change the marks lag the stream). While a push is in flight: held until its reply is handled
  // (on_push_ended), so a write it already holds is not counted again on top, or kMaxHoldMs at most.
  void on_live(session::LiveState server);
  void on_push_ended();
  void on_marks_written();  // the sync wrote its marks (SyncService::on_marks_written): their db_id may be new
  void on_channel(bool is_open);            // the stream; closed: offline until the next live message
  void on_unpaired();                       // pairing lost, a new token or address: the server's state is dropped
  // An acked push's reply change number (0: the database changed, nothing confirmed).
  void on_confirmed(int64_t change_no, bool is_outbox_empty);
  // The store's own records as written (TrainingStore::on_own_records): pending until a live message covers them.
  void on_own_records(const std::vector<journal::Record>& written);

  // Online: the live state with the pending own writes on top; offline: decide_live_state. Changes nothing but the
  // copy it returns.
  const session::LiveState& get(const history::TrainingState& state, int64_t now_ms);
  bool is_online() const;
  size_t get_pending_count() const { return pending_.size(); }

  std::function<void()> on_changed;  // the shown state may have changed: redraw

 private:
  struct Pending {
    journal::Record record;
    int64_t reply_change_no = 0;  // 0: not acked yet
  };
  void take(session::LiveState server);
  void hold(session::LiveState server);
  void drop_covered();
  void tell();
  session::LiveState predict(const history::TrainingState& state, int64_t now_ms) const;

  ShownLiveStatePorts ports_;
  std::optional<session::LiveState> live_;
  std::optional<session::LiveState> held_;       // came during a push
  uint32_t hold_number_ = 0;                      // the newest hold's: an older hold's limit job does nothing
  std::optional<session::LiveState> unmatched_;  // of a database the marks don't name yet
  bool is_open_ = false;
  std::vector<Pending> pending_;
  session::LiveState shown_;
  std::shared_ptr<bool> alive_ = std::make_shared<bool>(true);
};

// What +1 MIN names on the shown state: the rest's session and set; none without a rest on screen.
struct RestTarget {
  journal::RecordId session_id;
  journal::RecordId set_id;
};
std::optional<RestTarget> find_rest_target(const session::LiveState& shown);

// L1's joining for LOG SET of `routine_id` (none: no routine): the shown session when its routine matches, else that
// routine's own running session (the board's records), else none (a new session).
std::optional<journal::RecordId> find_join_session(const session::LiveState& shown,
                                                   const history::TrainingState& state,
                                                   const std::optional<journal::RecordId>& routine_id,
                                                   int64_t now_ms);

}  // namespace app
