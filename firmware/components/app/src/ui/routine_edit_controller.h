#pragma once
// The routine editor (internal to the app slice): the page, its name pages, its layers and the exercise editor. It holds the draft being
// edited and writes it on SAVE. It lives from the tap in ROUTINES until back leaves its first page. Runs on the main
// loop.
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>

#include "app/app.h"
#include "exercise_edit_controller.h"
#include "journal/model/record.h"
#include "lvgl.h"
#include "routines/model/routine_draft.h"
#include "routines/ui/routine_edit_page.h"

namespace app::ui {

class RoutineEditController {
 public:
  struct Hooks {
    std::function<void(lv_obj_t* status_bar)> on_page;  // a page of ours was loaded
    std::function<void()> on_close;                     // back to ROUTINES; may free the controller
  };

  RoutineEditController(const AppPorts& ports, Hooks hooks);
  ~RoutineEditController();
  RoutineEditController(const RoutineEditController&) = delete;
  RoutineEditController& operator=(const RoutineEditController&) = delete;

  void open(const journal::RecordId& routine_id);
  void open_new();  // the name page first

 private:
  // A callback for a widget of the page on show: nothing once the controller is gone, the page is left, a save is on its
  // way or a rebuild is.
  std::function<void()> guard(std::function<void()> then);
  // `then` from the main loop, if the page asking is still on show: for whatever rebuilds or leaves the page.
  void post(std::function<void()> then);
  // The model changed: the rows again, from the main loop.
  void changed();
  // The page built again from the draft, from the main loop (changed() without clearing the refused save's line).
  void rebuild();

  routines::ui::RoutineEditView make_view();
  void show();  // the editor, on a new screen
  void open_name(const std::string& label, const std::string& text, size_t max_bytes,
                 std::function<void(std::string)> on_done, std::function<void()> on_back);
  void open_routine_name(bool is_first);
  void open_exercise_name(int32_t block);
  void open_add(int32_t block);
  void open_type();
  void open_exercise(routines::EntryRef ref);
  void add_exercise(int32_t block, const journal::RecordId& id);
  void leave();
  void save();
  void delete_routine();
  // Writes the records and leaves; a refusal keeps the page and says so.
  void write(const routines::RoutineDraft& draft);

  AppPorts ports_;
  Hooks hooks_;
  std::shared_ptr<bool> alive_ = std::make_shared<bool>(true);
  uint32_t page_number_ = 0;  // bumped before every page is built
  routines::ui::RoutineEditPage page_;
  routines::RoutineDraft draft_;
  int32_t scroll_ = 0;  // the column's, kept over the name pages
  bool is_reordering_ = false;
  bool is_rebuilding_ = false;
  bool is_saving_ = false;
  bool has_failed_ = false;
  std::unique_ptr<ExerciseEditController> exercise_editor_;  // edits draft_; declared last, gone first
};

}  // namespace app::ui
