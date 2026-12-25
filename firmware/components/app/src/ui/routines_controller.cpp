// RoutinesController: see routines_controller.h.
#include "routines_controller.h"

#include <utility>

#include "app/ui/routines_view_copy.h"
#include "local_time/model/stockholm_time.h"
#include "routines/ui/routines_page.h"
#include "suggestion/model/suggestion.h"

namespace app::ui {

RoutinesController::RoutinesController(const AppPorts& ports, Hooks hooks)
    : ports_(ports), hooks_(std::move(hooks)) {}

RoutinesController::~RoutinesController() { *alive_ = false; }

void RoutinesController::show(lv_obj_t* content) {
  content_ = content;
  if (content_ == nullptr) return;
  shown_ = make_view();
  routines::ui::fill_routines(content_, shown_);
}

void RoutinesController::refresh() {
  if (content_ == nullptr) return;
  routines::ui::RoutinesView view = make_view();
  // Only when it says something else: a rebuild takes a row from under a finger.
  if (view.rotation_tags == shown_.rotation_tags && view.next_tag_index == shown_.next_tag_index &&
      view.rows == shown_.rows) {
    return;
  }
  shown_ = std::move(view);
  const int32_t scroll = routines::ui::get_routines_scroll(content_);
  lv_obj_clean(content_);
  routines::ui::fill_routines(content_, shown_);
  routines::ui::set_routines_scroll(content_, scroll);
}

void RoutinesController::restore_scroll() {
  if (content_ != nullptr) routines::ui::set_routines_scroll(content_, kept_scroll_);
}

// A second tap finds the tab gone.
void RoutinesController::open_page(std::function<void()> open) {
  ports_.scheduler.post_job([this, alive = std::weak_ptr<bool>(alive_), open = std::move(open)] {
    if (alive.expired() || content_ == nullptr) return;
    kept_scroll_ = routines::ui::get_routines_scroll(content_);
    if (open) open();
  });
}

routines::ui::RoutinesView RoutinesController::make_view() {
  const history::TrainingState& state = ports_.training.get_state();
  const int64_t now_ms = ports_.record_time().unix_ms;
  routines::ui::RoutinesView view = make_routines_view(state, suggestion::suggest_next(state, now_ms),
                                                       local_time::to_stockholm(now_ms / 1000).date);
  const std::weak_ptr<bool> alive = alive_;
  view.on_row = [this, alive](journal::RecordId id) {
    if (alive.expired()) return;
    open_page([open = hooks_.open_editor, id] {
      if (open) open(id);
    });
  };
  view.on_add = [this, alive] {
    if (!alive.expired()) open_page(hooks_.open_new);
  };
  return view;
}

}  // namespace app::ui
