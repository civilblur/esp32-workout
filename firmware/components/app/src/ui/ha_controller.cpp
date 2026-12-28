// HaController: see ha_controller.h.
#include "ha_controller.h"

#include <algorithm>
#include <utility>

#include "copy/copy.h"
#include "ui_kit/widgets.h"

namespace app::ui {
namespace {

using home_assistant::FindState;
using home_assistant::HaView;
using home_assistant::LoginErrorKind;
using home_assistant::LoginOutcome;
using home_assistant::LoginOutcomeKind;

constexpr size_t kMaxUrlBytes = 256;
constexpr size_t kMaxUsernameBytes = 128;
constexpr size_t kMaxPasswordBytes = 256;
constexpr size_t kMaxCodeDigits = 10;  // TOTP and notify codes are 6; room for another length

std::string get_words(copy::CopyId id) { return std::string(copy::get_copy(id, copy::Language::en)); }

// Overwritten before it is let go: the bytes do not stay behind in the string's buffer.
void wipe(std::string& secret) {
  std::fill(secret.begin(), secret.end(), '\0');
  secret.clear();
}

bool is_wrong_code(const std::optional<LoginOutcome>& outcome) {
  return outcome && outcome->kind == LoginOutcomeKind::failed && outcome->error.kind == LoginErrorKind::wrong_code;
}

}  // namespace

HaController::HaController(const AppPorts& ports, Hooks hooks) : ports_(ports), hooks_(std::move(hooks)) {
  home_assistant::HaService& service = ports_.home_assistant;
  previous_on_login_outcome_ = std::move(service.on_login_outcome);
  service.on_login_outcome = [this, alive = std::weak_ptr<bool>(alive_)](const LoginOutcome& outcome) {
    if (alive.expired()) return;
    ports_.scheduler.post_job([this, alive, outcome] {
      if (!alive.expired() && entry_.is_waiting) apply_outcome(outcome);
    });
  };
}

HaController::~HaController() {
  *alive_ = false;
  if (is_login_pending()) ports_.home_assistant.cancel_login();  // left: its reply stores nothing
  ports_.home_assistant.on_login_outcome = std::move(previous_on_login_outcome_);
  wipe(password_);
  wipe(entry_.code);
}

void HaController::open() {
  entry_.url = ports_.home_assistant.get_ha_url();
  entry_.username = ports_.home_assistant.get_username();
  show();
}

void HaController::refresh() {
  if (!is_logging_out_ && !is_typing_) update();
}

HaView HaController::make_view() const {
  const bool is_stats_refused = ports_.ha_notifier != nullptr && ports_.ha_notifier->is_stats_refused();
  return home_assistant::make_ha_view(ports_.home_assistant, last_ ? &*last_ : nullptr, entry_, is_stats_refused);
}

void HaController::post(std::function<void()> then) {
  ports_.scheduler.post_job(
      [this, alive = std::weak_ptr<bool>(alive_), page = page_number_, then = std::move(then)] {
        if (!alive.expired() && page == page_number_) then();
      });
}

std::function<void()> HaController::on_tap(std::function<void()> then) {
  return [this, alive = std::weak_ptr<bool>(alive_), page = page_number_ + 1, then = std::move(then)] {
    if (!alive.expired() && page == page_number_) post(then);
  };
}

void HaController::count_page(lv_obj_t* screen, bool is_typing) {
  is_typing_ = is_typing;
  ++page_number_;
  if (hooks_.on_page) hooks_.on_page(lv_obj_get_child(screen, 0));
}

void HaController::show() {
  const HaView view = make_view();
  home_assistant::HaPageCallbacks callbacks;
  const bool is_two_factor = view.mode == HaView::Mode::two_factor;
  callbacks.on_back = is_two_factor ? on_tap([this] { leave_two_factor(); }) : on_tap(hooks_.on_close);
  callbacks.on_url = on_tap([this] { show_typing(Field::url); });
  callbacks.on_username = on_tap([this] { show_typing(Field::username); });
  callbacks.on_password = on_tap([this] { show_typing(Field::password); });
  callbacks.on_find = on_tap([this] { find(); });
  callbacks.on_log_in = on_tap([this] { log_in(); });
  callbacks.on_verify = on_tap([this] { verify(); });
  // Typed in the key's own event, and the confirm opens over the page at once: neither changes the page.
  const uint32_t page = page_number_ + 1;
  const std::weak_ptr<bool> alive = alive_;
  callbacks.on_digit = [this, alive, page](char digit) {
    if (!alive.expired() && page == page_number_) type_digit(digit);
  };
  callbacks.on_delete = [this, alive, page] {
    if (!alive.expired() && page == page_number_) delete_digit();
  };
  callbacks.on_log_out = [this, alive, page] {
    if (!alive.expired() && page == page_number_) ask_log_out();
  };
  page_ = home_assistant::open_ha_page(view, callbacks);
  count_page(page_.screen, false);
}

void HaController::update() {
  const HaView view = make_view();
  if (view.mode != page_.mode) return show();
  home_assistant::update_ha_page(page_, view);
}

void HaController::show_typing(Field field) {
  if (entry_.is_waiting) return;  // the fields take no tap meanwhile
  entry_.find = FindState::idle;  // a search still running fills nothing now
  ++find_number_;
  ui_kit::TextEntrySpec spec;
  switch (field) {
    case Field::url:
      spec.label = get_words(copy::CopyId::ha_url);
      spec.text = entry_.url;
      spec.max_bytes = kMaxUrlBytes;
      break;
    case Field::username:
      spec.label = get_words(copy::CopyId::ha_user_name);
      spec.text = entry_.username;
      spec.max_bytes = kMaxUsernameBytes;
      break;
    case Field::password:
      spec.label = get_words(copy::CopyId::password);
      spec.text = password_;
      spec.max_bytes = kMaxPasswordBytes;
      spec.is_password = true;
      break;
  }
  spec.return_word = get_words(copy::CopyId::done);
  const uint32_t page = page_number_ + 1;
  spec.on_done = [this, alive = std::weak_ptr<bool>(alive_), page, field](std::string typed) {
    if (alive.expired() || page != page_number_) return;
    set_typed(field, std::move(typed));
    show();
  };
  spec.on_back = on_tap([this] { show(); });
  lv_obj_t* screen = ui_kit::open_text_entry_page(spec);
  wipe(spec.text);
  count_page(screen, true);
}

void HaController::set_typed(Field field, std::string typed) {
  last_.reset();  // the error was about what is changed now
  entry_.has_erase_failed = false;
  switch (field) {
    case Field::url: entry_.url = std::move(typed); break;
    case Field::username: entry_.username = std::move(typed); break;
    case Field::password:
      wipe(password_);
      password_ = std::move(typed);
      entry_.has_password = !password_.empty();
      break;
  }
}

// FIND only fills the URL field: the owner presses LOG IN (R22).
void HaController::find() {
  if (!make_view().can_find) return;
  entry_.find = FindState::searching;
  update();
  ports_.home_assistant.fetch_discovered_url(
      [this, alive = std::weak_ptr<bool>(alive_), number = ++find_number_](std::optional<std::string> url) {
        if (alive.expired()) return;
        ports_.scheduler.post_job([this, alive, number, url = std::move(url)] {
          if (!alive.expired() && number == find_number_) apply_found(url);
        });
      });
}

void HaController::apply_found(const std::optional<std::string>& url) {
  entry_.find = url ? FindState::idle : FindState::not_found;
  if (url) {
    entry_.url = *url;
    if (last_ && home_assistant::is_ha_url_error(last_->error.kind)) last_.reset();
  }
  update();
}

void HaController::log_in() {
  if (!make_view().can_log_in) return;
  ++find_number_;  // a search still running must not change the URL being logged in to
  entry_.find = FindState::idle;
  entry_.is_waiting = true;
  entry_.has_erase_failed = false;
  last_.reset();
  // The password goes to the service and is cleared here (spec "Security"); the field keeps its dots until the answer.
  std::string sent = password_;
  wipe(password_);
  update();
  ports_.home_assistant.start_login(entry_.url, entry_.username, std::move(sent));
}

// From a posted job (HaService's answer to this page's login or code).
void HaController::apply_outcome(const LoginOutcome& outcome) {
  entry_.is_waiting = false;
  entry_.has_password = false;  // sent: typed again for another try
  switch (outcome.kind) {
    case LoginOutcomeKind::logged_in:
      last_.reset();
      wipe(entry_.code);
      break;
    case LoginOutcomeKind::needs_two_factor:
      last_ = outcome;
      wipe(entry_.code);
      break;
    case LoginOutcomeKind::failed:
      last_ = outcome;
      if (!is_wrong_code(last_)) wipe(entry_.code);  // a wrong code shows until the next key
      break;
  }
  update();
}

void HaController::type_digit(char digit) {
  if (entry_.is_waiting) return;
  if (is_wrong_code(last_)) {  // the next key starts a new code
    wipe(entry_.code);
    last_ = LoginOutcome{LoginOutcomeKind::needs_two_factor};
  }
  if (entry_.code.size() < kMaxCodeDigits) entry_.code.push_back(digit);
  update();
}

void HaController::delete_digit() {
  if (entry_.is_waiting) return;
  if (is_wrong_code(last_)) last_ = LoginOutcome{LoginOutcomeKind::needs_two_factor};
  if (!entry_.code.empty()) {
    entry_.code.back() = '\0';
    entry_.code.pop_back();
  }
  update();
}

void HaController::verify() {
  if (!make_view().can_verify) return;
  entry_.is_waiting = true;
  update();
  ports_.home_assistant.send_two_factor_code(entry_.code);
}

void HaController::leave_two_factor() {
  ports_.home_assistant.cancel_login();
  entry_.is_waiting = false;
  wipe(entry_.code);
  last_.reset();
  show();
}

void HaController::ask_log_out() {
  home_assistant::open_log_out_confirm(page_, [this, alive = std::weak_ptr<bool>(alive_), page = page_number_] {
    if (!alive.expired() && page == page_number_) post([this] { log_out(); });
  });
}

// The session is gone in memory either way; an error means the stored login may still be there (R19).
void HaController::log_out() {
  is_logging_out_ = true;
  const shared::Result<void> result = ports_.home_assistant.log_out();
  is_logging_out_ = false;
  clear_password();
  entry_ = {};
  entry_.has_erase_failed = !result;
  last_.reset();
  show();
}

bool HaController::is_login_pending() const {
  return entry_.is_waiting || (last_ && last_->kind == LoginOutcomeKind::needs_two_factor) || is_wrong_code(last_);
}

void HaController::clear_password() {
  wipe(password_);
  wipe(entry_.code);
}

}  // namespace app::ui
