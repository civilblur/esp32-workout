#include "shared/adapter/secret_log_levels.h"

#include "esp_log.h"
#include "shared/model/secret_log_tags.h"

namespace shared {

void hold_secret_log_tags() {
  for (const char* tag : kSecretLogTags) {
    if (esp_log_level_get(tag) > ESP_LOG_INFO) esp_log_level_set(tag, ESP_LOG_INFO);
  }
}

}  // namespace shared
