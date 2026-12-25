// ServerController: see server_controller.h.
#include "server_controller.h"

#include <utility>

#include "copy/copy.h"
#include "copy/time_text.h"
#include "local_time/model/stockholm_time.h"

namespace app::ui {
namespace {

std::string get_words(copy::CopyId id) { return std::string(copy::get_copy(id, copy::Language::en)); }

}  // namespace

std::string get_synced_clock_text(const server_sync::SyncStatus& status) {
  if (!status.synced_at_unix_s) return {};
  return copy::to_clock_text(local_time::to_stockholm(*status.synced_at_unix_s).minute_of_day);
}

ServerController::ServerController(const AppPorts& ports, Hooks hooks) : ports_(ports), hooks_(std::move(hooks)) {}

ServerController::~ServerController() { *alive_ = false; }

void ServerController::open() { show_server(); }

void ServerController::refresh() {
  if (shown_ == Shown::server) server_sync::update_server_page(server_page_, make_view());
}

server_sync::ServerView ServerController::make_view() const {
  const server_sync::SyncStatus status = ports_.sync.get_status();
  server_sync::ServerView view =
      server_sync::make_server_view(status, ports_.sync.get_server_address(), get_synced_clock_text(status));
  if (has_unpair_failed_) view.notice = get_words(copy::CopyId::save_failed);
  return view;
}

void ServerController::post(std::function<void()> then) {
  ports_.scheduler.post_job(
      [this, alive = std::weak_ptr<bool>(alive_), page = page_number_, then = std::move(then)] {
        if (!alive.expired() && page == page_number_) then();
      });
}

std::function<void()> ServerController::on_tap(std::function<void()> then) {
  return [this, alive = std::weak_ptr<bool>(alive_), page = page_number_ + 1, then = std::move(then)] {
    if (!alive.expired() && page == page_number_) post(then);
  };
}

void ServerController::count_page(Shown shown, lv_obj_t* screen) {
  shown_ = shown;
  ++page_number_;
  if (hooks_.on_page) hooks_.on_page(lv_obj_get_child(screen, 0));
}

void ServerController::show(Shown shown) {
  if (shown == Shown::pairing) {
    show_pairing();
  } else {
    show_server();
  }
}

void ServerController::show_server() {
  entry_ = {};
  server_sync::ServerPageCallbacks callbacks;
  callbacks.on_back = on_tap(hooks_.on_close);
  callbacks.on_address = on_tap([this] { show_address(Shown::server, Shown::server); });
  callbacks.on_pair = on_tap([this] {
    has_unpair_failed_ = false;
    if (ports_.sync.get_server_address()) {
      show_pairing();
    } else {
      show_address(Shown::server, Shown::pairing);
    }
  });
  // The confirm opens over the page at once: it is no page change.
  const uint32_t page = page_number_ + 1;
  callbacks.on_unpair = [this, alive = std::weak_ptr<bool>(alive_), page] {
    if (alive.expired() || page != page_number_) return;
    server_sync::open_unpair_confirm(server_page_, [this, alive, page] {
      if (!alive.expired() && page == page_number_) post([this] { unpair(); });
    });
  };
  server_page_ = server_sync::open_server_page(make_view(), callbacks);
  count_page(Shown::server, server_page_.screen);
}

void ServerController::unpair() {
  has_unpair_failed_ = !ports_.sync.unpair();
  show_server();
}

void ServerController::show_pairing() {
  entry_ = {};
  server_sync::PairingPageCallbacks callbacks;
  callbacks.on_back = on_tap([this] { show_server(); });
  callbacks.on_set_address = on_tap([this] { show_address(Shown::pairing, Shown::pairing); });
  // Typed in the key's own event: nothing is deleted by it.
  const uint32_t page = page_number_ + 1;
  callbacks.on_digit = [this, alive = std::weak_ptr<bool>(alive_), page](char digit) {
    if (!alive.expired() && page == page_number_) type_digit(digit);
  };
  callbacks.on_delete = [this, alive = std::weak_ptr<bool>(alive_), page] {
    if (!alive.expired() && page == page_number_) delete_digit();
  };
  pairing_page_ = server_sync::open_pairing_page(server_sync::make_pairing_view(entry_), callbacks);
  count_page(Shown::pairing, pairing_page_.screen);
}

void ServerController::update_pairing() {
  server_sync::update_pairing_page(pairing_page_, server_sync::make_pairing_view(entry_));
}

void ServerController::type_digit(char digit) {
  const bool was_ready = server_sync::is_ready_to_pair(entry_);
  entry_ = server_sync::press_digit(std::move(entry_), digit);
  update_pairing();
  // The last digit pairs at once.
  if (!was_ready && server_sync::is_ready_to_pair(entry_)) post([this] { send_code(); });
}

void ServerController::delete_digit() {
  entry_ = server_sync::press_delete(std::move(entry_));
  update_pairing();
}

void ServerController::send_code() {
  if (!server_sync::is_ready_to_pair(entry_)) return;  // deleted again, or sent already
  entry_.step = server_sync::PairingStep::pairing;
  update_pairing();
  ports_.sync.pair(entry_.digits, [this, alive = std::weak_ptr<bool>(alive_),
                                   page = page_number_](server_sync::PairResult result) {
    if (!alive.expired() && page == page_number_) apply_pair_result(result);
  });
}

// From a posted job (SyncService's answer).
void ServerController::apply_pair_result(server_sync::PairResult result) {
  using server_sync::PairingStep;
  using server_sync::PairResult;
  switch (result) {
    case PairResult::paired: return show_server();
    case PairResult::wrong_code: entry_.step = PairingStep::wrong; break;
    case PairResult::no_server: entry_.step = PairingStep::no_server; break;
    case PairResult::failed: entry_.step = PairingStep::failed; break;
  }
  update_pairing();
}

void ServerController::show_address(Shown back_to, Shown save_to) {
  has_unpair_failed_ = false;
  entry_ = {};
  const auto address = ports_.sync.get_server_address();
  const uint32_t page = page_number_ + 1;
  address_page_ = server_sync::open_address_page(
      address ? server_sync::to_shown_text(*address) : std::string(), on_tap([this, back_to] { show(back_to); }),
      [this, alive = std::weak_ptr<bool>(alive_), page, save_to](std::string typed) {
        if (alive.expired() || page != page_number_) return;
        post([this, typed = std::move(typed), save_to] { save_address(typed, save_to); });
      });
  count_page(Shown::address, address_page_.screen);
}

void ServerController::save_address(const std::string& typed, Shown save_to) {
  const auto address = server_sync::parse_server_address(typed);
  if (!address) {
    server_sync::show_address_problem(address_page_, get_words(copy::CopyId::address_invalid));
    return;
  }
  if (!ports_.sync.set_server_address(*address)) {
    server_sync::show_address_problem(address_page_, get_words(copy::CopyId::save_failed));
    return;
  }
  show(save_to);
}

}  // namespace app::ui
