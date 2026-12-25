#include "demo/demo_training.h"

#include <array>
#include <map>
#include <span>
#include <string_view>
#include <utility>
#include <vector>

#include "history/model/training_days.h"
#include "local_time/model/stockholm_time.h"
#include "session/model/session_record.h"
#include "session/model/session_rules.h"

namespace demo {
namespace {

// The Home mockup's weeks, oldest first: the trained days, '0' Monday.
constexpr std::array<std::string_view, 16> kWeeks{"0,3", "1,4", "0,3",   "3",   "1,5", "0,3", "1,4", "0,2,4",
                                                  "2,5", "",    "1,4",   "0,3", "1,5", "0,3", "1,4", "0"};
constexpr int32_t kYearWeeks = 50;  // 149 sessions up to Wednesday of the current week
constexpr int32_t kSetMinute = 18 * 60;
constexpr int32_t kWeightStepG = 500;
constexpr int64_t kMinuteMs = 60'000;
constexpr int64_t kRunningSetGapMs = 2 * kMinuteMs;

int32_t get_start_weight_g(exercises::Equipment equipment) {
  switch (equipment) {
    case exercises::Equipment::barbell: return 40'000;
    case exercises::Equipment::bodyweight: return 0;
    case exercises::Equipment::dumbbell:
    case exercises::Equipment::machine: break;
  }
  return 6'000;
}

journal::Record make_record(const journal::RecordId& id, journal::RecordKind kind, int64_t at_ms, std::string data) {
  journal::Record record;
  record.id = id;
  record.kind = kind;
  record.changed_at_ms = at_ms;
  record.data = std::move(data);
  return record;
}

// One session's records, written as one append and applied.
void write(journal::Journal& journal, history::TrainingStore& store, std::vector<journal::Record> records) {
  const auto written = journal.append(std::move(records), journal::AppendKind::set);
  if (!written) return;
  for (const journal::Record& record : *written) store.apply(record);
}

journal::Record make_session(journal::Journal& journal, const journal::RecordId& routine_id, int32_t variant_index,
                             int64_t started_ms) {
  session::Session session;
  session.id = journal.make_record_id();
  session.routine_id = routine_id;
  session.variant_index = variant_index;
  session.started_at_ms = started_ms;
  session.day = local_time::to_stockholm(started_ms / 1000).date;
  return make_record(session.id, journal::RecordKind::session, started_ms, session::encode_session_data(session));
}

journal::Record make_set(journal::Journal& journal, const journal::RecordId& session_id,
                         const routines::RoutineEntry& entry, int32_t set_number, int32_t weight_g,
                         int64_t logged_ms) {
  session::LoggedSet set;
  set.id = journal.make_record_id();
  set.session_id = session_id;
  set.exercise_id = entry.exercise_id;
  set.set_number = set_number;
  set.weight_g = weight_g;
  set.reps = entry.reps;
  set.logged_at_ms = logged_ms;
  return make_record(set.id, journal::RecordKind::set, logged_ms, session::encode_set_data(set));
}

}  // namespace

namespace {

// The days of the weeks, oldest first, the last one now_ms's.
std::vector<int32_t> get_days(std::span<const std::string_view> weeks, int64_t now_ms) {
  const calendar::Date today = local_time::to_stockholm(now_ms / 1000).date;
  const int32_t first_monday = history::get_week_start(today) - 7 * static_cast<int32_t>(weeks.size() - 1);
  std::vector<int32_t> days;
  for (size_t week = 0; week < weeks.size(); ++week) {
    for (const char c : weeks[week]) {
      if (c != ',') days.push_back(first_monday + 7 * static_cast<int32_t>(week) + (c - '0'));
    }
  }
  return days;
}

// A session of the rotation on each day, A1, B1, A2, B2 …
void fill_days(journal::Journal& journal, history::TrainingStore& store, std::span<const int32_t> days) {
  const std::vector<journal::RecordId> rotation = store.get_state().rotation.routine_ids;
  if (rotation.empty()) return;
  std::map<journal::RecordId, int32_t> session_counts;  // by exercise
  for (size_t index = 0; index < days.size(); ++index) {
    // A1, B1, A2, B2: the rotation's routines in turn, the variant moving on each round.
    const journal::RecordId& routine_id = rotation[index % rotation.size()];
    const routines::Routine* routine = store.get_state().find_routine(routine_id);
    if (routine == nullptr) return;
    const int32_t variant = routine->variants.empty()
                                ? -1
                                : static_cast<int32_t>(index / rotation.size() % routine->variants.size());
    const int64_t at_ms =
        local_time::from_stockholm(calendar::from_day_number(days[index]), kSetMinute, 0, 0) * 1000;
    std::vector<journal::Record> records{make_session(journal, routine_id, variant, at_ms)};
    const journal::RecordId session_id = records.front().id;
    for (const routines::SessionItem& item : routines::get_session_items(*routine, variant)) {
      const exercises::Exercise* exercise = store.get_state().find_exercise(item.entry.exercise_id);
      if (exercise == nullptr) continue;
      const int32_t rises = session_counts[exercise->id]++ / 2;
      const bool is_bodyweight = exercise->equipment == exercises::Equipment::bodyweight;
      const int32_t weight_g =
          get_start_weight_g(exercise->equipment) + (is_bodyweight ? 0 : rises * kWeightStepG);
      for (int32_t number = 1; number <= item.entry.sets; ++number) {
        records.push_back(make_set(journal, session_id, item.entry, number, weight_g, at_ms));
      }
    }
    write(journal, store, std::move(records));
  }
}

}  // namespace

void fill_demo_history(journal::Journal& journal, history::TrainingStore& store, int64_t now_ms,
                       std::optional<int32_t> last_session_days_ago) {
  std::vector<int32_t> days = get_days(kWeeks, now_ms);
  if (last_session_days_ago) {
    // The newest session moves there; the pattern's sessions from that day on give way, so time order holds.
    const int32_t day = calendar::to_day_number(local_time::to_stockholm(now_ms / 1000).date) - *last_session_days_ago;
    days.pop_back();
    std::erase_if(days, [day](int32_t other) { return other >= day; });
    days.push_back(day);
  }
  fill_days(journal, store, days);
}

void fill_demo_year(journal::Journal& journal, history::TrainingStore& store, int64_t now_ms) {
  std::array<std::string_view, kYearWeeks> weeks;
  weeks.fill("0,2,4");
  weeks.back() = "0,2";
  fill_days(journal, store, get_days(weeks, now_ms));
}

void start_demo_session(journal::Journal& journal, history::TrainingStore& store, int64_t now_ms, int32_t minutes_ago,
                        int32_t set_count) {
  const history::TrainingState& state = store.get_state();
  if (state.rotation.routine_ids.size() < 2 || set_count < 1) return;
  const routines::Routine* routine = state.find_routine(state.rotation.routine_ids[1]);
  if (routine == nullptr) return;
  constexpr int32_t kVariant = 0;
  const int64_t last_ms = now_ms - minutes_ago * kMinuteMs;
  const auto get_set_ms = [&](int32_t index) { return last_ms - (set_count - 1 - index) * kRunningSetGapMs; };

  std::vector<journal::Record> records{make_session(journal, routine->id, kVariant, get_set_ms(0))};
  const journal::RecordId session_id = records.front().id;
  int32_t index = 0;
  for (const routines::SessionItem& item : routines::get_session_items(*routine, kVariant)) {
    const exercises::Exercise* exercise = state.find_exercise(item.entry.exercise_id);
    if (exercise == nullptr) continue;
    for (int32_t number = 1; number <= item.entry.sets && index < set_count; ++number, ++index) {
      const session::SetPrefill prefill =
          session::get_prefill(state.sessions, state.sets, *exercise, &item.entry, session_id, number);
      const int32_t weight_g = prefill.weight_g > 0 ? prefill.weight_g : get_start_weight_g(exercise->equipment);
      records.push_back(make_set(journal, session_id, item.entry, number, weight_g, get_set_ms(index)));
    }
  }
  write(journal, store, std::move(records));
}

}  // namespace demo
