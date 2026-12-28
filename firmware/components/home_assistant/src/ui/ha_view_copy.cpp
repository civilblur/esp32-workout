// make_ha_view, to_ha_status_text, to_login_error_text, make_ha_row_value: see home_assistant/ui/ha_view.h.
#include <array>

#include "copy/copy.h"
#include "home_assistant/model/ha_url.h"
#include "home_assistant/ui/ha_view.h"

namespace home_assistant {
namespace {

using copy::CopyId;

std::string get_words(CopyId id) { return std::string(copy::get_copy(id, copy::Language::en)); }

// A session not started yet (before Wi-Fi) is on its way to connecting: never "Not logged in" beside a session.
HaStatus get_shown_status(const HaService& service) {
  const HaStatus status = service.get_status();
  return service.has_session() && status == HaStatus::logged_out ? HaStatus::connecting : status;
}

HaView::ErrorPlace get_error_place(LoginErrorKind kind) {
  switch (kind) {
    case LoginErrorKind::unreachable:
    case LoginErrorKind::certificate:
      return HaView::ErrorPlace::url;
    case LoginErrorKind::wrong_credentials:
      return HaView::ErrorPlace::credentials;
    case LoginErrorKind::wrong_code:
      return HaView::ErrorPlace::code;
    case LoginErrorKind::not_allowed:
    case LoginErrorKind::expired:
    case LoginErrorKind::refused:
    case LoginErrorKind::failed:
    case LoginErrorKind::storage_failed:
      break;
  }
  return HaView::ErrorPlace::form;
}

bool is_wrong_code(const LoginOutcome* last) {
  return last != nullptr && last->kind == LoginOutcomeKind::failed && last->error.kind == LoginErrorKind::wrong_code;
}

void fill_error(HaView& view, const LoginOutcome* last, const HaEntry& entry) {
  if (entry.is_waiting) return;  // the new answer decides
  if (entry.has_erase_failed) {
    view.error = get_words(CopyId::ha_erase_failed);
    view.error_place = HaView::ErrorPlace::top;  // a plain note: the log-out itself is done
  } else if (last != nullptr && last->kind == LoginOutcomeKind::failed) {
    view.error = to_login_error_text(last->error);
    view.error_place = get_error_place(last->error.kind);
  }
}

}  // namespace

std::string_view to_ha_status_text(HaStatus status) {
  switch (status) {
    case HaStatus::connected: return copy::get_copy(CopyId::ha_connected, copy::Language::en);
    case HaStatus::connecting: return copy::get_copy(CopyId::ha_connecting, copy::Language::en);
    case HaStatus::unreachable: return copy::get_copy(CopyId::ha_unreachable, copy::Language::en);
    case HaStatus::logged_out: break;
  }
  return copy::get_copy(CopyId::ha_not_logged_in, copy::Language::en);
}

std::string to_login_error_text(const LoginError& error) {
  switch (error.kind) {
    case LoginErrorKind::unreachable: return get_words(CopyId::ha_cant_reach);
    case LoginErrorKind::certificate: return get_words(CopyId::ha_certificate);
    case LoginErrorKind::wrong_credentials: return get_words(CopyId::ha_wrong_login);
    case LoginErrorKind::wrong_code: return get_words(CopyId::ha_wrong_code);
    case LoginErrorKind::not_allowed: return get_words(CopyId::ha_not_allowed);
    case LoginErrorKind::expired: return get_words(CopyId::ha_login_expired);
    case LoginErrorKind::storage_failed: return get_words(CopyId::ha_save_failed);
    case LoginErrorKind::failed: return get_words(CopyId::ha_login_failed);
    case LoginErrorKind::refused: break;
  }
  const std::array<std::string_view, 1> values{error.reason};
  return copy::format_copy(CopyId::ha_refused, copy::Language::en, values);
}

HaView make_ha_view(const HaService& service, const LoginOutcome* last, const HaEntry& entry, bool is_stats_refused) {
  HaView view;
  view.status = get_shown_status(service);
  view.is_busy = entry.is_waiting;
  if (service.has_session()) {
    view.mode = HaView::Mode::logged_in;
    view.url = service.get_ha_url();
    view.username = service.get_username();
    view.status_text = std::string(to_ha_status_text(view.status));
    view.is_status_warn = view.status == HaStatus::unreachable;
    if (is_stats_refused) view.stats_note = get_words(CopyId::ha_stats_need_admin);
    return view;
  }
  const bool is_two_factor =
      last != nullptr && (last->kind == LoginOutcomeKind::needs_two_factor || is_wrong_code(last));
  fill_error(view, last, entry);
  if (is_two_factor) {
    view.mode = HaView::Mode::two_factor;
    view.code = entry.code;
    view.code_line = view.error_place == HaView::ErrorPlace::code ? view.error
                                                                  : get_words(CopyId::ha_two_factor_hint);
    view.can_verify = !entry.code.empty() && !entry.is_waiting;
    return view;
  }
  view.mode = HaView::Mode::form;
  view.url = entry.url;
  view.username = entry.username;
  view.has_password = entry.has_password;
  if (entry.find == FindState::searching) view.url_hint = get_words(CopyId::ha_searching);
  if (entry.find == FindState::not_found) view.url_hint = get_words(CopyId::ha_not_found);
  view.can_find = !entry.is_waiting && entry.find != FindState::searching;
  view.can_log_in = !entry.is_waiting && !entry.url.empty() && !entry.username.empty() && entry.has_password;
  view.log_in_text = get_words(entry.is_waiting ? CopyId::ha_logging_in : CopyId::ha_log_in);
  return view;
}

HaRowValue make_ha_row_value(const HaService& service) {
  if (!service.has_session()) return {get_words(CopyId::ha_not_logged_in)};
  const HaStatus status = get_shown_status(service);
  if (status == HaStatus::connected) return {to_ha_host(service.get_ha_url())};
  return {std::string(to_ha_status_text(status)), status == HaStatus::unreachable};
}

}  // namespace home_assistant
