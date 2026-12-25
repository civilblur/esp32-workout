// make_routines_view: see app/ui/routines_view_copy.h.
#include "app/ui/routines_view_copy.h"

#include <algorithm>
#include <initializer_list>
#include <string_view>
#include <utility>

#include "copy/copy.h"
#include "copy/time_text.h"
#include "history/model/training_days.h"
#include "routines/model/routine.h"
#include "session/model/session_rules.h"

namespace app::ui {
namespace {

using copy::CopyId;
using exercises::MuscleGroup;
using routines::Routine;

std::string get_word(CopyId id) { return std::string(copy::get_copy(id, copy::Language::en)); }

std::string format_word(CopyId id, std::initializer_list<std::string> values) {
  std::vector<std::string_view> views(values.begin(), values.end());
  return copy::format_copy(id, copy::Language::en, views);
}

}  // namespace

std::string get_type_words(const std::string& type) {
  constexpr std::pair<std::string_view, CopyId> kTypes[] = {
      {"full_body", CopyId::type_full_body}, {"push", CopyId::type_push},   {"pull", CopyId::type_pull},
      {"legs", CopyId::type_legs},           {"upper", CopyId::type_upper}, {"lower", CopyId::type_lower}};
  for (const auto& [key, id] : kTypes) {
    if (type == key) return get_word(id);
  }
  return type;
}

namespace {

// The routines in the rotation that still show, each once.
std::vector<const Routine*> get_rotation(const history::TrainingState& state) {
  std::vector<const Routine*> rotation;
  for (const journal::RecordId& id : state.rotation.routine_ids) {
    const Routine* routine = state.find_routine(id);
    if (routine != nullptr && !routine->is_hidden && std::ranges::find(rotation, routine) == rotation.end()) {
      rotation.push_back(routine);
    }
  }
  return rotation;
}

// The variant's tag; without variants the routine's short name, else its name.
std::string get_tag(const Routine& routine, int32_t variant_index) {
  std::string tag = routines::get_variant_tag(routine, variant_index);
  if (!tag.empty()) return tag;
  return routine.short_name.empty() ? routine.name : routine.short_name;
}

// One round per variant of the routine with the most (at least one); a routine with fewer starts over. A routine
// without an exercise to show is never suggested, so it has no tag here.
void set_rotation_tags(routines::ui::RoutinesView& view, const history::TrainingState& state,
                       std::vector<const Routine*> rotation,
                       const std::optional<suggestion::Suggestion>& suggestion) {
  std::erase_if(rotation, [&](const Routine* routine) { return !suggestion::is_startable(state, *routine); });
  size_t rounds = 1;
  for (const Routine* routine : rotation) rounds = std::max(rounds, routine->variants.size());
  for (size_t round = 0; round < rounds; ++round) {
    for (const Routine* routine : rotation) {
      const size_t count = routine->variants.size();
      const int32_t variant = count == 0 ? -1 : static_cast<int32_t>(round % count);
      if (view.next_tag_index < 0 && suggestion && suggestion->routine_id == routine->id &&
          suggestion->variant_index == variant) {
        view.next_tag_index = static_cast<int32_t>(view.rotation_tags.size());
      }
      view.rotation_tags.push_back(get_tag(*routine, variant));
    }
  }
}

// A format whose {0} is the type, without the type's place and its separator when the routine has none.
std::string format_after_type(CopyId id, const std::string& type, const std::string& tags) {
  std::string words = format_word(id, {type, tags});
  constexpr std::string_view kSeparator = " · ";
  if (type.empty() && words.starts_with(kSeparator)) words.erase(0, kSeparator.size());
  return words;
}

std::string make_detail(const Routine& routine) {
  const std::string type = get_type_words(routine.type);
  if (routine.variants.empty()) return format_after_type(CopyId::no_variants, type, {});
  std::string tags;
  for (size_t index = 0; index < routine.variants.size(); ++index) {
    if (index > 0) tags += ", ";
    tags += routines::get_variant_tag(routine, static_cast<int32_t>(index));
  }
  return format_after_type(CopyId::variants_list, type, tags);
}

std::string make_last_done(const history::TrainingState& state, const Routine& routine, const calendar::Date& today) {
  const session::Session* last = nullptr;
  int32_t last_day = 0;
  for (const session::Session& session : state.sessions) {
    if (session.routine_id != routine.id || !history::is_session_counted(state, session)) continue;
    const int32_t day = calendar::to_day_number(session::get_session_day(session));
    if (last != nullptr && (day < last_day || (day == last_day && session.started_at_ms <= last->started_at_ms))) {
      continue;
    }
    last = &session;
    last_day = day;
  }
  if (last == nullptr) return get_word(CopyId::never);
  const std::string ago = copy::to_days_ago_text(history::count_days_since(last_day, today));
  const std::string tag = routines::get_variant_tag(routine, last->variant_index);
  return tag.empty() ? ago : ago + " · " + tag;
}

// What any of the routine's sessions trains: the entries' and every variant's.
void set_muscles(routines::ui::RoutineRow& row, const history::TrainingState& state, const Routine& routine) {
  std::vector<MuscleGroup> secondary;
  const auto add = [](std::vector<MuscleGroup>& groups, MuscleGroup group) {
    if (std::ranges::find(groups, group) == groups.end()) groups.push_back(group);
  };
  const auto add_entries = [&](const std::vector<routines::RoutineEntry>& entries) {
    for (const routines::RoutineEntry& entry : entries) {
      const exercises::Exercise* exercise = state.find_exercise(entry.exercise_id);
      if (exercise == nullptr || exercise->is_hidden) continue;
      add(row.primary, exercise->primary);
      for (const MuscleGroup group : exercise->secondary) add(secondary, group);
    }
  };
  add_entries(routine.entries);
  for (const auto& variant : routine.variants) add_entries(variant);
  for (const MuscleGroup group : secondary) {
    if (std::ranges::find(row.primary, group) == row.primary.end()) row.secondary.push_back(group);
  }
}

}  // namespace

routines::ui::RoutinesView make_routines_view(const history::TrainingState& state,
                                              const std::optional<suggestion::Suggestion>& suggestion,
                                              calendar::Date today) {
  routines::ui::RoutinesView view;
  std::vector<const Routine*> shown = get_rotation(state);
  set_rotation_tags(view, state, shown, suggestion);

  const size_t in_rotation = shown.size();
  for (const Routine& routine : state.routines) {
    if (!routine.is_hidden && std::ranges::find(shown, &routine) == shown.end()) shown.push_back(&routine);
  }
  std::ranges::stable_sort(shown.begin() + static_cast<std::ptrdiff_t>(in_rotation), shown.end(), {},
                           [](const Routine* routine) -> const std::string& { return routine->name; });

  for (const Routine* routine : shown) {
    routines::ui::RoutineRow row;
    row.id = routine->id;
    row.name = routine->name;
    if (suggestion && suggestion->routine_id == routine->id) {
      // Without a variant or a short name the tag would be the name beside it: "Next" alone.
      const bool is_named = suggestion->variant_index < 0 && routine->short_name.empty();
      row.next_tag = is_named ? get_word(CopyId::next)
                              : format_word(CopyId::next_tag, {get_tag(*routine, suggestion->variant_index)});
    }
    row.detail = make_detail(*routine);
    row.last_done = make_last_done(state, *routine, today);
    set_muscles(row, state, *routine);
    view.rows.push_back(std::move(row));
  }
  return view;
}

}  // namespace app::ui
