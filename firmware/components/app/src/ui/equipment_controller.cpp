// EquipmentController: see equipment_controller.h.
#include "equipment_controller.h"

#include <utility>

#include "copy/copy.h"
#include "settings/ui/settings_view.h"
#include "ui_kit/widgets.h"

namespace app::ui {
namespace {

constexpr int32_t kNewPlateG = 1250;  // where ADD PLATE's stepper starts

}  // namespace

EquipmentController::EquipmentController(const AppPorts& ports, Hooks hooks) : ports_(ports), hooks_(std::move(hooks)) {}

EquipmentController::~EquipmentController() { *alive_ = false; }

std::function<void()> EquipmentController::guard(std::function<void()> then) {
  // The number of the page being built: adopt() gives it to the page when it is loaded.
  return [this, alive = std::weak_ptr<bool>(alive_), page = page_number_ + 1, then = std::move(then)] {
    if (!alive.expired() && page == page_number_ && !is_saving_) then();
  };
}

void EquipmentController::post(std::function<void()> then) {
  ports_.scheduler.post_job(
      [this, alive = std::weak_ptr<bool>(alive_), page = page_number_, then = std::move(then)] {
        if (!alive.expired() && page == page_number_) then();
      });
}

void EquipmentController::adopt(lv_obj_t* screen) {
  ++page_number_;
  if (hooks_.on_page) hooks_.on_page(lv_obj_get_child(screen, 0));
}

void EquipmentController::save(std::vector<journal::Record> records, std::function<void()> done,
                               std::function<void()> failed) {
  if (records.empty()) return done();  // changed and changed back
  is_saving_ = true;
  ports_.training.save(
      std::move(records), [this, alive = std::weak_ptr<bool>(alive_), done = std::move(done),
                           failed = std::move(failed)](shared::Result<void> result) {
        if (alive.expired()) return;
        is_saving_ = false;
        has_failed_ = !result;
        // A refusal may answer at once, inside SAVE's own tap: showing the line rebuilds nothing.
        if (result) {
          done();
        } else {
          failed();
        }
      });
}

void EquipmentController::leave(const settings::ui::EquipmentView& view, bool is_dirty, std::function<void()> then) {
  if (!is_dirty) return post(std::move(then));
  ui_kit::open_confirm(page_.screen, view.discard_question, view.discard, ui_kit::ButtonStyle::destructive,
                       [this, alive = std::weak_ptr<bool>(alive_), then = std::move(then)] {
                         if (!alive.expired()) post(then);
                       });
}

// ---- Weight plates ----

void EquipmentController::open_plates() {
  plates_ = settings::start_plates(ports_.training.get_state());
  has_failed_ = false;
  show_plates();
}

settings::ui::EquipmentView EquipmentController::make_plates() {
  settings::ui::EquipmentView view = settings::ui::make_plates_view(plates_);
  view.has_failed = has_failed_;
  view.failed = settings::ui::get_not_saved_text(ports_.training.get_status().state);
  for (size_t index = 0; index < view.rows.size(); ++index) {
    view.rows[index].on_less = guard([this, index] { step_plate(index, -1); });
    view.rows[index].on_more = guard([this, index] { step_plate(index, 1); });
  }
  view.on_action = guard([this] { open_add_plate(); });
  view.on_save = guard([this] { save_plates(); });
  view.on_back = guard([this] { leave(make_plates(), plates_.is_dirty, hooks_.on_close); });
  return view;
}

void EquipmentController::show_plates() {
  page_ = settings::ui::open_plates_page(make_plates());
  adopt(page_.screen);
}

void EquipmentController::step_plate(size_t index, int32_t delta) {
  has_failed_ = false;
  settings::set_plate_count(plates_, index, plates_.plates[index].count + delta);
  // The same page, so the same callbacks: only what shows changes.
  settings::ui::EquipmentView view = settings::ui::make_plates_view(plates_);
  settings::ui::update_equipment_page(page_, view);
}

settings::ui::AddPlateView EquipmentController::make_add_plate() {
  settings::ui::AddPlateView view = settings::ui::make_add_plate_view(new_plate_g_);
  const std::weak_ptr<bool> alive = alive_;
  view.on_less = [this, alive] {
    if (!alive.expired()) step_new_plate(-1);
  };
  view.on_more = [this, alive] {
    if (!alive.expired()) step_new_plate(1);
  };
  view.on_add = [this, alive] {
    if (!alive.expired()) add_new_plate();
  };
  return view;
}

void EquipmentController::open_add_plate() {
  new_plate_g_ = kNewPlateG;
  layer_ = settings::ui::open_add_plate_layer(page_.screen, make_add_plate());
}

void EquipmentController::step_new_plate(int32_t delta) {
  new_plate_g_ =
      settings::step_within(new_plate_g_, delta * settings::kWeightStepG, settings::get_plate_weight_limits());
  const settings::ui::AddPlateView view = settings::ui::make_add_plate_view(new_plate_g_);
  ui_kit::update_stepper(layer_.stepper, view.weight, view.can_less, view.can_more);
}

void EquipmentController::add_new_plate() {
  if (layer_.layer.root == nullptr) return;  // a second tap on ADD
  ui_kit::close_layer(layer_.layer);
  has_failed_ = false;
  settings::add_plate(plates_, new_plate_g_, [this] { return ports_.training.make_record_id(); });
  post([this] {
    const int32_t scroll = lv_obj_get_scroll_y(page_.column);
    show_plates();
    lv_obj_update_layout(page_.screen);
    lv_obj_scroll_to_y(page_.column, scroll, LV_ANIM_OFF);
  });
}

void EquipmentController::save_plates() {
  if (!plates_.is_dirty) return;
  save(
      settings::to_plate_records(plates_, ports_.training.get_state(), ports_.record_time()),
      [this] {
        post([this] {
          const int32_t scroll = lv_obj_get_scroll_y(page_.column);
          plates_ = settings::start_plates(ports_.training.get_state());
          show_plates();
          lv_obj_update_layout(page_.screen);
          lv_obj_scroll_to_y(page_.column, scroll, LV_ANIM_OFF);
        });
      },
      [this] { settings::ui::update_equipment_page(page_, make_plates()); });
}

// ---- Handles ----

void EquipmentController::open_handles() { show_handles(); }

void EquipmentController::show_handles() {
  const history::TrainingState& state = ports_.training.get_state();
  settings::ui::EquipmentView view = settings::ui::make_handles_view(state);
  size_t row = 0;
  for (const session::Handle& handle : state.handles) {
    if (handle.is_hidden) continue;
    view.rows[row++].on_tap = guard([this, id = handle.id] { post([this, id] { open_handle(id); }); });
  }
  view.on_action = guard([this] { post([this] { add_handle(); }); });
  view.on_back = guard([this] { post(hooks_.on_close); });
  page_ = settings::ui::open_handles_page(view);
  adopt(page_.screen);
}

void EquipmentController::open_handle(const journal::RecordId& id) {
  handle_ = settings::start_handle(ports_.training.get_state(), id);
  has_failed_ = false;
  show_handle();
}

void EquipmentController::add_handle() {
  handle_ = settings::start_new_handle(ports_.training.get_state(), ports_.training.make_record_id());
  has_failed_ = false;
  open_name();
}

settings::ui::EquipmentView EquipmentController::make_handle() {
  settings::ui::EquipmentView view = settings::ui::make_handle_view(handle_);
  view.has_failed = has_failed_;
  view.failed = settings::ui::get_not_saved_text(ports_.training.get_status().state);
  // Name, Weight, Count, Default.
  view.rows[0].on_tap = guard([this] { post([this] { open_name(); }); });
  view.rows[1].on_less = guard([this] {
    settings::step_handle_weight(handle_, -1);
    refresh_handle();
  });
  view.rows[1].on_more = guard([this] {
    settings::step_handle_weight(handle_, 1);
    refresh_handle();
  });
  view.rows[2].on_less = guard([this] {
    settings::step_handle_count(handle_, -1);
    refresh_handle();
  });
  view.rows[2].on_more = guard([this] {
    settings::step_handle_count(handle_, 1);
    refresh_handle();
  });
  view.rows[3].on_select = [this, alive = std::weak_ptr<bool>(alive_), page = page_number_ + 1](int32_t index) {
    if (alive.expired() || page != page_number_) return;
    settings::set_handle_default(handle_, index == 1);
    refresh_handle();
  };
  view.on_action = guard([this] {
    const settings::ui::EquipmentView asked = settings::ui::make_handle_view(handle_);
    ui_kit::open_confirm(page_.screen, asked.question, asked.confirm, ui_kit::ButtonStyle::destructive,
                         [this, alive = std::weak_ptr<bool>(alive_), page = page_number_] {
                           if (!alive.expired() && page == page_number_) delete_handle();
                         });
  });
  view.on_save = guard([this] { save_handle(); });
  view.on_back = guard([this] { leave(make_handle(), handle_.is_dirty, [this] { show_handles(); }); });
  return view;
}

void EquipmentController::show_handle() {
  page_ = settings::ui::open_handle_page(make_handle());
  adopt(page_.screen);
}

void EquipmentController::refresh_handle() {
  has_failed_ = false;
  settings::ui::update_equipment_page(page_, settings::ui::make_handle_view(handle_));
}

void EquipmentController::open_name() {
  const bool is_nameless = handle_.handle.name.empty();  // a new handle whose name page is first
  const std::weak_ptr<bool> alive = alive_;
  const uint32_t page = page_number_ + 1;
  const auto is_on_show = [this, alive, page] { return !alive.expired() && page == page_number_; };
  ui_kit::TextEntrySpec spec;
  spec.label = std::string(copy::get_copy(copy::CopyId::name, copy::Language::en));
  spec.text = handle_.handle.name;
  spec.max_bytes = settings::kHandleNameMaxBytes;
  spec.return_word = std::string(copy::get_copy(copy::CopyId::done, copy::Language::en));
  spec.on_done = [this, is_on_show](std::string name) {
    if (!is_on_show()) return;
    settings::set_handle_name(handle_, std::move(name));
    post([this] { show_handle(); });
  };
  spec.on_back = [this, is_on_show, is_nameless] {
    if (!is_on_show()) return;
    post([this, is_nameless] {
      if (is_nameless) {
        show_handles();
      } else {
        show_handle();
      }
    });
  };
  adopt(ui_kit::open_text_entry_page(spec));
}

void EquipmentController::save_handle() {
  if (!handle_.is_dirty) return;
  save(
      settings::to_handle_records(handle_, ports_.training.get_state(), ports_.record_time()),
      [this] { post([this] { open_handle(handle_.handle.id); }); },
      [this] { settings::ui::update_equipment_page(page_, make_handle()); });
}

void EquipmentController::delete_handle() {
  // The handle as stored, without what was not saved.
  settings::HandleDraft deleted = settings::start_handle(ports_.training.get_state(), handle_.handle.id);
  settings::delete_handle(deleted);
  save(
      settings::to_handle_records(deleted, ports_.training.get_state(), ports_.record_time()),
      [this] { post([this] { show_handles(); }); },
      [this] { settings::ui::update_equipment_page(page_, make_handle()); });
}

}  // namespace app::ui
