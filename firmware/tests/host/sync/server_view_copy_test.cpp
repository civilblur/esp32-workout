#include <doctest/doctest.h>

#include "sync/ui/server_view.h"

namespace {

using server_sync::PairingStep;
using server_sync::SyncState;
using server_sync::SyncStatus;

}  // namespace

TEST_CASE("server_view_copy.not_paired") {
  const server_sync::ServerView view = server_sync::make_server_view({}, std::nullopt, {});
  CHECK(view.address_text == "Not set");
  CHECK(view.status_text == "Not paired");
  CHECK_FALSE(view.notice);
  CHECK_FALSE(view.is_paired);
}

TEST_CASE("server_view_copy.paired") {
  SyncStatus status;
  status.state = SyncState::synced;
  const auto address = server_sync::parse_server_address("192.168.1.20");
  const server_sync::ServerView view = server_sync::make_server_view(status, address, "09:41");
  CHECK(view.address_text == "192.168.1.20:8787");
  CHECK(view.status_text == "Synced 09:41");
  CHECK_FALSE(view.notice);
  CHECK(view.is_paired);
}

TEST_CASE("server_view_copy.notices") {
  SyncStatus status;
  status.is_rejected = true;
  server_sync::ServerView view = server_sync::make_server_view(status, std::nullopt, {});
  CHECK(view.notice == "The server no longer accepts this screen. Pair it again.");
  CHECK_FALSE(view.is_paired);
  status.refused_record_count = 2;  // the rejection is what the owner must act on first
  view = server_sync::make_server_view(status, std::nullopt, {});
  CHECK(view.notice == "The server no longer accepts this screen. Pair it again.");
  status.is_rejected = false;
  status.state = SyncState::synced;
  view = server_sync::make_server_view(status, std::nullopt, {});
  CHECK(view.notice == "2 changes were refused by the server and stay on this screen.");
  status.refused_record_count = 1;
  view = server_sync::make_server_view(status, std::nullopt, {});
  CHECK(view.notice == "1 change was refused by the server and stays on this screen.");
}

TEST_CASE("server_view_copy.pairing_steps") {
  struct Case {
    PairingStep step;
    const char* message;
    bool is_warn;
  };
  const Case cases[] = {{PairingStep::typing, "Find it in the web app under Settings", false},
                        {PairingStep::pairing, "Pairing\xE2\x80\xA6", false},
                        {PairingStep::wrong, "Wrong code. Get a new one in the web app", true},
                        {PairingStep::no_server, "Server not found on this network", true},
                        {PairingStep::failed, "Pairing failed. Try again", true}};
  for (const Case& wanted : cases) {
    const server_sync::PairingView view = server_sync::make_pairing_view({"417", wanted.step});
    CHECK(view.message == wanted.message);
    CHECK(view.is_message_warn == wanted.is_warn);
    CHECK(view.shows_set_address == (wanted.step == PairingStep::no_server));
    CHECK(view.is_pad_enabled == (wanted.step != PairingStep::pairing));
    CHECK(view.boxes.is_wrong == (wanted.step == PairingStep::wrong));
    CHECK(view.boxes.has_caret == (wanted.step == PairingStep::typing));
    CHECK(view.boxes.digits == "417");
    CHECK(view.boxes.length == 6);
  }
}
