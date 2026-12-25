#pragma once
// The exercise editor (internal to the app slice): the page, its name and note pages and its layers. It edits one entry
// of the routine editor's draft and that entry's exercise, and saves nothing itself. It lives from the tap on a row
// until back returns to the routine editor. Runs on the main loop.
#include <cstdint>
#include <functional>
#include <memory>
#include <string>

#include "app/app.h"
#include "exercises/ui/exercise_edit_page.h"
#include "lvgl.h"
#include "routines/model/routine_draft.h"
#include "ui_kit/widgets.h"

namespace app::ui {

class ExerciseEditController {
 public:
  struct Hooks {
    std::function<void(lv_obj_t* status_bar)> on_page;  // a page of ours was loaded
    std::function<void()> on_close;                     // back to the routine editor; may free the controller
  };

  // The draft outlives the controller.
  ExerciseEditController(const AppPorts& ports, Hooks hooks, routines::RoutineDraft& draft);
  ~ExerciseEditController();
  ExerciseEditController(const ExerciseEditController&) = delete;
  ExerciseEditController& operator=(const ExerciseEditController&) = delete;

  void open(routines::EntryRef ref);

 private:
  // A callback for a widget of the page on show: nothing once the controller is gone, the page is left or a rebuild is
  // on its way.
  std::function<void()> guard(std::function<void()> then);
  bool is_current(const std::weak_ptr<bool>& alive, uint32_t page) const;
  // `then` from the main loop, if the page asking is still on show: for whatever rebuilds or leaves the page.
  void post(std::function<void()> then);
  // The model changed: the rows again, from the main loop.
  void changed();

  // The entry's exercise as the draft has it; null when it is gone.
  const exercises::Exercise* find_exercise() const;
  void edit(const std::function<void(exercises::Exercise&)>& change);

  exercises::ui::ExerciseEditView make_view();
  void show();  // the editor, on a new screen
  void open_text(ui_kit::TextEntrySpec spec, std::function<void(std::string)> on_done);
  void open_name();
  void open_note();
  void open_choices(exercises::ui::ChoiceView view,
                    std::function<void(const exercises::ui::Choice& choice, int32_t index)> on_pick);
  void step(exercises::ui::Step which, int32_t delta);
  void ask_delete();
  void leave();

  AppPorts ports_;
  Hooks hooks_;
  routines::RoutineDraft& draft_;
  std::shared_ptr<bool> alive_ = std::make_shared<bool>(true);
  uint32_t page_number_ = 0;  // bumped before every page is built
  exercises::ui::ExerciseEditPage page_;
  routines::EntryRef ref_;
  int32_t scroll_ = 0;  // the column's, kept over the name and note pages
  bool is_rebuilding_ = false;
};

}  // namespace app::ui
