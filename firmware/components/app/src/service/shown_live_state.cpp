#include "app/service/shown_live_state.h"

#include <algorithm>
#include <map>
#include <ranges>
#include <tuple>
#include <utility>

#include "app/model/running_rest.h"
#include "routines/model/routine.h"
#include "session/model/rest_timer.h"
#include "session/model/session_record.h"
#include "session/model/session_rules.h"

namespace app {
namespace {


bool is_later(int64_t a_ms, const journal::RecordId& a_id, int64_t b_ms, const journal::RecordId& b_id) {
  return std::tie(a_ms, a_id) > std::tie(b_ms, b_id);
}

bool is_in_group(const session::LiveState::Session& live, const journal::RecordId& session_id) {
  return session_id == live.id || std::ranges::find(live.twins, session_id) != live.twins.end();
}

// L5 again for the shown session, with the board's records for the counts (spec: "the device's records").
// `extra`: an own set the board's records hold but cannot count yet (its session not pulled): counted too.
void work_out_next(session::LiveState::Session& shown, const history::TrainingState& state, int64_t now_ms,
                   const session::LoggedSet* extra = nullptr) {
  const int64_t latest = now_ms + session::kFutureSlackMs;
  std::map<journal::RecordId, int32_t> done;
  bool is_extra_counted = false;
  for (const session::LoggedSet& set : state.sets) {
    if (set.logged_at_ms > latest || !is_in_group(shown, set.session_id) || !history::is_set_counted(state, set)) {
      continue;
    }
    if (extra != nullptr && set.id == extra->id) is_extra_counted = true;
    ++done[set.exercise_id];
  }
  if (extra != nullptr && !is_extra_counted && !extra->is_hidden) ++done[extra->exercise_id];
  const auto done_of = [&done](const journal::RecordId& id) {
    const auto found = done.find(id);
    return found != done.end() ? found->second : 0;
  };
  const routines::Routine* routine = shown.routine_id ? state.find_routine(*shown.routine_id) : nullptr;
  if (routine != nullptr) {
    std::vector<session::NextRow> rows;
    for (const routines::SessionItem& item : routines::get_session_items(*routine, shown.variant_index)) {
      const exercises::Exercise* exercise = state.find_exercise(item.entry.exercise_id);
      rows.push_back({.exercise_id = item.entry.exercise_id,
                      .done = done_of(item.entry.exercise_id),
                      .sets = item.entry.sets,
                      .is_hidden = exercise == nullptr || exercise->is_hidden});
    }
    shown.next_exercise_id = session::find_next_exercise(rows, shown.last_exercise_id);
  } else if (!shown.routine_id) {
    shown.next_exercise_id = shown.last_exercise_id;
  }  // a routine not here yet: the server's next stays
  if (shown.next_exercise_id) shown.next_set_no = done_of(*shown.next_exercise_id) + 1;
}

}  // namespace

void ShownLiveState::on_live(session::LiveState server) {
  if (!ports_.get_db_id || server.db_id != ports_.get_db_id()) {
    unmatched_ = std::move(server);
    return;
  }
  unmatched_.reset();
  if (ports_.is_pushing && ports_.is_pushing()) return hold(std::move(server));
  take(std::move(server));
}

// The limit counts from the hold's first message: a stream that goes on during a slow push still shows within it.
void ShownLiveState::hold(session::LiveState server) {
  const bool is_new_hold = !held_;
  held_ = std::move(server);
  if (!is_new_hold || !ports_.post_delayed) return;
  ++hold_number_;  // an earlier hold's limit job (that hold ended) does nothing
  ports_.post_delayed(kMaxHoldMs, [this, alive = std::weak_ptr<bool>(alive_), number = hold_number_] {
    if (alive.expired() || !*alive.lock() || number != hold_number_ || !held_) return;
    take(*std::exchange(held_, std::nullopt));
  });
}

void ShownLiveState::take(session::LiveState server) {
  held_.reset();
  live_ = std::move(server);
  drop_covered();
  tell();
}

// The batch in flight when it came is answered (and tagged): it holds none of a later batch's records.
void ShownLiveState::on_push_ended() {
  if (held_) take(*std::exchange(held_, std::nullopt));
}

void ShownLiveState::on_marks_written() {
  if (unmatched_ && ports_.get_db_id && unmatched_->db_id == ports_.get_db_id()) {
    on_live(*std::exchange(unmatched_, std::nullopt));  // the marks name it now
  }
}

void ShownLiveState::on_channel(bool is_open) {
  is_open_ = is_open;
  if (!is_open) {
    live_.reset();  // at the next open the server sends the state again
    held_.reset();
    unmatched_.reset();
  }
  tell();
}

void ShownLiveState::on_confirmed(int64_t change_no, bool is_outbox_empty) {
  (void)is_outbox_empty;  // the ack says which records it covers
  if (change_no == 0) {
    // Another database: everything goes again; nothing it confirmed counts.
    for (Pending& pending : pending_) pending.reply_change_no = 0;
    tell();
    return;
  }
  const uint64_t acked_seq = ports_.get_acked_seq ? ports_.get_acked_seq() : 0;
  for (Pending& pending : pending_) {
    if (pending.reply_change_no == 0 && pending.record.seq != 0 && pending.record.seq <= acked_seq) {
      pending.reply_change_no = change_no;
    }
  }
  // Without a stream (offline) the acked ones are in the board's records: kept no longer. While it is open they wait
  // for the live message that covers them, also before its first one (a reconnect's push may land first).
  if (!is_open_) std::erase_if(pending_, [](const Pending& pending) { return pending.reply_change_no != 0; });
  drop_covered();
  tell();
}

void ShownLiveState::on_own_records(const std::vector<journal::Record>& written) {
  for (const journal::Record& record : written) {
    if (record.kind != journal::RecordKind::set && record.kind != journal::RecordKind::rest_change &&
        record.kind != journal::RecordKind::session) {
      continue;
    }
    pending_.push_back({record, 0});
  }
  if (pending_.size() > kMaxPending) pending_.erase(pending_.begin(), pending_.end() - kMaxPending);
  tell();
}

void ShownLiveState::drop_covered() {
  if (!live_) return;
  const int64_t covered = live_->change_no;
  std::erase_if(pending_, [covered](const Pending& pending) {
    return pending.reply_change_no != 0 && pending.reply_change_no <= covered;
  });
}

void ShownLiveState::tell() {
  if (on_changed) on_changed();
}

void ShownLiveState::on_unpaired() {
  is_open_ = false;
  live_.reset();
  held_.reset();
  unmatched_.reset();
  tell();
}

bool ShownLiveState::is_online() const {
  if (ports_.is_paired && !ports_.is_paired()) return false;
  return is_open_ && live_ && ports_.get_db_id && live_->db_id == ports_.get_db_id();
}

const session::LiveState& ShownLiveState::get(const history::TrainingState& state, int64_t now_ms) {
  shown_ = is_online() ? predict(state, now_ms) : decide_live_state(state, now_ms);
  return shown_;
}

session::LiveState ShownLiveState::predict(const history::TrainingState& state, int64_t now_ms) const {
  session::LiveState shown = *live_;
  if (shown.session && now_ms >= shown.session->ends_at_ms) shown.session.reset();  // L7, by the board's clock
  const auto own_decision = [&] {
    session::LiveState own = decide_live_state(state, now_ms);
    own.db_id = shown.db_id;
    own.change_no = shown.change_no;
    return own;
  };

  // The newest version of each pending record (a set and its undo are two versions of one id).
  std::vector<session::LoggedSet> sets;
  std::vector<session::RestChange> changes;
  std::vector<session::Session> sessions;
  const auto keep_newest = [](auto& list, auto value) {
    const auto same = std::ranges::find_if(list, [&](const auto& held) { return held.id == value.id; });
    if (same != list.end()) {
      *same = std::move(value);
    } else {
      list.push_back(std::move(value));
    }
  };
  for (const Pending& pending : pending_) {
    switch (pending.record.kind) {
      case journal::RecordKind::set:
        if (auto set = session::decode_set(pending.record)) keep_newest(sets, std::move(*set));
        break;
      case journal::RecordKind::rest_change:
        if (auto change = session::decode_rest_change(pending.record)) keep_newest(changes, std::move(*change));
        break;
      case journal::RecordKind::session:
        if (auto session = session::decode_session(pending.record)) keep_newest(sessions, std::move(*session));
        break;
      default:
        break;
    }
  }
  std::erase_if(changes, [](const session::RestChange& change) { return change.is_hidden; });

  // An undo of the shown last set: the board's own decision, with the undo, until it is confirmed.
  if (shown.session && std::ranges::any_of(sets, [&](const session::LoggedSet& set) {
        return set.is_hidden && set.id == shown.session->last_set_id;
      })) {
    return own_decision();
  }

  // A pending own set later (L2) than the shown last set: last set, rest and next for it (the board's records hold it
  // and its rest changes); a set that started another routine's session: that session.
  const session::LoggedSet* newest = nullptr;
  for (const session::LoggedSet& set : sets) {
    if (set.is_hidden) continue;
    if (newest == nullptr || is_later(set.logged_at_ms, set.id, newest->logged_at_ms, newest->id)) newest = &set;
  }
  if (newest != nullptr && newest->logged_at_ms <= now_ms + session::kFutureSlackMs &&
      (!shown.session || is_later(newest->logged_at_ms, newest->id, shown.session->last_logged_at_ms,
                                  shown.session->last_set_id))) {
    if (!shown.session || !is_in_group(*shown.session, newest->session_id)) {
      const session::LiveState own = own_decision();
      if (own.session) shown.session = own.session;
      return shown;
    }
    // A set of the shown session or a twin (which the board may not have pulled: a canonical session of another
    // device's): last set, rest (L3) and next from the set itself, at once.
    session::LiveState::Session& out = *shown.session;
    out.last_set_id = newest->id;
    out.last_exercise_id = newest->exercise_id;
    out.last_logged_at_ms = newest->logged_at_ms;
    out.ends_at_ms = newest->logged_at_ms + history::get_session_gap_ms(state.settings);
    const routines::Routine* routine = out.routine_id ? state.find_routine(*out.routine_id) : nullptr;
    const int32_t rest_s = get_rest_s(state, routine, out.variant_index, newest->exercise_id);
    std::vector<session::RestChange> rest_changes;
    for (const session::RestChange& change : state.find_rest_changes(newest->id)) {
      if (!change.is_hidden) keep_newest(rest_changes, change);
    }
    for (const session::RestChange& change : changes) {
      if (change.set_id == newest->id) keep_newest(rest_changes, change);
    }
    const session::Session* own_session = state.find_session(newest->session_id);
    const int64_t end_ms = session::get_rest_end_ms(own_session != nullptr ? own_session->rest : std::nullopt,
                                                    rest_changes, *newest, rest_s);
    if (end_ms > newest->logged_at_ms) {
      out.rest_set_id = newest->id;
      out.rest_ends_at_ms = end_ms;
      out.rest_total_ms = end_ms - newest->logged_at_ms;
    } else {
      out.rest_set_id.reset();
      out.rest_ends_at_ms = 0;
      out.rest_total_ms = 0;
    }
    work_out_next(out, state, now_ms, &*newest);
    return shown;
  }
  if (!shown.session) return shown;
  session::LiveState::Session& out = *shown.session;

  // A pending variant write on the shown session; a pending set earlier than the last set, or an undo of another set:
  // the counts change, so next again.
  bool is_next_stale = false;
  for (const session::Session& session : sessions) {
    if (session.id == out.id && session.variant_index != out.variant_index) {
      out.variant_index = session.variant_index;
      is_next_stale = true;
    }
  }
  for (const session::LoggedSet& set : sets) {
    if (is_in_group(out, set.session_id) && set.id != out.last_set_id) is_next_stale = true;
  }
  if (is_next_stale) work_out_next(out, state, now_ms);

  // A pending +1 MIN for the shown rest's set (or the last set, when the server shows no rest yet).
  const journal::RecordId rest_set = out.rest_set_id.value_or(out.last_set_id);
  for (const session::RestChange& change : changes) {
    if (change.set_id != rest_set) continue;
    const int64_t add_ms = std::clamp(change.add_ms, session::kMinAddMs, session::kMaxAddMs);
    if (!out.rest_set_id) {
      out.rest_set_id = rest_set;
      out.rest_ends_at_ms = out.last_logged_at_ms;
      out.rest_total_ms = 0;
    }
    out.rest_ends_at_ms += add_ms;
    out.rest_total_ms += add_ms;
  }
  return shown;
}

std::optional<RestTarget> find_rest_target(const session::LiveState& shown) {
  if (!shown.session || !shown.session->rest_set_id) return std::nullopt;
  return RestTarget{shown.session->id, *shown.session->rest_set_id};
}

std::optional<journal::RecordId> find_join_session(const session::LiveState& shown,
                                                   const history::TrainingState& state,
                                                   const std::optional<journal::RecordId>& routine_id,
                                                   int64_t now_ms) {
  // That routine's running session on the board: the session of its newest counted set within the gap.
  std::optional<journal::RecordId> running_of_routine;
  const int64_t gap_ms = history::get_session_gap_ms(state.settings);
  for (const session::LoggedSet& set : std::views::reverse(state.sets)) {
    if (now_ms - set.logged_at_ms >= gap_ms) break;
    if (set.logged_at_ms > now_ms + session::kFutureSlackMs || !history::is_set_counted(state, set)) continue;
    const session::Session* session = state.find_session(set.session_id);
    if (session != nullptr && session->routine_id == routine_id) {
      running_of_routine = session->id;
      break;
    }
  }
  return session::find_session_to_join(shown.session, running_of_routine, routine_id);
}

}  // namespace app
