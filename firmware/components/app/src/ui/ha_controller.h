#pragma once
// Settings' Home Assistant page (internal to the app slice; GLOSSARY "Home Assistant page") and the typing pages behind
// its fields. It lives from the row's tap until back leaves the page. While it lives it holds HaService's
// on_login_outcome (given back after). Every page change runs from a posted job, never inside the tap's own event; an
// answer (a login's outcome, FIND's search) is posted as a job too. A login the page leaves (‹ on the two-factor step,
// the page closed while a login or its code step is pending) is cancelled in the service (HaService::cancel_login), so
// its reply stores nothing; an answer already posted is dropped as no login is waiting. A search the page has left is
// dropped too. The password is held only until LOG IN sends it, then cleared; neither it, a token nor a two-factor code
// is ever logged. Runs on the main loop.
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>

#include "app/app.h"
#include "home_assistant/ui/ha_page.h"
#include "home_assistant/ui/ha_view.h"
#include "lvgl.h"

namespace app::ui {

class HaController {
 public:
  struct Hooks {
    std::function<void(lv_obj_t* status_bar)> on_page;  // a screen of ours was loaded
    std::function<void()> on_close;                     // back to SETTINGS; may free the controller
  };

  HaController(const AppPorts& ports, Hooks hooks);
  ~HaController();
  HaController(const HaController&) = delete;
  HaController& operator=(const HaController&) = delete;

  void open();     // the page: logged in, or the form filled from the saved login
  void refresh();  // the Home Assistant status changed: the page follows (in place, or another mode's page)

 private:
  enum class Field { url, username, password };

  home_assistant::HaView make_view() const;
  void show();                 // the page for the view's mode, built
  void update();               // in place, or show() for a view of another mode
  void show_typing(Field field);
  void set_typed(Field field, std::string typed);
  void count_page(lv_obj_t* screen, bool is_typing);
  // `then` from the main loop, if the page asking is still on show.
  void post(std::function<void()> then);
  // A widget's callback that posts `then`, for the page being built.
  std::function<void()> on_tap(std::function<void()> then);
  void find();
  void apply_found(const std::optional<std::string>& url);
  void log_in();
  void apply_outcome(const home_assistant::LoginOutcome& outcome);
  void type_digit(char digit);
  void delete_digit();
  void verify();
  void leave_two_factor();  // ‹ on the two-factor step: the login is dropped, the form again
  void ask_log_out();
  void log_out();
  void clear_password();
  bool is_login_pending() const;  // a login on its way, or its two-factor step on show

  AppPorts ports_;
  Hooks hooks_;
  std::shared_ptr<bool> alive_ = std::make_shared<bool>(true);
  uint32_t page_number_ = 0;  // bumped with every page loaded
  bool is_typing_ = false;    // a field's typing page is on show, not the Home Assistant page
  home_assistant::HaPage page_;
  home_assistant::HaEntry entry_;
  std::string password_;  // typed, until LOG IN: a secret
  std::optional<home_assistant::LoginOutcome> last_;  // the newest answer to this page's login
  uint32_t find_number_ = 0;   // bumped per search, and when the form is left: an older answer is dropped
  bool is_logging_out_ = false;  // log_out's own status change rebuilds nothing
  std::function<void(const home_assistant::LoginOutcome&)> previous_on_login_outcome_;
};

}  // namespace app::ui
