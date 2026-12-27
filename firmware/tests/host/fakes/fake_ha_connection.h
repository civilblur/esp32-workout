// Copied from esp32-music-display tests/host/fakes/fake_ha_connection.h at a4cb6b61; changed: the slimmed port: one watch map, emit, set_status, answer_call, posts
#pragma once

#include <cstddef>
#include <map>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "doctest/doctest.h"
#include "home_assistant/port/ha_connection.h"

// HaConnection for other slices' tests: records watches and requests; the test answers through emit, set_status,
// answer_call and the pending requests' callbacks.
class FakeHaConnection final : public home_assistant::HaConnection {
 public:
  struct PendingResource {
    std::string path;
    size_t max_bytes;
    home_assistant::BytesCallback on_done;
  };
  struct PendingPost {
    std::string path;
    std::string json_body;
    home_assistant::BytesCallback on_done;
    std::string log_path;
  };

  // By entity id, then watcher name ("" for a caller that watches alone).
  std::map<std::string, std::map<std::string, home_assistant::EntityCallback, std::less<>>, std::less<>> watches;
  std::vector<home_assistant::ServiceCall> calls;
  std::vector<PendingResource> resources;
  std::vector<PendingPost> posts;
  home_assistant::HaStatus status = home_assistant::HaStatus::logged_out;

  void start_entity_watch(std::string_view entity_id, home_assistant::EntityCallback on_change,
                          std::string_view watcher = {}) override {
    watches[std::string{entity_id}].insert_or_assign(std::string{watcher}, std::move(on_change));
  }
  void stop_entity_watch(std::string_view entity_id, std::string_view watcher = {}) override {
    const auto entity = watches.find(entity_id);
    if (entity == watches.end()) return;
    entity->second.erase(std::string{watcher});
    if (entity->second.empty()) watches.erase(entity);
  }
  void send_service_call(const home_assistant::ServiceCall& call, home_assistant::DoneCallback on_done) override {
    calls.push_back(call);
    call_callbacks_.push_back(std::move(on_done));
  }
  void fetch_resource(std::string path, size_t max_bytes, home_assistant::BytesCallback on_done) override {
    resources.push_back({std::move(path), max_bytes, std::move(on_done)});
  }
  void post_resource(std::string path, std::string json_body, home_assistant::BytesCallback on_done,
                     std::string log_path = {}) override {
    posts.push_back({std::move(path), std::move(json_body), std::move(on_done), std::move(log_path)});
  }
  home_assistant::HaStatus get_status() const override { return status; }

  // Gives `entity` to every watch of its id. The callbacks may start and stop watches.
  void emit(const home_assistant::EntityState& entity) {
    const auto found = watches.find(std::string_view{entity.entity_id});
    if (found == watches.end()) return;
    const auto callbacks = found->second;
    for (const auto& [watcher, on_change] : callbacks) on_change(entity);
  }

  void set_status(home_assistant::HaStatus new_status) {
    status = new_status;
    if (on_status_changed) on_status_changed(new_status);
  }

  // Answers the oldest service call not yet answered.
  void answer_call(shared::Result<void> result) {
    if (answered_count_ >= call_callbacks_.size()) {
      FAIL("FakeHaConnection::answer_call: no service call is waiting");
    }
    const auto on_done = std::move(call_callbacks_[answered_count_++]);
    if (on_done) on_done(result);
  }

 private:
  std::vector<home_assistant::DoneCallback> call_callbacks_;
  size_t answered_count_ = 0;
};
