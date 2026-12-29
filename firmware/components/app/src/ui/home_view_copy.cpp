// make_home_view, make_pill_text: see app/ui/home_view_copy.h.
#include "app/ui/home_view_copy.h"

#include <algorithm>
#include <array>
#include <initializer_list>
#include <string_view>

#include "copy/copy.h"
#include "routines/model/routine.h"
#include "session/model/session_rules.h"

namespace app::ui {

copy::CopyId get_group_copy(exercises::MuscleGroup group) {
  switch (group) {
    case exercises::MuscleGroup::chest: return copy::CopyId::group_chest;
    case exercises::MuscleGroup::back: return copy::CopyId::group_back;
    case exercises::MuscleGroup::shoulders: return copy::CopyId::group_shoulders;
    case exercises::MuscleGroup::biceps: return copy::CopyId::group_biceps;
    case exercises::MuscleGroup::triceps: return copy::CopyId::group_triceps;
    case exercises::MuscleGroup::forearms: return copy::CopyId::group_forearms;
    case exercises::MuscleGroup::core: return copy::CopyId::group_core;
    case exercises::MuscleGroup::quads: return copy::CopyId::group_quads;
    case exercises::MuscleGroup::hamstrings: return copy::CopyId::group_hamstrings;
    case exercises::MuscleGroup::glutes: return copy::CopyId::group_glutes;
    case exercises::MuscleGroup::calves: return copy::CopyId::group_calves;
    case exercises::MuscleGroup::traps: return copy::CopyId::group_traps;
  }
  return copy::CopyId::group_chest;
}

namespace {

using copy::CopyId;

constexpr std::array<CopyId, 12> kMonths{CopyId::month_1, CopyId::month_2,  CopyId::month_3,  CopyId::month_4,
                                         CopyId::month_5, CopyId::month_6,  CopyId::month_7,  CopyId::month_8,
                                         CopyId::month_9, CopyId::month_10, CopyId::month_11, CopyId::month_12};

std::string get_word(CopyId id) { return std::string(copy::get_copy(id, copy::Language::en)); }

std::string format_word(CopyId id, std::initializer_list<std::string> values) {
  std::vector<std::string_view> views(values.begin(), values.end());
  return copy::format_copy(id, copy::Language::en, views);
}

// A group's name inside a sentence ("Back and biceps").
std::string to_lower(std::string words) {
  std::ranges::transform(words, words.begin(),
                         [](char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c; });
  return words;
}

// The reason with only the longest-rested group, for a bar too narrow for two; empty for any other reason.
std::string make_short_reason(const suggestion::Suggestion& suggestion) {
  if (suggestion.reason != suggestion::Reason::rested || suggestion.rested_groups.size() < 2) return {};
  return format_word(CopyId::reason_rested,
                     {get_word(get_group_copy(suggestion.rested_groups.front())), std::to_string(suggestion.rested_days)});
}

// Empty for Reason::none and the plain rotation (NEXT says it already): no reason line.
std::string make_reason(const suggestion::Suggestion& suggestion) {
  switch (suggestion.reason) {
    case suggestion::Reason::next_in_rotation: break;
    case suggestion::Reason::next_in_rotation_add_core: return get_word(CopyId::reason_rotation_core);
    case suggestion::Reason::not_done_yet: return get_word(CopyId::reason_new);
    case suggestion::Reason::core_due: return get_word(CopyId::reason_core);
    case suggestion::Reason::rested: {
      const auto& groups = suggestion.rested_groups;
      if (groups.empty()) break;
      const std::string days = std::to_string(suggestion.rested_days);
      const std::string first = get_word(get_group_copy(groups.front()));
      if (groups.size() == 1) return format_word(CopyId::reason_rested, {first, days});
      return format_word(CopyId::reason_rested_two, {first, to_lower(get_word(get_group_copy(groups[1]))), days});
    }
    case suggestion::Reason::none: break;
  }
  return {};
}

ui_kit::HeatMapSpec make_heat_spec(const std::vector<history::HeatMonth>& months) {
  ui_kit::HeatMapSpec spec;
  spec.row_labels = {get_word(CopyId::day_mon), "", get_word(CopyId::day_wed), "", get_word(CopyId::day_fri), "", ""};
  for (const history::HeatMonth& month : months) {
    ui_kit::HeatGroup group{.label = get_word(kMonths[static_cast<size_t>(month.month - 1)]), .columns = {}};
    for (const history::HeatWeek& week : month.weeks) {
      ui_kit::HeatColumn column{.cells = {}, .is_fulfilled = week.is_fulfilled};
      for (size_t day = 0; day < week.days.size(); ++day) {
        switch (week.days[day]) {
          case history::DayMark::empty: column.cells[day] = ui_kit::HeatCell::empty; break;
          case history::DayMark::trained: column.cells[day] = ui_kit::HeatCell::past; break;
          case history::DayMark::trained_this_week: column.cells[day] = ui_kit::HeatCell::current; break;
          case history::DayMark::future: column.cells[day] = ui_kit::HeatCell::future; break;
        }
      }
      group.columns.push_back(column);
    }
    spec.groups.push_back(std::move(group));
  }
  return spec;
}

history::ui::HomeNotice make_storage_notice(CopyId id) { return {get_word(CopyId::storage), get_word(id)}; }

// One warning: a storage problem first, else the reminder (what to do: LAST SESSION already shows the days, in the
// warning colour) or its heads-up.
std::optional<history::ui::HomeNotice> make_notice(const journal::JournalStatus& journal,
                                                   const reminder::ReminderView& reminder) {
  if (journal.state == journal::JournalState::unavailable) return make_storage_notice(CopyId::storage_unreadable);
  if (journal.state == journal::JournalState::read_only) return make_storage_notice(CopyId::home_storage_read_only);
  if (journal.total_bytes > 0) {
    if (journal.total_bytes - journal.used_bytes < journal::kSetReserveBytes) {
      return make_storage_notice(CopyId::storage_full);
    }
    const int64_t percent = journal.used_bytes * 100 / journal.total_bytes;
    if (percent >= journal::kWarnUsedPercent) {
      return history::ui::HomeNotice{get_word(CopyId::storage),
                                     format_word(CopyId::storage_used, {std::to_string(percent)})};
    }
  }
  switch (reminder.notice) {
    case reminder::Notice::heads_up:
      return history::ui::HomeNotice{get_word(CopyId::heads_up), make_reminder_line(reminder)};
    case reminder::Notice::reminder:
      return history::ui::HomeNotice{get_word(CopyId::reminder), make_reminder_line(reminder)};
    case reminder::Notice::none: break;
  }
  return std::nullopt;
}

// The routine's name and the variant's tag.
void set_routine(history::ui::HomeCard& card, const routines::Routine& routine, int32_t variant_index) {
  card.routine_name = routine.name;
  card.variant_tag = routines::get_variant_tag(routine, variant_index);
}

bool is_openable(const history::RunningSummary& running, const history::TrainingState& state) {
  const auto is_shown = [&state](const journal::RecordId& id) {
    const exercises::Exercise* exercise = state.find_exercise(id);
    return exercise != nullptr && !exercise->is_hidden;
  };
  // What the session screen would list: the running variant's exercises, else (the routine gone or emptied) the ones
  // the session logged.
  const routines::Routine* routine = running.routine_id ? state.find_routine(*running.routine_id) : nullptr;
  if (routine != nullptr && std::ranges::any_of(routines::get_session_items(*routine, running.variant_index),
                                                [&](const routines::SessionItem& item) {
                                                  return is_shown(item.entry.exercise_id);
                                                })) {
    return true;
  }
  return std::ranges::any_of(session::get_logged_exercise_ids(state.sets, running.session_id), is_shown);
}

history::ui::HomeCard make_running_card(const history::RunningSummary& running, const history::TrainingState& state) {
  history::ui::HomeCard card;
  card.label = get_word(CopyId::in_progress);
  const routines::Routine* routine = running.routine_id ? state.find_routine(*running.routine_id) : nullptr;
  if (routine != nullptr) {
    set_routine(card, *routine, running.variant_index);
  } else {
    card.routine_name = get_word(CopyId::back_to_session);  // the pill's words: it opens what the session logged
  }
  card.routine_id = running.routine_id;
  card.variant_index = running.variant_index;
  const std::string minutes = std::to_string(running.minutes_since_last_set);
  card.detail = running.set_count == 1
                    ? format_word(CopyId::running_detail_one, {minutes})
                    : format_word(CopyId::running_detail, {std::to_string(running.set_count), minutes});
  card.can_open = is_openable(running, state);
  return card;
}

history::ui::HomeCard make_next_card(const std::optional<suggestion::Suggestion>& suggestion,
                                     const history::TrainingState& state) {
  history::ui::HomeCard card;
  card.label = get_word(CopyId::next);
  const routines::Routine* routine = suggestion ? state.find_routine(suggestion->routine_id) : nullptr;
  if (routine == nullptr) {
    card.detail = get_word(CopyId::no_routines);
    return card;
  }
  set_routine(card, *routine, suggestion->variant_index);
  card.routine_id = suggestion->routine_id;
  card.variant_index = suggestion->variant_index;
  card.detail = make_reason(*suggestion);
  card.short_detail = make_short_reason(*suggestion);
  card.can_open = true;
  card.has_other = std::ranges::any_of(state.routines, [&](const routines::Routine& other) {
    return other.id != routine->id && !other.is_hidden && suggestion::is_startable(state, other);
  });
  return card;
}

}  // namespace

history::ui::HomeView make_home_view(const history::HomeSummary& summary,
                                     const std::optional<suggestion::Suggestion>& suggestion,
                                     const reminder::ReminderView& reminder, const journal::JournalStatus& journal,
                                     const history::TrainingState& state) {
  history::ui::HomeView view;
  view.week_label = get_word(CopyId::this_week);
  view.week_value = std::to_string(summary.this_week_count);
  view.week_unit = "/ " + std::to_string(summary.weekly_target);
  view.last_label = get_word(CopyId::last_session);
  view.has_last = summary.days_since_last.has_value();
  if (!view.has_last) {
    view.last_value = get_word(CopyId::none_yet);
  } else if (*summary.days_since_last == 0) {
    view.last_value = get_word(CopyId::today);
  } else {
    view.is_last_figure = true;
    view.last_value = std::to_string(*summary.days_since_last);
    view.last_unit = get_word(*summary.days_since_last == 1 ? CopyId::unit_day_ago : CopyId::unit_days_ago);
  }
  view.is_last_overdue = reminder.notice == reminder::Notice::reminder;
  view.notice = make_notice(journal, reminder);
  view.heat_map = make_heat_spec(summary.heat_map);
  view.card = summary.running ? make_running_card(*summary.running, state) : make_next_card(suggestion, state);
  view.card->is_enabled = journal.state == journal::JournalState::ok;
  return view;
}

std::string make_reminder_line(const reminder::ReminderView& reminder) {
  switch (reminder.notice) {
    case reminder::Notice::heads_up:
      return reminder.days_left <= 1 ? get_word(CopyId::heads_up_tomorrow)
                                     : format_word(CopyId::heads_up_days, {std::to_string(reminder.days_left)});
    case reminder::Notice::reminder: return get_word(CopyId::reminder_today);
    case reminder::Notice::none: break;
  }
  return {};
}

reminder::ui::TakeoverView make_takeover_view(const reminder::ReminderView& reminder) {
  return {.figure_label = get_word(CopyId::last_session),
          .days = std::to_string(reminder.days_since),
          .unit = get_word(reminder.days_since == 1 ? CopyId::unit_day_ago : CopyId::unit_days_ago),
          .is_overdue = reminder.notice == reminder::Notice::reminder,
          .kind = get_word(reminder.notice == reminder::Notice::reminder ? CopyId::reminder : CopyId::heads_up),
          .message = make_reminder_line(reminder),
          .dismiss = get_word(CopyId::dismiss)};
}

std::string get_home_view_key(const history::ui::HomeView& view) {
  std::string key;
  const auto add = [&key](const std::string& word) { key += word + '\n'; };
  for (const std::string* word : {&view.week_value, &view.week_unit, &view.last_value, &view.last_unit}) add(*word);
  key += view.is_last_overdue ? 'w' : '-';
  key += view.is_last_figure ? 'f' : '-';
  if (view.notice) add(view.notice->label + view.notice->text);
  for (const ui_kit::HeatGroup& group : view.heat_map.groups) {
    add(group.label);
    for (const ui_kit::HeatColumn& column : group.columns) {
      for (const ui_kit::HeatCell cell : column.cells) key += static_cast<char>('0' + static_cast<int>(cell));
      key += column.is_fulfilled ? 'f' : '-';
    }
  }
  if (view.card) {
    const history::ui::HomeCard& card = *view.card;
    for (const std::string* word : {&card.label, &card.routine_name, &card.variant_tag, &card.detail, &card.short_detail}) {
      add(*word);
    }
    // Two routines may say the same words.
    add(card.routine_id ? card.routine_id->to_hex() : std::string());
    add(std::to_string(card.variant_index));
    key += card.can_open ? 'c' : '-';
    key += card.has_other ? 'o' : '-';
    key += card.is_enabled ? 'e' : '-';
  }
  return key;
}

bool can_open_running(const history::HomeSummary& summary, const history::TrainingState& state) {
  return summary.running && is_openable(*summary.running, state);
}

std::string make_pill_text(const history::HomeSummary& summary, const history::TrainingState& state) {
  if (!summary.running) return {};
  const auto& routine_id = summary.running->routine_id;
  const routines::Routine* routine = routine_id ? state.find_routine(*routine_id) : nullptr;
  if (routine == nullptr) return get_word(CopyId::back_to_session);
  const std::string tag = routines::get_variant_tag(*routine, summary.running->variant_index);
  return tag.empty() ? routine->name : routine->name + " · " + tag;
}

}  // namespace app::ui
