// The firmware (design "Architecture"): the crash count, the logs, NVS, the board, the journal and the training data,
// then the app (app::start_app) on the main loop, and app_main returns. The boot screen (GLOSSARY "Boot screen":
// "SIBYL SYSTEM OS V<x.y.z>", the boot lines) shows from the board's start; the app carries it on (the training log's
// count, the Wi-Fi join, the clock) until its first screen. Wi-Fi is the real radio
// (network::EspWifiRadio), every store is real NVS, and the clock is the system's, set by SNTP. After a crash the
// firmware writes a core dump to the coredump partition; after 3 crashes in a row it starts safe (GLOSSARY "Safe
// start"): no radio object is made at all, and every NVS store and the journal are read-only. The logs (log ring, event
// log; logbook/adapter/device_logbook.h) run from the first line. The serial console takes commands
// (app/model/serial_command.h: taps, `log-dump`, and in a test build `crash` and `erase-user-data`).
// Nothing here logs a network name or a password: the saved networks are counted, never named.
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <memory_resource>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include "app/app.h"
#include "app/model/record_time_source.h"
#include "app/model/serial_command.h"
#include "app/model/start_plan.h"
#include "app/serial_dispatch.h"
#include "board/board.h"
#include "board/crash_count.h"
#include "board/cxx_memory.h"
#include "board/serial_reader.h"
#include "bootloader_random.h"
#include "cJSON.h"
#include "display/model/display_settings.h"
#include "display/model/screen_rotation.h"
#include "display/service/screen_service.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_lvgl_port.h"
#include "esp_random.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "history/service/load_training.h"
#include "home_assistant/adapter/esp_http_client_adapter.h"
#include "home_assistant/adapter/mdns_ha_discovery.h"
#include "home_assistant/service/ha_media_source.h"
#include "home_assistant/service/ha_service.h"
#include "journal/adapter/journal_partition.h"
#include "journal/adapter/littlefs_journal_files.h"
#include "journal/adapter/worker_journal_writer.h"
#include "journal/service/journal.h"
#include "local_time/adapter/sntp_system_time.h"
#include "local_time/model/stockholm_time.h"
#include "local_time/service/clock_service.h"
#include "logbook/adapter/device_logbook.h"
#include "lvgl.h"
#include "media/service/no_media_source.h"
#include "network/adapter/esp_wifi_radio.h"
#include "network/service/network_store.h"
#include "reminder/model/takeover.h"
#include "reminder/service/ha_stats_sender.h"
#include "home_assistant/service/rest_alarm_sender.h"
#include "sdkconfig.h"
#include "settings/model/settings_rules.h"
#include "shared/adapter/esp_http_client.h"
#include "shared/adapter/esp_ws_client.h"
#include "shared/adapter/main_loop.h"
#include "shared/adapter/nvs_kv_store.h"
#include "shared/adapter/psram_memory.h"
#include "shared/adapter/system_clock.h"
#include "shared/service/read_only_kv_store.h"
#include "sync/model/server_address.h"
#include "sync/service/sync_service.h"
#include "trigger/service/trigger_service.h"
#include "ui_kit/adapter/partition_glyph_store.h"
#include "ui_kit/cjk_font.h"
#include "ui_kit/tokens.h"
#include "ui_kit/ui/boot_screen.h"

// No eFuses: these configs burn eFuses at build, flash or first boot, which can't be undone.
#if defined(CONFIG_NVS_ENCRYPTION) || defined(CONFIG_SECURE_BOOT) || defined(CONFIG_SECURE_FLASH_ENC_ENABLED) || \
    defined(CONFIG_SECURE_UART_ROM_DL_MODE) || defined(CONFIG_SECURE_DISABLE_ROM_DL_MODE) ||                     \
    defined(CONFIG_SECURE_ENABLE_SECURE_ROM_DL_MODE)
#error "eFuse-burning config set (NVS encryption, Secure Boot, flash encryption, ROM download mode): never"
#endif

namespace {

constexpr const char* kLogTag = "app";
// The health line's period (design "Crashes and watchdogs"); its first one also clears the crash count.
constexpr uint32_t kHealthPeriodMs = 10 * 60'000;
static_assert(kHealthPeriodMs >= app::kCrashCountClearMs);
// Memory lines once the first screens have settled: every 30 s for the first 2 min, each with the main loop's time
// since the last.
constexpr uint32_t kSettledMemoryMs = 30'000;
constexpr int32_t kSettledMemoryLines = 4;
#if defined(CONFIG_WORKOUT_TEST_COMMANDS)
constexpr bool kHasTestCommands = true;
#else
constexpr bool kHasTestCommands = false;
#endif

const char* to_reset_text(esp_reset_reason_t reason) {
  switch (reason) {
    case ESP_RST_POWERON: return "power on";
    case ESP_RST_SW: return "software";
    case ESP_RST_PANIC: return "panic";
    case ESP_RST_INT_WDT: return "interrupt watchdog";
    case ESP_RST_TASK_WDT: return "task watchdog";
    case ESP_RST_WDT: return "watchdog";
    case ESP_RST_BROWNOUT: return "brownout";
    case ESP_RST_DEEPSLEEP: return "deep sleep";
    default: return "other";
  }
}

// Internal RAM, and the part of it plain malloc can use (without the DMA / internal-only reserve).
constexpr uint32_t kInternalCaps = MALLOC_CAP_INTERNAL;
constexpr uint32_t kMallocCaps = MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT;

// One memory line in the form tools/summarize_log.py reads, e.g. "memory boot: internal free 98304 (lowest 90112,
// largest block 45056; for malloc 65536, lowest 57344), PSRAM free 3266184 (lowest 3100000), C++ 41000 (internal 0)".
// The largest block only when asked (before the app runs): finding it walks the heap with interrupts off, which costs
// the panel frames (docs/HARDWARE.md, "Avoiding screen drift").
void log_memory(const char* when, bool has_largest_block) {
  char largest[48] = "";
  if (has_largest_block) {
    std::snprintf(largest, sizeof(largest), ", largest block %u",
                  static_cast<unsigned>(heap_caps_get_largest_free_block(kInternalCaps)));
  }
  const board::CxxHeapUse cxx = board::get_cxx_heap_use();
  ESP_LOGI(kLogTag,
           "memory %s: internal free %u (lowest %u%s; for malloc %u, lowest %u), PSRAM free %u (lowest %u), C++ %u "
           "(internal %u)",
           when, static_cast<unsigned>(heap_caps_get_free_size(kInternalCaps)),
           static_cast<unsigned>(heap_caps_get_minimum_free_size(kInternalCaps)), largest,
           static_cast<unsigned>(heap_caps_get_free_size(kMallocCaps)),
           static_cast<unsigned>(heap_caps_get_minimum_free_size(kMallocCaps)),
           static_cast<unsigned>(heap_caps_get_free_size(MALLOC_CAP_SPIRAM)),
           static_cast<unsigned>(heap_caps_get_minimum_free_size(MALLOC_CAP_SPIRAM)),
           static_cast<unsigned>(cxx.psram_bytes + cxx.internal_bytes), static_cast<unsigned>(cxx.internal_bytes));
}

// The app's own lines (AppPorts::log) and the serial commands' answers. CONFIG_WORKOUT_CXX_MALLOC_RULE (memory
// diagnostics) adds the C++ bytes alive and internal RAM's free bytes to each, e.g. "... [C++ 41000, internal 53000]".
void log_app_line(std::string_view line) {
#if defined(CONFIG_WORKOUT_CXX_MALLOC_RULE)
  const board::CxxHeapUse cxx = board::get_cxx_heap_use();
  ESP_LOGI(kLogTag, "%.*s [C++ %u, internal %u]", static_cast<int>(line.size()), line.data(),
           static_cast<unsigned>(cxx.psram_bytes + cxx.internal_bytes),
           static_cast<unsigned>(heap_caps_get_free_size(kInternalCaps)));
#else
  ESP_LOGI(kLogTag, "%.*s", static_cast<int>(line.size()), line.data());
#endif
}

// cJSON's nodes and printed text in PSRAM (internal RAM only when PSRAM is full), as esp32-music-display's
// start_json_memory: JSON never churns the scarce internal RAM. Freed with plain free, which takes a block from either
// heap.
void start_json_memory() {
  cJSON_Hooks hooks{};
  hooks.malloc_fn = [](size_t size) -> void* {
    void* block = heap_caps_malloc(size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    return block != nullptr ? block : std::malloc(size);
  };
  hooks.free_fn = [](void* block) { std::free(block); };
  cJSON_InitHooks(&hooks);
}

// A safe start's radio: no Wi-Fi at all (design "Crashes and watchdogs"), so the driver is never started. The safe
// start's screen asks nothing of it.
class NoWifiRadio final : public network::WifiRadio {
 public:
  void start_scan() override {}
  void start_join(const network::WifiCredentials&) override {}
  void stop_join() override {}
  void stop_radio() override {}
  void start_radio() override {}
};

// A new journal's writer id: 16 random bytes. Before the Wi-Fi radio starts, so the hardware RNG takes its entropy
// from the bootloader's source, which must be off again before the radio (or the ADC) is used.
journal::WriterId draw_writer_id() {
  journal::WriterId id;
  bootloader_random_enable();
  esp_fill_random(id.bytes.data(), id.bytes.size());
  bootloader_random_disable();
  return id;
}

const char* to_state_text(journal::JournalState state) {
  switch (state) {
    case journal::JournalState::ok: return "ok";
    case journal::JournalState::read_only: return "read only";
    case journal::JournalState::unavailable: return "unavailable";
  }
  return "unavailable";
}

// An NVS namespace as the app gets it: read-only in a safe start (app/model/start_plan.h, is_stores_read_only).
struct AppNvsStore {
  AppNvsStore(const char* name_space, bool is_read_only) : nvs(name_space), is_read_only(is_read_only) {}
  shared::KvStore& get() {
    if (is_read_only) return read_only;
    return nvs;
  }
  shared::NvsKvStore nvs;
  const bool is_read_only;
  shared::ReadOnlyKvStore read_only{nvs};
};

// The app's adapters and stores, made once and never freed: the app runs until power-off.
struct Device {
  // The radio is made before the network service that holds it (member order): none at all in a safe start.
  Device(bool is_safe_start, bool is_stores_read_only, journal::Journal& opened_journal)
      : wifi_radio(is_safe_start ? nullptr : new network::EspWifiRadio(loop, network::read_default_device_name())),
        app_store("app", is_stores_read_only),
        network_store("network", is_stores_read_only),
        clock_store("clock", is_stores_read_only),
        sync_store("sync", is_stores_read_only),
        home_assistant_store("home_assistant", is_stores_read_only),
        display_store(display::kDisplayStoreNamespace, is_stores_read_only),
        trigger_store("trigger", is_stores_read_only),
        ha_notify_store(reminder::kHaStatsNamespace, is_stores_read_only),
        reminder_store(reminder::kReminderNamespace, is_stores_read_only),
        journal(opened_journal) {
    ha_service.log = log_app_line;
    // Settings → SCREEN → Screen rotation, on the main loop (it holds the LVGL lock).
    screen.set_rotation = [](int32_t rotation_deg) { board::set_display_rotation_deg(rotation_deg); };
    rest_alarm.get_speaker_content_id = [this](std::string_view entity_id) {
      return ha_media.get_speaker_content_id(entity_id);
    };
    rest_alarm.get_server_url = [this] {
      const std::optional<server_sync::ServerAddress> address = sync.get_server_address();
      return address ? server_sync::to_base_url(*address) : std::string();
    };
    // On the main loop, which holds the LVGL lock.
    rest_alarm.get_touch_idle_ms = [] { return static_cast<int64_t>(lv_display_get_inactive_time(nullptr)); };
    rest_alarm.log = log_app_line;
  }
  network::WifiRadio& get_radio() {
    if (wifi_radio != nullptr) return *wifi_radio;
    return no_radio;
  }

  shared::MainLoop loop;
  shared::SystemClock clock_source;  // the wall clock too: the system time SNTP sets
  local_time::SntpSystemTime sntp;
  network::EspWifiRadio* wifi_radio;  // the Wi-Fi driver; none in a safe start
  NoWifiRadio no_radio;
  // Real NVS: the network the owner joins on the device stays saved through every flash.
  AppNvsStore app_store;
  AppNvsStore network_store;
  AppNvsStore clock_store;
  AppNvsStore sync_store;  // the server's address and the device token
  AppNvsStore home_assistant_store;  // the Home Assistant session (GLOSSARY "Home Assistant session")
  AppNvsStore display_store;  // the screen's settings (display/model/display_settings.h)
  AppNvsStore trigger_store;  // the session auto workout music last ran for
  AppNvsStore ha_notify_store;  // the stats sensors' kept refusal (the old reminder days are never read again)
  AppNvsStore reminder_store;   // the reminder takeover's dismissal
  local_time::ClockService clock_service{clock_source, loop, clock_store.get(), sntp};
  network::NetworkService network_service{get_radio(), network_store.get(), loop};
  journal::Journal& journal;
  journal::WorkerJournalWriter journal_writer{journal, loop};
  history::TrainingStore training{journal_writer};
  // Its worker task takes the requests off the main loop. Nothing is sent in a safe start (sync is never started).
  shared::EspHttpClient http;
  server_sync::SyncService sync{{
      .http = http,
      .journal = journal_writer,
      .training = training,
      .store = sync_store.get(),
      .scheduler = loop,
      .record_time = app::make_record_time_source(clock_service, clock_source, journal_writer),
      .device_name = network::read_default_device_name(),
      .log = log_app_line,
  }};
  // The changes channel: its own WebSocket and task (D3: nothing waits for it). The app starts it with sync; in a safe
  // start never.
  shared::EspWsClient changes_ws{loop};
  server_sync::ChangesChannel changes{changes_ws, sync, loop, [this] { return sync.get_channel_target(); }};
  // Home Assistant: its own HTTP worker (D3: never behind the server's), its WebSocket and mDNS. The app starts the
  // service at the first link up (app/service/ha_start.h); in a safe start never, so nothing connects (the worker task
  // is made all the same).
  home_assistant::EspHttpClient ha_http{loop};
  shared::EspWsClient ha_ws{loop};
  home_assistant::MdnsHaDiscovery ha_discovery{loop};
  home_assistant::HaService ha_service{ha_http, ha_ws, ha_discovery, home_assistant_store.get(), clock_source, loop};
  // The screen's rules on the main loop, which holds the LVGL lock (lv_display_get_inactive_time: the last touch);
  // made after ha_service, whose entity watches it takes.
  display::ScreenService screen{ha_service,
                                display_store.get(),
                                clock_source,
                                loop,
                                [](float level_pct) { board::set_backlight_level(level_pct); },
                                [] { return static_cast<int64_t>(lv_display_get_inactive_time(nullptr)); },
                                [this] { return clock_service.is_known(); },
                                [this] { return local_time::to_stockholm(clock_source.get_unix_s()).minute_of_day; }};
  // The app's media port (AppPorts::media): Home Assistant's media player, made after ha_service, whose watch it takes.
  home_assistant::HaMediaSource ha_media{ha_service, clock_source, loop};
  trigger::TriggerService triggers{ha_service, trigger_store.get(), loop};
  // The stats sensors to Home Assistant (AppPorts::ha_stats). The saved login names whose stats refusal is kept (never
  // logged).
  reminder::HaStatsSender ha_stats{ha_service, ha_notify_store.get(), [this] {
                                     return home_assistant::HaLogin{.ha_url = ha_service.get_ha_url(),
                                                                    .username = ha_service.get_username()};
                                   }};
  // The rest alarm on Home Assistant (AppPorts::rest_alarm); the sound's URL is on sync's server address, the
  // announcement's check reads ha_media's player.
  home_assistant::RestAlarmSender rest_alarm{ha_service, loop};
};

// Loads the seeds and the journal into the training store, on app_main before anything is queued, then hands the
// writer the journal's values. new_writer_id is used only by a journal that has none yet. Returns the records replayed
// (the boot screen's TRAINING LOG).
int32_t open_training(Device& made, const journal::JournalMount& mount, const journal::WriterId& new_writer_id,
                      int64_t started_us) {
  int32_t record_count = 0;
  if (mount.state == journal::JournalState::ok) {
    const auto opened = history::load_training(made.journal, made.training,
                                               [&new_writer_id] { return new_writer_id; }, &record_count);
    if (!opened) ESP_LOGE(kLogTag, "journal: open failed: %s", shared::to_error_name(opened.error()).data());
  } else {
    history::load_seeds(made.training);  // the journal stays unopened and unavailable
    made.training.finish_load();
  }
  const journal::Journal& journal = made.journal;
  ESP_LOGI(kLogTag, "journal: %s, %d records, %d skipped, writer %.8s, %d ms", to_state_text(journal.get_status().state),
           static_cast<int>(record_count), static_cast<int>(journal.get_skipped_line_count()),
           journal.get_writer().to_hex().c_str(), static_cast<int>((esp_timer_get_time() - started_us) / 1000));
  made.journal_writer.refresh_status();
  return record_count;
}

Device* device = nullptr;

// How many networks NVS `network/wifi` holds: a count, never a name or a password.
void log_saved_networks() {
  shared::NvsKvStore nvs_network{"network"};
  if (const shared::Result<std::string> stored = nvs_network.read_string("wifi");
      !stored && stored.error() == shared::Error::not_found) {
    ESP_LOGI(kLogTag, "saved Wi-Fi: NVS network/wifi: none");
    return;
  }
  network::NetworkStore store{nvs_network};
  const auto saved = store.read_networks();
  if (saved) {
    ESP_LOGI(kLogTag, "saved Wi-Fi: NVS network/wifi: %u network(s)", static_cast<unsigned>(saved->size()));
  } else {
    ESP_LOGW(kLogTag, "saved Wi-Fi: NVS network/wifi unreadable: %s", shared::to_error_name(saved.error()).data());
  }
}

// The journal writer task's least free stack so far, with each settle line.
void log_journal_task_stack() {
  ESP_LOGI(kLogTag, "journal task: stack %u of %u B never used",
           static_cast<unsigned>(device->journal_writer.get_unused_stack_bytes()),
           static_cast<unsigned>(journal::WorkerJournalWriter::kTaskStackBytes));
}

// The health line's Wi-Fi part (design "Crashes and watchdogs"): the signal while connected.
void log_wifi_health() {
  if (device->wifi_radio == nullptr) return;
  const network::WifiTelemetry telemetry = device->wifi_radio->get_wifi_telemetry();
  if (telemetry.rssi_dbm) {
    ESP_LOGI(kLogTag, "health wifi: rssi %d dBm, address %s", static_cast<int>(*telemetry.rssi_dbm),
             telemetry.ip_address.c_str());
  } else {
    ESP_LOGI(kLogTag, "health wifi: not connected");
  }
}

// The settled memory line number `line` (1 to kSettledMemoryLines), e.g. "memory 60 s: ..." then "loop 60 s: 120 jobs,
// busy 2100 ms, longest 310 ms" (since the last loop line, or since the start).
void post_settled_memory_job(int32_t line) {
  device->loop.post_delayed_job(kSettledMemoryMs, [line] {
    char when[16];
    std::snprintf(when, sizeof(when), "%d s", static_cast<int>(line * kSettledMemoryMs / 1000));
    log_memory(when, false);
    const shared::JobTime job_time = device->loop.take_job_time();
    ESP_LOGI(kLogTag, "loop %s: %u jobs, busy %u ms, longest %u ms", when, static_cast<unsigned>(job_time.job_count),
             static_cast<unsigned>(job_time.busy_ms), static_cast<unsigned>(job_time.longest_ms));
    log_journal_task_stack();
    if (line < kSettledMemoryLines) post_settled_memory_job(line + 1);
  });
}

// The health line every 10 min (design "Crashes and watchdogs"), from a main-loop job. A normal start that runs this
// long clears the crash count; a safe start keeps it (only its restart clears it).
void post_health_job(bool is_safe_start) {
  device->loop.post_delayed_job(kHealthPeriodMs, [is_safe_start] {
    if (!is_safe_start) board::clear_crash_count();
    const int64_t up_min = esp_timer_get_time() / 60'000'000;
    char when[32];
    std::snprintf(when, sizeof(when), "health up %dh%02dm", static_cast<int>(up_min / 60), static_cast<int>(up_min % 60));
    log_memory(when, false);
    log_wifi_health();
    ESP_LOGI(kLogTag, "health loop: stack %u of %u B never used",
             static_cast<unsigned>(device->loop.get_unused_stack_bytes()),
             static_cast<unsigned>(shared::kMainLoopStackBytes));
    post_health_job(is_safe_start);
  });
}

// `erase-user-data` (test builds): every NVS namespace of the app erased; returns how many could not be.
int32_t erase_user_data() {
  int32_t failed_count = 0;
  // The command is the way out of a bad stored value, so it erases in a safe start too: past the read-only wrappers.
  for (shared::NvsKvStore* store : {&device->app_store.nvs, &device->network_store.nvs, &device->clock_store.nvs,
                                    &device->sync_store.nvs, &device->home_assistant_store.nvs,
                                    &device->display_store.nvs, &device->trigger_store.nvs,
                                    &device->ha_notify_store.nvs, &device->reminder_store.nvs}) {
    if (!store->erase_all_keys()) ++failed_count;
  }
  return failed_count;
}

// The serial reader's commands (its own task) onto the main loop.
void on_serial_command(app::SerialCommand command) {
  device->loop.post_job([command = std::move(command)] { app::run_serial_command(command); });
}

}  // namespace

extern "C" void app_main() {
  // std::pmr containers that aren't given a resource (Home Assistant's entity states and watches) live in PSRAM: their
  // many small strings would otherwise land in the chip's scarce RAM (as esp32-music-display's app_main). First, before
  // anything that holds one is made (HaService, in Device).
  std::pmr::set_default_resource(shared::get_psram_memory());
  // The Wi-Fi driver logs "connected with <network name>" at info level: nothing may log a network name.
  esp_log_level_set("wifi", ESP_LOG_WARN);
  // First: the crash count, then the logs (the boot record carries the count).
  const board::CrashStart crash_start = board::read_crash_start();
  logbook::start_logbook(crash_start.crashes_in_a_row);
  ESP_LOGI(kLogTag, "%s", ui_kit::boot_heading_text().c_str());
  ESP_LOGI(kLogTag, "reset reason: %s, crashes in a row %d", to_reset_text(esp_reset_reason()),
           static_cast<int>(crash_start.crashes_in_a_row));
  if (crash_start.is_safe_start) {
    ESP_LOGW(kLogTag, "safe start (%d crashes)", static_cast<int>(crash_start.crashes_in_a_row));
  }
  board::wait_after_crashes_before_display();
  if (!shared::start_nvs(!crash_start.is_safe_start)) {
    ESP_LOGE(kLogTag, "NVS unusable: every setting read and write fails this run");
  }
  start_json_memory();
  board::start_board();
  {  // the theme before the first screen (the boot screen)
    const shared::NvsKvStore theme_store{"app"};
    if (settings::read_theme(theme_store) == settings::Theme::light) {
      ui_kit::set_appearance(ui_kit::Appearance::light);
    }
  }
  if (lvgl_port_lock(0)) {  // the boot screen shows from here until start_app's first screen
    {  // the CJK fallback (media metadata) before any screen: its index from the fonts partition into PSRAM
      static const ui_kit::PartitionGlyphStore glyph_store;
      const ui_kit::CjkFontStart started = ui_kit::start_cjk_font(glyph_store);
      if (started == ui_kit::CjkFontStart::started) {
        ESP_LOGI(kLogTag, "cjk font: %u B kept", static_cast<unsigned>(ui_kit::get_cjk_font_bytes()));
      } else {
        ESP_LOGW(kLogTag, "cjk font: not started, %s; CJK shows boxes", ui_kit::to_cjk_font_start_text(started));
      }
    }
    {  // GLOSSARY "Screen rotation": turned before the first screen, also in a safe start (as the theme)
      shared::NvsKvStore rotation_store{display::kDisplayStoreNamespace};
      board::set_display_rotation_deg(display::read_rotation_deg(shared::SettingsStore{rotation_store}));
    }
    app::show_boot_screen({.is_safe_start = crash_start.is_safe_start, .crashes_in_a_row = crash_start.crashes_in_a_row});
    lvgl_port_unlock();
    ESP_LOGI(kLogTag, "boot screen shown");
  } else {
    ESP_LOGE(kLogTag, "boot screen: the LVGL lock was not taken");
  }
  // Not in a safe start: a crash there must lead to the 30 min wait, not to another safe start at once.
  if (!crash_start.is_safe_start) board::note_display_started();
  log_memory("boot", true);
  log_saved_networks();

  const app::StartMode start_mode = crash_start.is_safe_start ? app::StartMode::safe : app::StartMode::normal;
  const journal::WriterId new_writer_id = draw_writer_id();
  const bool is_stores_read_only =
      app::make_start_plan({.is_safe_start = crash_start.is_safe_start}).is_stores_read_only;
  const int64_t journal_started_us = esp_timer_get_time();
  const journal::JournalMount mount = journal::mount_journal(!is_stores_read_only);
  // The journal, made here and nowhere else (once per start, never freed); a safe start writes nothing to it.
  auto* journal_files = new journal::LittlefsJournalFiles;
  auto* journal = new journal::Journal(*journal_files, is_stores_read_only);
  device = new Device(crash_start.is_safe_start, is_stores_read_only, *journal);
  const int32_t record_count = open_training(*device, mount, new_writer_id, journal_started_us);
  // What the journal and the training store cost: this task's least free stack so far (bytes) and the memory left.
  ESP_LOGI(kLogTag, "app_main: stack %u of %u B never used", static_cast<unsigned>(uxTaskGetStackHighWaterMark(nullptr)),
           static_cast<unsigned>(CONFIG_ESP_MAIN_TASK_STACK_SIZE));
  log_memory("training loaded", false);
  device->loop.start();
  device->loop.post_job([start_mode, is_safe_start = crash_start.is_safe_start, record_count] {
    app::start_serial_dispatch({.scheduler = device->loop,
                                .log = log_app_line,
                                .on_touch_edge = nullptr,
                                .log_memory = [] { log_memory("serial", false); },
                                .network = &device->network_service,
                                .restart = [] { esp_restart(); },  // the logbook's shutdown handler writes the batch first
                                .erase_user_data = kHasTestCommands ? std::function<int32_t()>(erase_user_data)
                                                                    : std::function<int32_t()>()});
    static logbook::NullEventLog no_event_log;  // the event log is off without the `log` partition
    // The screen's Home Assistant choices and the media entities come from the ha_settings record: a normal start
    // hands them on (and moves plan 6b's choices out of NVS `display` once), then every change of the record
    // (app/service/ha_settings_controller.h). A safe start has no player (Home Assistant never connects).
    static media::NoMediaSource no_media;
    std::function<void(const home_assistant::MediaWatch&)> set_media_entities;
    if (!is_safe_start) {
      set_media_entities = [](const home_assistant::MediaWatch& watch) { device->ha_media.set_entities(watch); };
    }
    logbook::EventLog* event_log = logbook::get_event_log();
    app::start_app({.network = device->network_service,
                    .store = device->app_store.get(),
                    .clock = device->clock_service,
                    .event_log = event_log != nullptr ? *event_log : no_event_log,
                    .start_mode = start_mode,
                    .scheduler = device->loop,
                    .wall_clock = device->clock_source,
                    .training = device->training,
                    .media = is_safe_start ? static_cast<media::MediaSource&>(no_media)
                                           : static_cast<media::MediaSource&>(device->ha_media),
                    .set_media_entities = set_media_entities,
                    .sync = device->sync,
                    .home_assistant = device->ha_service,
                    // The media source, and the notifier: a connect (stats sensors again, the retry gap over) and a
                    // log-out (the stats refusal ends: another user may log in). Ruling R28: HaService's
                    // on_status_changed stays the app's.
                    .on_ha_status =
                        [](home_assistant::HaStatus status) {
                          device->ha_media.set_status(status);
                          if (status == home_assistant::HaStatus::connected) device->ha_stats.on_connected();
                          if (status == home_assistant::HaStatus::logged_out) device->ha_stats.on_logged_out();
                        },
                    .triggers = device->triggers,
                    .screen = device->screen,
                    .display_store = device->display_store.get(),
                    .record_time = app::make_record_time_source(device->clock_service, device->clock_source,
                                                                device->journal_writer),
                    .restart = [] { esp_restart(); },
                    .log = log_app_line,
                    .record_count = record_count,
                    .ha_stats = is_safe_start ? nullptr : &device->ha_stats,
                    .reminder_store = is_safe_start ? nullptr : &device->reminder_store.get(),
                    .rest_alarm = is_safe_start ? nullptr : &device->rest_alarm,
                    .changes = &device->changes});
    ESP_LOGI(kLogTag, "app started; free heap %u, %s", static_cast<unsigned>(esp_get_free_heap_size()),
             is_safe_start ? "safe start" : "live Wi-Fi, SNTP clock");
    log_memory("app started", true);
  });
  board::start_serial_reader(kHasTestCommands, on_serial_command);
  post_settled_memory_job(1);
  post_health_job(crash_start.is_safe_start);
}
