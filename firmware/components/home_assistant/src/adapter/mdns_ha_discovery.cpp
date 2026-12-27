// Copied from esp32-music-display components/home_assistant/src/adapter/mdns_ha_discovery.cpp at a4cb6b61; changed: Scheduler given; discovered URLs checked and rebuilt; ESP_LOG, host and port only
// HaDiscovery over the mDNS component. Each fetch runs its blocking query on a short task; a mutex keeps one query
// at a time. mDNS runs only during a query: started before it, freed after it (its task, queue and sockets; its task's
// stack and memory are in PSRAM, sdkconfig.defaults).
#include "home_assistant/adapter/mdns_ha_discovery.h"

#include <cstdint>
#include <cstdio>
#include <map>
#include <mutex>
#include <utility>

#include "esp_err.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "home_assistant/model/ha_url.h"
#include "mdns.h"

namespace home_assistant {
namespace {

constexpr const char* kLogTag = "ha_mdns";
constexpr uint32_t kQueryTimeoutMs = 3000;
constexpr size_t kMaxAnswerCount = 4;
constexpr uint32_t kQueryStackBytes = 4 * 1024;
constexpr UBaseType_t kQueryPriority = 3;

std::mutex query_mutex;

using DiscoveredCallback = std::function<void(std::optional<std::string>)>;

// What one query task needs; it frees it.
struct Query {
  shared::Scheduler& loop;
  DiscoveredCallback on_done;
};

// One answer → URL: its TXT records (checked: nullopt when refused), else its IPv4 address and port.
std::optional<std::string> make_answer_url(const mdns_result_t& answer) {
  std::map<std::string, std::string> txt_records;
  for (size_t index = 0; index < answer.txt_count; ++index) {
    const mdns_txt_item_t& item = answer.txt[index];
    if (item.key != nullptr) txt_records[item.key] = item.value != nullptr ? item.value : "";
  }
  if (const auto value = make_discovered_url(txt_records)) {
    auto url = check_discovered_url(*value);
    if (!url) ESP_LOGW(kLogTag, "discovered URL refused");  // never the value: anyone on the LAN can send it
    return url;
  }
  for (const mdns_ip_addr_t* address = answer.addr; address != nullptr; address = address->next) {
    if (address->addr.type == ESP_IPADDR_TYPE_V4 && answer.port != 0) {
      char url[40];
      std::snprintf(url, sizeof url, "http://" IPSTR ":%u", IP2STR(&address->addr.u_addr.ip4),
                    static_cast<unsigned>(answer.port));
      return std::string{url};
    }
  }
  return std::nullopt;
}

std::optional<std::string> fetch_url_blocking() {
  const std::lock_guard lock(query_mutex);
  if (const esp_err_t started = mdns_init(); started != ESP_OK) {
    ESP_LOGW(kLogTag, "mdns_init failed: %s", esp_err_to_name(started));
    return std::nullopt;
  }
  mdns_result_t* answers = nullptr;
  if (mdns_query_ptr("_home-assistant", "_tcp", kQueryTimeoutMs, kMaxAnswerCount, &answers) != ESP_OK) {
    mdns_free();
    return std::nullopt;
  }
  std::optional<std::string> url;
  for (const mdns_result_t* answer = answers; answer != nullptr && !url; answer = answer->next) {
    url = make_answer_url(*answer);
  }
  mdns_query_results_free(answers);
  mdns_free();
  // Both kinds of URL are `scheme://host:port`: the log shows the host and port.
  ESP_LOGI(kLogTag, "discovered %s", url ? url->c_str() + url->find("//") + 2 : "nothing");
  return url;
}

void on_query_started(void* arg) {
  auto* query = static_cast<Query*>(arg);
  std::optional<std::string> url = fetch_url_blocking();
  query->loop.post_job([on_done = std::move(query->on_done), url = std::move(url)] { on_done(url); });
  delete query;
  vTaskDelete(nullptr);
}

}  // namespace

void MdnsHaDiscovery::fetch_discovered_url(std::function<void(std::optional<std::string>)> on_done) {
  auto* query = new Query{loop_, std::move(on_done)};
  if (xTaskCreate(on_query_started, "ha_mdns", kQueryStackBytes, query, kQueryPriority, nullptr) != pdPASS) {
    ESP_LOGW(kLogTag, "query task not created");
    loop_.post_job([on_done = std::move(query->on_done)] { on_done(std::nullopt); });
    delete query;
  }
}

}  // namespace home_assistant
