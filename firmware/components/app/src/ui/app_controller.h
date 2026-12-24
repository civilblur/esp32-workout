#pragma once
// The running app (internal to the app slice): the first-run setup until its flow is done, then the five-tab frame with
// HOME selected (HomeController fills it; the other tabs are empty content areas); a tap on a tab selects it. In a safe start: the one safe-start screen
// and nothing else (no Wi-Fi, no setup). Everything runs on the main loop (the LVGL lock held on the device).
#include <memory>
#include <string>

#include "app/app.h"
#include "app_shell/frame.h"
#include "lvgl.h"

namespace app::ui {

class HomeController;
class SetupController;

class AppController {
 public:
  explicit AppController(const AppPorts& ports);
  ~AppController();
  AppController(const AppController&) = delete;
  AppController& operator=(const AppController&) = delete;

  void start();

 private:
  void start_safe();
  void start_normal();
  void open_home_after_setup();
  void show_tab(app_shell::AppTab tab);
  void adopt_screen();  // the screen just loaded is the app's; the one it replaces is freed
  void apply_link(const network::WifiLink& link);
  app_shell::FrameView make_frame_view();
  void refresh_clock();
  void refresh_frame();  // the status bar, in place
  void post_clock_tick();
  std::string get_clock_text() const;
  void log(std::string_view line) const;

  AppPorts ports_;
  std::shared_ptr<bool> alive_ = std::make_shared<bool>(true);
  std::unique_ptr<SetupController> setup_;
  std::unique_ptr<HomeController> home_;  // once the frame is up
  lv_obj_t* screen_ = nullptr;   // the screen the app owns now
  lv_obj_t* content_ = nullptr;  // the frame's content area while a tab shows (else nullptr)
  app_shell::AppTab tab_ = app_shell::AppTab::home;
};

}  // namespace app::ui
