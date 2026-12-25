// StatsController: see stats_controller.h.
#include "stats_controller.h"

#include <algorithm>
#include <array>
#include <string>
#include <string_view>

#include "copy/copy.h"
#include "history/ui/stats_screen.h"
#include "local_time/model/stockholm_time.h"
#include "shared/service/store_guard.h"
#include "suggestion/model/suggestion.h"
#include "ui_kit/tokens.h"

namespace app::ui {
namespace {

using history::StatsRange;
using history::ui::StatsMode;

// NVS `app`: the choices as words, so a later firmware's new ones are never taken for these.
constexpr const char* kViewKey = "stats_view";
constexpr const char* kRangeKey = "stats_range";
constexpr const char* kExerciseKey = "stats_ex";
constexpr std::array<std::string_view, 2> kModeWords{"exercise", "muscles"};  // in StatsMode's order
constexpr std::array<std::string_view, 4> kRangeWords{"4w", "12w", "1y", "all"};  // in StatsRange's order

template <size_t count>
std::optional<int32_t> read_word(const shared::KvStore& store, const char* key,
                                 const std::array<std::string_view, count>& words) {
  const shared::Result<std::string> stored = store.read_string(key);
  if (!stored) return std::nullopt;
  const auto found = std::ranges::find(words, std::string_view(*stored));
  if (found == words.end()) return std::nullopt;
  return static_cast<int32_t>(found - words.begin());
}

}  // namespace

StatsController::StatsController(const AppPorts& ports) : ports_(ports) {
  if (const auto mode = read_word(ports_.store, kViewKey, kModeWords)) choice_.mode = static_cast<StatsMode>(*mode);
  if (const auto range = read_word(ports_.store, kRangeKey, kRangeWords)) {
    choice_.range = static_cast<StatsRange>(*range);
  }
  if (const shared::Result<std::string> id = ports_.store.read_string(kExerciseKey)) {
    choice_.exercise_id = journal::RecordId::parse_hex(*id);
  }
}

StatsController::~StatsController() { *alive_ = false; }

void StatsController::show(lv_obj_t* content) {
  content_ = content;
  if (content_ != nullptr) fill(make_view());
}

void StatsController::refresh() {
  if (content_ != nullptr && get_today_number() != shown_day_) rebuild();
}

int32_t StatsController::get_today_number() const {
  return calendar::to_day_number(local_time::to_stockholm(ports_.record_time().unix_ms / 1000).date);
}

history::ui::StatsView StatsController::make_view() {
  const history::TrainingState& state = ports_.training.get_state();
  const int64_t now_ms = ports_.record_time().unix_ms;
  const std::optional<suggestion::Suggestion> next = suggestion::suggest_next(state, now_ms);
  exercises_ = history::get_stats_exercises(state, next ? state.find_routine(next->routine_id) : nullptr,
                                            next ? next->variant_index : -1);
  // The picked one while it has sets, else the next routine's first.
  history::ui::StatsChoice shown = choice_;
  if (!shown.exercise_id || std::ranges::find(exercises_, *shown.exercise_id) == exercises_.end()) {
    shown.exercise_id.reset();
    if (!exercises_.empty()) shown.exercise_id = exercises_.front();
  }
  shown_exercise_ = shown.exercise_id;
  shown_day_ = get_today_number();

  history::ui::StatsView view =
      history::ui::make_stats_view(state, shown, calendar::from_day_number(shown_day_),
                                   ui_kit::get_appearance() == ui_kit::Appearance::light);
  const std::weak_ptr<bool> alive = alive_;
  view.on_mode = [this, alive](int32_t index) {
    if (!alive.expired()) set_mode(index);
  };
  view.on_range = [this, alive](int32_t index) {
    if (!alive.expired()) set_range(index);
  };
  view.on_picker = [this, alive] {
    if (!alive.expired()) open_picker();
  };
  return view;
}

void StatsController::post_rebuild() {
  ports_.scheduler.post_job([this, alive = std::weak_ptr<bool>(alive_)] {
    if (!alive.expired()) rebuild();
  });
}

void StatsController::rebuild() {
  if (content_ == nullptr) return;
  history::ui::StatsView view = make_view();
  lv_obj_clean(content_);
  fill(std::move(view));
}

void StatsController::fill(history::ui::StatsView view) {
  shown_ = std::move(view);
  history::ui::fill_stats(content_, shown_);
}

// A rebuild takes a control from under a finger: none when nothing shown changed.
void StatsController::update_data() {
  if (content_ == nullptr) return;
  history::ui::StatsView view = make_view();
  if (history::ui::has_same_content(view, shown_)) return;
  lv_obj_clean(content_);
  fill(std::move(view));
}

void StatsController::open_picker() {
  if (content_ == nullptr) return;
  const history::TrainingState& state = ports_.training.get_state();
  std::vector<std::string> names;
  int32_t selected = 0;
  for (const journal::RecordId& id : exercises_) {
    const exercises::Exercise* exercise = state.find_exercise(id);
    if (shown_exercise_ == id) selected = static_cast<int32_t>(names.size());
    names.push_back(exercise != nullptr ? exercise->name : std::string());
  }
  const std::weak_ptr<bool> alive = alive_;
  picker_ = history::ui::open_stats_picker(
      lv_obj_get_screen(content_), copy::get_copy(copy::CopyId::stats_exercise, copy::Language::en), names, selected,
      [this, alive, ids = exercises_](int32_t index) {
        if (alive.expired()) return;
        const journal::RecordId id = ids[static_cast<size_t>(index)];
        ui_kit::close_layer(picker_);
        pick(id);
      });
}

void StatsController::set_mode(int32_t index) {
  choice_.mode = static_cast<StatsMode>(index);
  keep(kViewKey, kModeWords[static_cast<size_t>(index)]);
  post_rebuild();
}

void StatsController::set_range(int32_t index) {
  choice_.range = static_cast<StatsRange>(index);
  keep(kRangeKey, kRangeWords[static_cast<size_t>(index)]);
  post_rebuild();
}

void StatsController::pick(const journal::RecordId& exercise_id) {
  choice_.exercise_id = exercise_id;
  keep(kExerciseKey, exercise_id.to_hex());
  post_rebuild();
}

void StatsController::keep(const char* key, std::string_view value) {
  bool is_read_only = false;  // a plain word: no version that could turn the store read-only
  if (!shared::write_if_changed(ports_.store, is_read_only, key, value) && ports_.log) {
    ports_.log("stats: choice not saved");
  }
}

}  // namespace app::ui
