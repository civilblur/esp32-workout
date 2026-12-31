#include "history/service/training_store.h"

#include <algorithm>
#include <cstddef>
#include <iterator>
#include <optional>
#include <tuple>
#include <utility>

#include "exercises/model/exercise_record.h"
#include "journal/model/seed_records.h"
#include "routines/model/routine_record.h"
#include "session/model/session_record.h"

namespace history {
namespace {


// L2: by logged_at_ms, then id, on every device alike (a seq is only the writer's own).
bool is_logged_before(const session::LoggedSet& a, const session::LoggedSet& b) {
  return std::tie(a.logged_at_ms, a.id) < std::tie(b.logged_at_ms, b.id);
}

// Over the version with its id, found through the id index (boot replays every record: no scan of every list).
bool put_rest_change(history::TrainingState& state, shared::Result<session::RestChange> change) {
  if (!change) return false;
  if (const auto listed = state.rest_change_sets.find(change->id); listed != state.rest_change_sets.end()) {
    if (const auto old = state.rest_changes.find(listed->second); old != state.rest_changes.end()) {
      std::erase_if(old->second, [&](const session::RestChange& kept) { return kept.id == change->id; });
      if (old->second.empty()) state.rest_changes.erase(old);
    }
  }
  state.rest_change_sets[change->id] = change->set_id;
  state.rest_changes[change->set_id].push_back(std::move(*change));
  return true;
}

// Puts a decoded value over the one with its id, or at the end.
template <class T>
bool put(std::vector<T>& values, shared::Result<T> value) {
  if (!value) return false;
  const auto found = std::ranges::find(values, value->id, &T::id);
  if (found == values.end()) {
    values.push_back(std::move(*value));
  } else {
    *found = std::move(*value);
  }
  return true;
}

// The same for the records there is one of.
template <class T>
bool put(T& kept, shared::Result<T> value) {
  if (!value) return false;
  kept = std::move(*value);
  return true;
}

// The kinds kept as records. Their slice decodes them when it reads them, so any data object is kept here.
bool put_trigger(std::vector<journal::Record>& triggers, const journal::Record& record) {
  return put(triggers, shared::Result<journal::Record>{record});
}

bool put_ha_settings(std::optional<journal::Record>& kept, const journal::Record& record) {
  if (!kept || kept->id == record.id || journal::is_newer(record, *kept)) kept = record;
  return true;
}

// apply_data's check, without applying.
bool can_decode(const journal::Record& record) {
  switch (record.kind) {
    case journal::RecordKind::exercise:
      return exercises::decode_exercise(record).has_value();
    case journal::RecordKind::routine:
      return routines::decode_routine(record).has_value();
    case journal::RecordKind::rotation:
      return routines::decode_rotation(record).has_value();
    case journal::RecordKind::settings:
      return decode_settings(record).has_value();
    case journal::RecordKind::weight_plate:
      return session::decode_weight_plate(record).has_value();
    case journal::RecordKind::handle:
      return session::decode_handle(record).has_value();
    case journal::RecordKind::session:
      return session::decode_session(record).has_value();
    case journal::RecordKind::set:
      return session::decode_set(record).has_value();
    case journal::RecordKind::rest_change:
      return session::decode_rest_change(record).has_value();
    case journal::RecordKind::ha_settings:
    case journal::RecordKind::trigger:
      return true;
    case journal::RecordKind::other:
      break;
  }
  return false;
}

}  // namespace

TrainingStore::TrainingStore(journal::JournalWriter& writer) : writer_(writer) {}

bool TrainingStore::is_newer_than_kept(const journal::Record& record) const {
  const auto kept = versions_.find(record.id);
  if (kept == versions_.end()) return true;
  journal::Record old;  // the parts of the kept version the conflict rule reads
  old.changed_at_ms = kept->second.changed_at_ms;
  old.is_approx = kept->second.is_approx;
  old.writer = kept->second.writer;
  return journal::is_newer(record, old);
}

void TrainingStore::apply(const journal::Record& record) {
  if (record.kind == journal::RecordKind::other) {
    ++ignored_count_;
    return;
  }
  if (!is_newer_than_kept(record)) return;
  const auto kept = versions_.find(record.id);
  // A set that is new here needs no search for an earlier version: the replay stays linear in the sets.
  if (record.kind == journal::RecordKind::set && kept != versions_.end()) {
    const auto found = std::find_if(state_.sets.rbegin(), state_.sets.rend(),
                                    [&](const session::LoggedSet& set) { return set.id == record.id; });
    if (found != state_.sets.rend() && session::decode_set(record)) state_.sets.erase(std::next(found).base());
  }
  if (!apply_data(record)) {
    ++ignored_count_;
    return;
  }
  versions_[record.id] = {record.changed_at_ms, record.is_approx, record.writer};
}

bool TrainingStore::apply_data(const journal::Record& record) {
  switch (record.kind) {
    case journal::RecordKind::exercise:
      return put(state_.exercises, exercises::decode_exercise(record));
    case journal::RecordKind::routine:
      return put(state_.routines, routines::decode_routine(record));
    case journal::RecordKind::rotation:
      return put(state_.rotation, routines::decode_rotation(record));
    case journal::RecordKind::settings:
      return put(state_.settings, decode_settings(record));
    case journal::RecordKind::weight_plate:
      return put(state_.plates, session::decode_weight_plate(record));
    case journal::RecordKind::handle:
      return put(state_.handles, session::decode_handle(record));
    case journal::RecordKind::session:
      return put(state_.sessions, session::decode_session(record));
    case journal::RecordKind::set: {
      auto set = session::decode_set(record);
      if (!set) return false;
      put_set(std::move(*set));
      return true;
    }
    case journal::RecordKind::rest_change:
      return put_rest_change(state_, session::decode_rest_change(record));
    case journal::RecordKind::ha_settings:
      return put_ha_settings(state_.ha_settings, record);
    case journal::RecordKind::trigger:
      return put_trigger(state_.triggers, record);
    case journal::RecordKind::other:
      break;
  }
  return false;
}

// `set` is not in the list. Before finish_load the order is the replay's.
void TrainingStore::put_set(session::LoggedSet set) {
  const auto at = is_loaded_ ? std::upper_bound(state_.sets.begin(), state_.sets.end(), set, is_logged_before)
                             : state_.sets.end();
  state_.sets.insert(at, std::move(set));
}

void TrainingStore::finish_load() {
  std::stable_sort(state_.sets.begin(), state_.sets.end(), is_logged_before);
  is_loaded_ = true;
}

void TrainingStore::log_set(const session::LogSetRequest& request, journal::RecordTime now,
                            std::function<void(shared::Result<session::LoggedSet>)> on_done) {
  if (is_writing()) {
    on_done(std::unexpected(shared::Error::busy));
    return;
  }
  const auto plan = session::plan_log_set(state_.sessions, state_.sets, request, now,
                                          get_session_gap_ms(state_.settings),
                                          [this] { return writer_.make_record_id(); });
  std::vector<journal::Record> records;
  if (plan.new_session) {
    records.push_back(journal::make_own_record(plan.new_session->id, journal::RecordKind::session, now, false,
                                  session::encode_session_data(*plan.new_session)));
  }
  records.push_back(
      journal::make_own_record(plan.set.id, journal::RecordKind::set, now, false, session::encode_set_data(plan.set)));
  write(std::move(records), journal::AppendKind::set,
        [on_done = std::move(on_done)](shared::Result<std::vector<journal::Record>> written) {
          if (!written) {
            on_done(std::unexpected(written.error()));
            return;
          }
          on_done(session::decode_set(written->back()));
        });
}

void TrainingStore::hide_set(const journal::RecordId& set_id, journal::RecordTime now, Done on_done) {
  if (is_writing()) {
    on_done(std::unexpected(shared::Error::busy));
    return;
  }
  const auto set = std::ranges::find(state_.sets, set_id, &session::LoggedSet::id);
  if (set == state_.sets.end()) {
    on_done(std::unexpected(shared::Error::not_found));
    return;
  }
  // The set's reserve, not an edit's: whoever can still log a set can still undo it.
  write({journal::make_own_record(set_id, journal::RecordKind::set, now, true, session::encode_set_data(*set))},
        journal::AppendKind::set, [on_done = std::move(on_done)](shared::Result<std::vector<journal::Record>> written) {
          on_done(written.transform([](const auto&) {}));
        });
}

void TrainingStore::set_session_variant(const journal::RecordId& session_id, int32_t variant_index,
                                        journal::RecordTime now, Done on_done) {
  rewrite_session(session_id, [&](session::Session& session) { session.variant_index = variant_index; }, now,
                  std::move(on_done));
}

void TrainingStore::add_rest_change(const journal::RecordId& session_id, const journal::RecordId& set_id,
                                    int32_t add_ms, journal::RecordTime now, Done on_done) {
  if (is_writing()) {
    on_done(std::unexpected(shared::Error::busy));
    return;
  }
  const session::RestChange change{
      .id = make_record_id(), .session_id = session_id, .set_id = set_id, .add_ms = add_ms};
  // The set's reserve, not an edit's: `+1 MIN` goes with the logging, as the undo does.
  write({journal::make_own_record(change.id, journal::RecordKind::rest_change, now, false,
                                  session::encode_rest_change_data(change))},
        journal::AppendKind::set, [on_done = std::move(on_done)](shared::Result<std::vector<journal::Record>> written) {
          on_done(written.transform([](const auto&) {}));
        });
}

void TrainingStore::rewrite_session(const journal::RecordId& session_id,
                                    const std::function<void(session::Session&)>& change, journal::RecordTime now,
                                    Done on_done) {
  if (is_writing()) {
    on_done(std::unexpected(shared::Error::busy));
    return;
  }
  const session::Session* found = state_.find_session(session_id);
  if (found == nullptr) {
    on_done(std::unexpected(shared::Error::not_found));
    return;
  }
  session::Session session = *found;
  change(session);
  // A deleted session that a later set brought back is written as not hidden: hidden with this newer time, it would
  // drop those sets again (R22).
  const bool is_hidden = !is_session_counted(state_, session);
  // The set's reserve, not an edit's: the switch and `+1 MIN` go with the logging, as the undo does.
  write({journal::make_own_record(session_id, journal::RecordKind::session, now, is_hidden,
                                  session::encode_session_data(session))},
        journal::AppendKind::set, [on_done = std::move(on_done)](shared::Result<std::vector<journal::Record>> written) {
          on_done(written.transform([](const auto&) {}));
        });
}

void TrainingStore::save(std::vector<journal::Record> records, Done on_done) {
  if (is_writing()) {
    on_done(std::unexpected(shared::Error::busy));
    return;
  }
  write(std::move(records), journal::AppendKind::edit,
        [on_done = std::move(on_done)](shared::Result<std::vector<journal::Record>> written) {
          on_done(written.transform([](const auto&) {}));
        });
}

void TrainingStore::store_pulled(std::vector<journal::Record> records,
                                 std::function<void(shared::Result<int32_t>)> on_done) {
  if (is_writing()) {
    on_done(std::unexpected(shared::Error::busy));
    return;
  }
  std::vector<journal::Record> newer;
  std::map<journal::RecordId, size_t> places;  // id → its place in `newer`
  for (journal::Record& record : records) {
    if (record.kind == journal::RecordKind::other || !can_decode(record)) {
      ++ignored_count_;
      continue;
    }
    if (!is_newer_than_kept(record)) continue;
    const auto place = places.find(record.id);
    if (place == places.end()) {
      places.emplace(record.id, newer.size());
      newer.push_back(std::move(record));
    } else if (journal::is_newer(record, newer[place->second])) {
      newer[place->second] = std::move(record);
    }
  }
  if (newer.empty()) {  // no journal job: it would take a queue slot and grey LOG
    on_done(0);
    return;
  }
  writer_.append(std::move(newer), journal::AppendKind::pulled,
                 [this, on_done = std::move(on_done)](shared::Result<std::vector<journal::Record>> written) {
                   if (!written) {
                     on_done(std::unexpected(written.error()));
                     return;
                   }
                   for (const journal::Record& record : *written) apply(record);
                   if (!written->empty() && on_changed) on_changed();
                   on_done(static_cast<int32_t>(written->size()));
                 });
}

void TrainingStore::stamp(std::vector<journal::Record>& records) const {
  std::map<journal::RecordId, int64_t> stamped;  // two versions of one record in one write stay in order
  for (journal::Record& record : records) {
    const auto earlier = stamped.find(record.id);
    const auto kept = versions_.find(record.id);
    if (earlier != stamped.end()) {
      record.changed_at_ms = std::max(record.changed_at_ms, earlier->second + 1);
    } else if (kept != versions_.end()) {
      record.changed_at_ms = std::max(record.changed_at_ms, kept->second.changed_at_ms + 1);
    }
    stamped[record.id] = record.changed_at_ms;
  }
}

void TrainingStore::write(std::vector<journal::Record> records, journal::AppendKind kind,
                          std::function<void(shared::Result<std::vector<journal::Record>>)> on_done) {
  stamp(records);
  writer_.append(std::move(records), kind,
                 [this, on_done = std::move(on_done)](shared::Result<std::vector<journal::Record>> written) {
                   if (written) {
                     for (const journal::Record& record : *written) apply(record);
                     if (on_changed) on_changed();
                     if (on_own_records) on_own_records(*written);
                     if (on_own_write) on_own_write();
                   }
                   on_done(std::move(written));
                 });
}

void load_seeds(TrainingStore& store) {
  for (const journal::Record& record : journal::get_seed_records()) store.apply(record);
}

}  // namespace history
