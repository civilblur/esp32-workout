#include "journal/adapter/journal_partition.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <utility>
#include <vector>

#include "esp_littlefs.h"
#include "esp_log.h"
#include "esp_partition.h"
#include "journal/model/mount_rule.h"

namespace journal {
namespace {

constexpr const char* kLogTag = "journal";
constexpr size_t kFirstBlocksBytes = 2 * 4096;  // LittleFS's superblock pair

// False too when the partition cannot be read: unread is not blank.
bool are_first_blocks_blank() {
  const esp_partition_t* partition =
      esp_partition_find_first(ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_ANY, kJournalPartitionLabel);
  if (partition == nullptr) return false;
  std::vector<uint8_t> blocks(kFirstBlocksBytes);
  if (esp_partition_read(partition, 0, blocks.data(), blocks.size()) != ESP_OK) return false;
  return std::all_of(blocks.begin(), blocks.end(), [](uint8_t byte) { return byte == 0xFF; });
}

esp_err_t register_journal() {
  esp_vfs_littlefs_conf_t config{};
  config.base_path = kJournalBasePath;
  config.partition_label = kJournalPartitionLabel;
  config.format_if_mount_failed = false;
  return esp_vfs_littlefs_register(&config);
}

// For the log: the way out when the partition holds no journal.
constexpr const char* kRecoveryHint = "; if it holds no journal: `device.sh journal-init` (docs/DEVELOPMENT.md)";

JournalMount make_unavailable(std::string reason) {
  ESP_LOGE(kLogTag, "unavailable: %s", reason.c_str());
  return {.state = JournalState::unavailable, .reason = std::move(reason)};
}

}  // namespace

JournalMount mount_journal(bool may_format) {
  const esp_err_t mounted = register_journal();
  const bool did_mount = mounted == ESP_OK;
  const MountAction action = decide_mount(did_mount, !did_mount && are_first_blocks_blank());
  if (action == MountAction::use) return {.state = JournalState::ok, .reason = {}};
  const std::string cause = std::string("mount failed (") + esp_err_to_name(mounted) + ")";
  if (action == MountAction::leave_untouched) {
    return make_unavailable(cause + ", the partition is left as it is" + kRecoveryHint);
  }
  if (!may_format) return make_unavailable(cause + ", a blank partition is not formatted in a safe start");

  ESP_LOGI(kLogTag, "formatting the blank partition");
  if (const esp_err_t formatted = esp_littlefs_format(kJournalPartitionLabel); formatted != ESP_OK) {
    return make_unavailable(std::string("format failed (") + esp_err_to_name(formatted) + ")" + kRecoveryHint);
  }
  if (const esp_err_t again = register_journal(); again != ESP_OK) {
    return make_unavailable(std::string("mount after format failed (") + esp_err_to_name(again) + ")" + kRecoveryHint);
  }
  return {.state = JournalState::ok, .reason = {}};
}

}  // namespace journal
