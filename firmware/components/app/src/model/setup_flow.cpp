#include "app/model/setup_flow.h"

#include <variant>

namespace app {
namespace {

template <class... Fs>
struct Overloaded : Fs... {
  using Fs::operator()...;
};
template <class... Fs>
Overloaded(Fs...) -> Overloaded<Fs...>;

}  // namespace

SetupState next_setup_state(SetupState state, const SetupEvent& event) {
  const SetupStep step = state.step;
  std::visit(
      Overloaded{
          [&](const BootWithoutNetwork&) {
            if (step == SetupStep::wifi_list) state.step = SetupStep::wifi_list;
          },
          [&](const BootWithNetwork&) {
            if (step != SetupStep::wifi_list) return;
            state.step = SetupStep::joining;
            state.is_saved_network_at_boot = true;
          },
          [&](const NetworkPicked& picked) {
            if (step != SetupStep::wifi_list) return;
            state.step = picked.is_locked ? SetupStep::wifi_password : SetupStep::joining;
            state.is_password_join = false;
          },
          [&](const PasswordEntered&) {
            if (step != SetupStep::wifi_password) return;
            state.step = SetupStep::joining;
            state.is_password_join = true;
          },
          [&](const TryAgain&) {
            if (step == SetupStep::wifi_unusable) state.step = SetupStep::joining;
          },
          [&](const JoinDone& done) {
            if (step != SetupStep::joining) return;
            const bool is_done = done.result == network::JoinResult::connected || state.is_saved_network_at_boot;
            if (is_done) {
              state.step = SetupStep::done;
            } else if (done.result == network::JoinResult::wrong_password && state.is_password_join) {
              state.step = SetupStep::wifi_password;
            } else {
              state.step = SetupStep::wifi_unusable;
            }
          },
          [&](const JoinTimedOut&) {
            if (step != SetupStep::joining) return;
            state.step = state.is_saved_network_at_boot ? SetupStep::done : SetupStep::wifi_unusable;
          },
          [&](const LinkConnected&) {
            if (step != SetupStep::done) state.step = SetupStep::done;
          },
          [&](const Back&) {
            if (step == SetupStep::wifi_password || step == SetupStep::wifi_unusable) state.step = SetupStep::wifi_list;
          }},
      event);
  return state;
}

std::string_view to_step_name(SetupStep step) {
  switch (step) {
    case SetupStep::wifi_list: return "wifi_list";
    case SetupStep::wifi_password: return "wifi_password";
    case SetupStep::wifi_unusable: return "wifi_unusable";
    case SetupStep::joining: return "joining";
    case SetupStep::done: return "done";
  }
  return "wifi_list";
}

}  // namespace app
