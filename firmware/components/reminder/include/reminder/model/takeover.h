#pragma once
// GLOSSARY "Reminder takeover" (owner 2026-12-28: "You can show it on the monitor to take over the screen at large, so
// that it requires a manual tap to dismiss it, no need for home assistant sound, so this reminder can show from the
// sleep schedule yes"): when the board shows the day's reminder or heads-up as a full-screen layer, and the dismissal
// that keeps it away for the rest of that day. The app's service (app/service/reminder_takeover.h) asks.
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

#include "calendar/date.h"
#include "reminder/model/reminder.h"

namespace reminder {

inline constexpr const char* kReminderNamespace = "reminder";  // NVS
inline constexpr std::string_view kDismissedKey = "dismissed";  // encode_dismissal's text

// The notice last dismissed and its day: that notice stays away on that day (another notice, or the next day, shows).
struct Dismissal {
  int32_t day = 0;  // calendar::to_day_number
  Notice notice = Notice::none;

  bool operator==(const Dismissal&) const = default;
};

// "2026-12-28 reminder" or "2026-12-28 heads_up"; and back (none for anything else, Notice::none's text too).
std::string encode_dismissal(const Dismissal& dismissal);
std::optional<Dismissal> decode_dismissal(std::string_view text);

struct TakeoverInput {
  ReminderView view;             // get_reminder's, for today
  std::optional<int32_t> today;  // day number in Stockholm; none: the clock is not set
  std::optional<Dismissal> dismissed;
  bool is_sleep_hours = false;     // the display's sleep schedule's off hours now (never with the schedule off)
  bool is_session_active = false;  // a running session, or the session screen up
};

// The notice the takeover shows now; Notice::none: no takeover (no notice, no day to go by, the sleep hours, a session,
// or this notice dismissed today). Presence never hides it: in an empty room it is there, only the screen stays dark.
Notice get_takeover_notice(const TakeoverInput& input);

}  // namespace reminder
