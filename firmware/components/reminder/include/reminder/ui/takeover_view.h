#pragma once
// The reminder takeover's look (ReminderTakeover.dc.html; GLOSSARY "Reminder takeover"): the day's reminder or
// heads-up over the whole screen, the status and tab bars too. LAST SESSION's days at the hero's size (warn when the
// reminder is due), under them HOME's notice grown (its label, the kind, over its line in the title role, both warn),
// and DISMISS, the one way out, full width at the foot. The app's words: app/ui/home_view_copy.h make_takeover_view;
// the screen: reminder/ui/takeover_screen.h. No LVGL: the host tests build it.
#include <functional>
#include <string>

namespace reminder::ui {

struct TakeoverView {
  std::string figure_label;  // LAST SESSION
  std::string days;          // "3"
  std::string unit;          // "days ago" / "day ago"
  bool is_overdue = false;   // the reminder is due: the days in warn
  std::string kind;          // Reminder / Heads-up
  std::string message;       // Train today / Train by tomorrow / Train within 3 days
  std::string dismiss;       // Dismiss
  std::function<void()> on_dismiss;
};

}  // namespace reminder::ui
