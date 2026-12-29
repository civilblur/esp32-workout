// The reminder takeover's rule: see reminder/model/takeover.h.
#include "reminder/model/takeover.h"

namespace reminder {
namespace {

constexpr std::string_view kReminderWord = "reminder";
constexpr std::string_view kHeadsUpWord = "heads_up";

}  // namespace

std::string encode_dismissal(const Dismissal& dismissal) {
  if (dismissal.notice == Notice::none) return {};
  return format_day(calendar::from_day_number(dismissal.day)) + " " +
         std::string(dismissal.notice == Notice::reminder ? kReminderWord : kHeadsUpWord);
}

std::optional<Dismissal> decode_dismissal(std::string_view text) {
  const size_t space = text.find(' ');
  if (space == std::string_view::npos) return std::nullopt;
  const std::optional<calendar::Date> day = parse_day(text.substr(0, space));
  const std::string_view word = text.substr(space + 1);
  if (!day) return std::nullopt;
  if (word == kReminderWord) return Dismissal{calendar::to_day_number(*day), Notice::reminder};
  if (word == kHeadsUpWord) return Dismissal{calendar::to_day_number(*day), Notice::heads_up};
  return std::nullopt;
}

Notice get_takeover_notice(const TakeoverInput& input) {
  const Notice notice = input.view.notice;
  if (notice == Notice::none || !input.today || input.is_sleep_hours || input.is_session_active) return Notice::none;
  if (input.dismissed == Dismissal{*input.today, notice}) return Notice::none;
  return notice;
}

}  // namespace reminder
