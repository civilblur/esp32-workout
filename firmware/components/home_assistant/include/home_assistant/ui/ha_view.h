#pragma once
// What the Home Assistant page (GLOSSARY "Home Assistant page", HomeAssistant.dc.html) and its Settings row show, as
// plain data: no LVGL. Every word comes from the copy table. The password is never here: the page only knows whether
// one is typed.
#include <string>
#include <string_view>

#include "home_assistant/port/ha_connection.h"
#include "home_assistant/service/ha_service.h"

namespace home_assistant {

// FIND's search (mDNS): running, or ended without a Home Assistant.
enum class FindState { idle, searching, not_found };

// What the page holds that HaService does not: the form as typed, the two-factor digits, what is in flight.
struct HaEntry {
  std::string url;
  std::string username;
  bool has_password = false;  // typed and not yet sent (the page clears it at LOG IN)
  std::string code;           // the two-factor digits typed: a secret, never logged
  bool is_waiting = false;    // a login or a code was sent, no answer yet
  FindState find = FindState::idle;
  bool has_erase_failed = false;  // LOG OUT could not erase the stored login (the session is gone in memory)
};

struct HaView {
  enum class Mode { form, two_factor, logged_in };
  // Where the error line goes: under URL with the URL field in warn; under PASSWORD with both credential fields in
  // warn, or without (form); under the two-factor code with it in warn; top: a plain note (not warn) at the top of the
  // form (a log-out that could not erase the saved login).
  enum class ErrorPlace { none, url, credentials, form, code, top };

  Mode mode = Mode::form;
  std::string url;       // the form's as typed; logged in, the session's
  std::string username;  // the same
  std::string error;     // the error line; empty: none
  ErrorPlace error_place = ErrorPlace::none;
  HaStatus status = HaStatus::logged_out;
  bool is_busy = false;  // a login or a code on its way: fields, FIND, LOG IN and the pad take no tap

  // The form.
  bool has_password = false;  // the password field shows dots
  std::string url_hint;       // under URL, dim (Searching…, nothing found); an error under URL wins
  bool can_find = true;
  bool can_log_in = false;  // URL, user name and password typed, nothing in flight
  std::string log_in_text;  // LOG IN, or Logging in… while busy
  // The two-factor step.
  std::string code;
  std::string code_line;  // the hint, dim, or the error (error_place code), warn
  bool can_verify = false;
  // Logged in.
  std::string status_text;
  bool is_status_warn = false;  // unreachable
  std::string stats_note;       // warn, under STATUS: the stats sensors refused (not an administrator); empty: none
};

// last: the newest answer to a login this page sent (nullptr: none, or the owner left that login). Logged in when the
// service has a session; else the two-factor step after a needs_two_factor answer or a wrong code; else the form.
// is_stats_refused: Home Assistant refused the stats sensors, this run or kept for the saved login
// (reminder::HaStatsSender::is_stats_refused).
HaView make_ha_view(const HaService& service, const LoginOutcome* last, const HaEntry& entry = {},
                    bool is_stats_refused = false);

// Connected, Connecting, Unreachable, Not logged in.
std::string_view to_ha_status_text(HaStatus status);

// A login error's words (a copy row; refused names Home Assistant's reason).
std::string to_login_error_text(const LoginError& error);

// The Settings row's value (finding 18): connected, the host of the session's URL; not connected, the status word
// (Unreachable in warn); no session, Not logged in.
struct HaRowValue {
  std::string text;
  bool is_warn = false;
};
HaRowValue make_ha_row_value(const HaService& service);

}  // namespace home_assistant
