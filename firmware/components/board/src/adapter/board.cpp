// The Guition ESP32-4848S040's display, touch and backlight, copied from esp32-music-display's board component
// (components/board/src/adapter/board.cpp there) and cut down: no micro SD card, no frame-locked refresh, no straight
// pixel writes, no redraw statistics. The flush is the reference's own (tear-free: direct mode, both framebuffers in
// PSRAM; the picture turned in software for the rotation; the screen colour pass on every area LVGL draws).
#include "board/board.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <iterator>

#include "board/model/backlight_curve.h"
#include "board_pins.h"
#include "driver/i2c_master.h"
#include "driver/ledc.h"
#include "driver/uart.h"
#include "driver/uart_vfs.h"
#include "esp_attr.h"
#include "esp_check.h"
#include "esp_heap_caps.h"
#include "esp_lcd_panel_interface.h"
#include "esp_lcd_panel_io.h"
#include "esp_lcd_panel_io_additions.h"
#include "esp_lcd_panel_ops.h"
#include "esp_lcd_panel_rgb.h"
#include "esp_lcd_st7701.h"
#include "esp_lcd_touch_gt911.h"
#include "esp_log.h"
#include "esp_lvgl_port.h"
#include "esp_rom_sys.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "sdkconfig.h"
#include "ui_kit/tap_guard.h"

namespace board {
namespace {

constexpr const char* kLogTag = "board";

// One ST7701S init command as written in st7701_init_sequence.inc.
struct St7701Command {
  uint8_t command;
  std::array<uint8_t, 16> parameters;
  uint8_t parameter_count;
  uint16_t delay_ms;
};

constexpr St7701Command kSt7701Commands[] = {
#include "st7701_init_sequence.inc"
};

constexpr size_t kSt7701CommandCount = std::size(kSt7701Commands);

// The esp_lcd_st7701 driver keeps a pointer to this table, so it has static storage.
constexpr std::array<st7701_lcd_init_cmd_t, kSt7701CommandCount> to_st7701_init_cmds() {
  std::array<st7701_lcd_init_cmd_t, kSt7701CommandCount> init_cmds{};
  for (size_t index = 0; index < kSt7701CommandCount; ++index) {
    const St7701Command& command = kSt7701Commands[index];
    init_cmds[index] = {command.command, command.parameters.data(), command.parameter_count, command.delay_ms};
  }
  return init_cmds;
}

constexpr std::array<st7701_lcd_init_cmd_t, kSt7701CommandCount> kSt7701InitCmds = to_st7701_init_cmds();

constexpr uint32_t kSpiClockHz = 500'000;  // PANEL_IO_3WIRE_SPI_CLK_MAX
// 15 lines (two buffers of 14.4 KB, internal DMA RAM): the ISR that refills one from PSRAM may be up to 15 lines late
// (about 690 µs at 12 MHz) before the panel shows stale lines. Lines must divide 480 (docs/HARDWARE.md, "Avoiding
// screen drift").
constexpr size_t kBounceBufferPx = kPanelWidthPx * 15;
// esp_lvgl_port's default is 7 KB. Its task draws every screen (LVGL 9 software rendering) and runs LVGL's timers.
constexpr uint32_t kLvglTaskStackBytes = 16 * 1024;
// The LVGL task runs on core 1: the panel's bounce-buffer interrupt (start_panel runs on core 0) stays alone there.
constexpr int kLvglTaskCore = 1;
// The console's UART through its driver: a log line goes into this buffer and the call returns, instead of waiting
// until it is sent at 115200 baud.
constexpr int kLogTxBufferBytes = 2048;
constexpr int kLogRxBufferBytes = 512;  // more than the FIFO's 128 bytes: a whole serial command (serial_reader.cpp)
constexpr uint32_t kTouchI2cClockHz = 400'000;
constexpr int kTouchProbeTimeoutMs = 50;
constexpr uint8_t kTouchPointMax = 5;  // the GT911 tracks up to 5 fingers; LVGL gets the first
// 25 kHz: above hearing. At 1 kHz (Espressif's example) the backlight whined at any level below 100 % (owner).
constexpr uint32_t kBacklightPwmHz = 25'000;
// 11 bits, the most the 80 MHz clock gives at 25 kHz (esp32-music-display's): the dim fade needs steps of 1 % of the
// light at the 5 % level (8 bits: 8 %, visible). LEDC takes duties 0…2048; 2048 is fully on, so 100 % never switches
// (one less left a short off pulse every cycle).
constexpr ledc_timer_bit_t kBacklightResolution = LEDC_TIMER_11_BIT;
constexpr uint32_t kBacklightDutyMax = 1U << kBacklightResolution;
constexpr uint8_t kBacklightFullPct = 100;

constexpr ledc_mode_t kBacklightSpeedMode = LEDC_LOW_SPEED_MODE;
constexpr ledc_timer_t kBacklightTimer = LEDC_TIMER_0;
constexpr ledc_channel_t kBacklightChannel = LEDC_CHANNEL_0;

// esp_lvgl_port sends swap and mirror commands to a control panel when LVGL's rotation is applied. The ST7701S's SPI
// is gone after its init sequence, so the port's control panel takes those commands and changes nothing.
esp_err_t set_ignored_mirror(esp_lcd_panel_t*, bool, bool) { return ESP_OK; }
esp_err_t set_ignored_swap_xy(esp_lcd_panel_t*, bool) { return ESP_OK; }

esp_lcd_panel_t make_rotation_ignoring_panel() {
  esp_lcd_panel_t panel{};
  panel.mirror = set_ignored_mirror;
  panel.swap_xy = set_ignored_swap_xy;
  return panel;
}

esp_lcd_panel_t rotation_ignoring_panel = make_rotation_ignoring_panel();

// The console UART through its driver (kLogTxBufferBytes): logging no longer waits for the bytes to go out.
void start_log_output() {
  constexpr auto kConsoleUart = static_cast<uart_port_t>(CONFIG_ESP_CONSOLE_UART_NUM);
  if (uart_driver_install(kConsoleUart, kLogRxBufferBytes, kLogTxBufferBytes, 0, nullptr, 0) != ESP_OK) {
    ESP_LOGW(kLogTag, "console UART driver not installed: log lines wait until sent");
    return;
  }
  uart_vfs_dev_use_driver(kConsoleUart);
}

void on_log_output_task_started(void* caller) {
  start_log_output();
  xTaskNotifyGive(static_cast<TaskHandle_t>(caller));
  vTaskDelete(nullptr);
}

// The console UART's driver installed from core 1, so its interrupt runs there: on core 0 it shares the lowest
// interrupt level with the panel's bounce ISR, which waited behind it while a log line went out (glitches).
void start_log_output_on_core_1() {
  constexpr uint32_t kStackBytes = 3 * 1024;
  constexpr UBaseType_t kPriority = 5;
  if (xTaskCreatePinnedToCore(on_log_output_task_started, "log_output", kStackBytes, xTaskGetCurrentTaskHandle(),
                              kPriority, nullptr, 1) != pdPASS) {
    start_log_output();
    return;
  }
  ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
}

// LEDC PWM on the backlight pin, starting dark so the panel's power-up garbage is never seen.
void start_backlight() {
  ledc_timer_config_t timer_config{};
  timer_config.speed_mode = kBacklightSpeedMode;
  timer_config.duty_resolution = kBacklightResolution;
  timer_config.timer_num = kBacklightTimer;
  timer_config.freq_hz = kBacklightPwmHz;
  timer_config.clk_cfg = LEDC_AUTO_CLK;
  ESP_ERROR_CHECK(ledc_timer_config(&timer_config));

  ledc_channel_config_t channel_config{};
  channel_config.gpio_num = kPinBacklight;
  channel_config.speed_mode = kBacklightSpeedMode;
  channel_config.channel = kBacklightChannel;
  channel_config.intr_type = LEDC_INTR_DISABLE;
  channel_config.timer_sel = kBacklightTimer;
  channel_config.duty = 0;
  channel_config.hpoint = 0;
  ESP_ERROR_CHECK(ledc_channel_config(&channel_config));
}

// ST7701S: init sequence over 3-wire SPI (then deleted, its pins freed), then the 16-bit RGB panel with both
// framebuffers in PSRAM.
esp_lcd_panel_handle_t start_panel() {
  esp_lcd_panel_io_3wire_spi_config_t io_config{};
  io_config.line_config.cs_io_type = IO_TYPE_GPIO;
  io_config.line_config.cs_gpio_num = kPinPanelSpiCs;
  io_config.line_config.scl_io_type = IO_TYPE_GPIO;
  io_config.line_config.scl_gpio_num = kPinPanelSpiScl;
  io_config.line_config.sda_io_type = IO_TYPE_GPIO;
  io_config.line_config.sda_gpio_num = kPinPanelSpiSda;
  io_config.line_config.io_expander = nullptr;
  io_config.expect_clk_speed = kSpiClockHz;
  io_config.spi_mode = 0;
  io_config.lcd_cmd_bytes = 1;
  io_config.lcd_param_bytes = 1;
  io_config.flags.use_dc_bit = 1;
  io_config.flags.dc_zero_on_data = 0;
  io_config.flags.lsb_first = 0;
  io_config.flags.cs_high_active = 0;
  io_config.flags.del_keep_cs_inactive = 1;
  esp_lcd_panel_io_handle_t io_handle = nullptr;
  ESP_ERROR_CHECK(esp_lcd_new_panel_io_3wire_spi(&io_config, &io_handle));

  esp_lcd_rgb_panel_config_t rgb_config{};
  rgb_config.clk_src = LCD_CLK_SRC_DEFAULT;
  rgb_config.timings.pclk_hz = kPanelPclkHz;
  rgb_config.timings.h_res = kPanelWidthPx;
  rgb_config.timings.v_res = kPanelHeightPx;
  rgb_config.timings.hsync_pulse_width = kPanelHsyncPulseWidth;
  rgb_config.timings.hsync_back_porch = kPanelHsyncBackPorch;
  rgb_config.timings.hsync_front_porch = kPanelHsyncFrontPorch;
  rgb_config.timings.vsync_pulse_width = kPanelVsyncPulseWidth;
  rgb_config.timings.vsync_back_porch = kPanelVsyncBackPorch;
  rgb_config.timings.vsync_front_porch = kPanelVsyncFrontPorch;
  rgb_config.timings.flags.hsync_idle_low = 0;
  rgb_config.timings.flags.vsync_idle_low = 0;
  rgb_config.timings.flags.de_idle_high = 0;
  rgb_config.timings.flags.pclk_active_neg = 0;  // data latched on the rising edge
  rgb_config.timings.flags.pclk_idle_high = 0;
  rgb_config.data_width = 16;
  rgb_config.bits_per_pixel = 16;
  rgb_config.num_fbs = 2;  // avoid_tearing hands both to LVGL
  rgb_config.bounce_buffer_size_px = kBounceBufferPx;
  rgb_config.dma_burst_size = 64;
  rgb_config.hsync_gpio_num = kPinRgbHsync;
  rgb_config.vsync_gpio_num = kPinRgbVsync;
  rgb_config.de_gpio_num = kPinRgbDe;
  rgb_config.pclk_gpio_num = kPinRgbPclk;
  rgb_config.disp_gpio_num = GPIO_NUM_NC;
  std::copy(std::begin(kPinsRgbData), std::end(kPinsRgbData), std::begin(rgb_config.data_gpio_nums));
  rgb_config.flags.fb_in_psram = 1;

  st7701_vendor_config_t vendor_config{};
  vendor_config.init_cmds = kSt7701InitCmds.data();
  vendor_config.init_cmds_size = kSt7701CommandCount;
  vendor_config.rgb_config = &rgb_config;
  // The driver sends the init sequence at once and deletes the 3-wire SPI (CS kept high: del_keep_cs_inactive). No
  // command reaches the ST7701S after that (rotation_ignoring_panel); the init sequence turns the display on.
  vendor_config.flags.mirror_by_cmd = 0;
  vendor_config.flags.enable_io_multiplex = 1;

  esp_lcd_panel_dev_config_t panel_config{};
  panel_config.reset_gpio_num = GPIO_NUM_NC;
  panel_config.rgb_ele_order = LCD_RGB_ELEMENT_ORDER_RGB;
  panel_config.bits_per_pixel = 18;  // the vendor sequence sets COLMOD to RGB666
  panel_config.vendor_config = &vendor_config;

  esp_lcd_panel_handle_t panel_handle = nullptr;
  ESP_ERROR_CHECK(esp_lcd_new_panel_st7701(io_handle, &panel_config, &panel_handle));
  ESP_ERROR_CHECK(esp_lcd_panel_reset(panel_handle));
  ESP_ERROR_CHECK(esp_lcd_panel_init(panel_handle));
  return panel_handle;
}

// esp_lvgl_port with its LVGL task, and the panel as LVGL's display: LVGL draws straight into the panel's two
// framebuffers (direct mode) and the port swaps them at the panel's frame end (avoid_tearing).
lv_display_t* start_lvgl_display(esp_lcd_panel_handle_t panel_handle) {
  lvgl_port_cfg_t port_config = ESP_LVGL_PORT_INIT_CONFIG();
  port_config.task_stack = kLvglTaskStackBytes;
  port_config.task_affinity = kLvglTaskCore;
  ESP_ERROR_CHECK(lvgl_port_init(&port_config));

  lvgl_port_display_cfg_t display_config{};
  display_config.panel_handle = panel_handle;
  display_config.control_handle = &rotation_ignoring_panel;
  display_config.buffer_size = kPanelWidthPx * kPanelHeightPx;  // avoid_tearing draws into the RGB framebuffers
  display_config.double_buffer = true;
  display_config.hres = kPanelWidthPx;
  display_config.vres = kPanelHeightPx;
  display_config.color_format = LV_COLOR_FORMAT_RGB565;
  display_config.flags.buff_spiram = 1;
  display_config.flags.direct_mode = 1;

  lvgl_port_display_rgb_cfg_t rgb_display_config{};
  rgb_display_config.flags.bb_mode = 1;
  rgb_display_config.flags.avoid_tearing = 1;

  lv_display_t* display = lvgl_port_add_disp_rgb(&display_config, &rgb_display_config);
  if (display == nullptr) {
    ESP_LOGE(kLogTag, "LVGL display not added");
    abort();
  }
  return display;
}

// ---- the picture's way to the panel: rotation and the screen colour pass (copied from the reference, cut down) ----

constexpr int32_t kPanelPx = kPanelWidthPx;  // the panel is square: a turned frame has the same size
static_assert(kPanelWidthPx == kPanelHeightPx);
constexpr uint32_t kFrameBytes = uint32_t{kPanelPx} * kPanelPx * sizeof(uint16_t);
constexpr size_t kFrameAlignBytes = 64;  // PSRAM cache line; LVGL needs LV_DRAW_BUF_ALIGN (4)
constexpr int32_t kTurnTilePx = 32;      // turned copies go tile by tile, so the strided side stays in the cache
constexpr size_t kFrameAreaLimit = 32;   // LV_INV_BUF_SIZE: LVGL redraws no more areas per frame
// A framebuffer swap: the panel's ISR reads which framebuffer to send next and then counts the frame, a few
// instructions apart. The frame count is read this long after the hand-over, so a frame end whose ISR read the
// old framebuffer is already counted (start_frame_buffer_swap).
constexpr uint32_t kSwapSettleUs = 5;

// The areas LVGL redrew in one frame, as it drew them (unturned); is_full: the whole screen, or more areas than fit.
struct FrameAreas {
  std::array<lv_area_t, kFrameAreaLimit> areas{};
  size_t count = 0;
  bool is_full = false;
};

// What the panel shows and how LVGL's frames reach it. Written only under the LVGL lock: by LVGL's task (flush, flush
// wait, refresh events) and by set_display_rotation_deg.
struct DisplayOutput {
  lv_display_t* display = nullptr;
  esp_lcd_panel_handle_t panel = nullptr;
  SemaphoreHandle_t frame_sent = nullptr;  // given by the panel's ISR at the end of each frame it sends
  std::array<uint16_t*, 2> frame_buffers{};
  uint16_t* shown_frame_buffer = nullptr;       // the framebuffer the panel scans (once a started swap is over)
  uint16_t* swapped_in_frame_buffer = nullptr;  // handed to the panel, sent from its next frame end; nullptr: none
  uint32_t swap_started_frame = 0;              // panel_frame_count when it was handed over
  uint16_t* turned_frame = nullptr;             // LVGL's frame while turned; nullptr until first needed
  lv_display_rotation_t rotation = LV_DISPLAY_ROTATION_0;
  FrameAreas frame_areas;           // this frame's (turned only)
  FrameAreas previous_frame_areas;  // last frame's: the other framebuffer does not have them yet
  bool is_redraw_timed = true;      // log the next full redraw (boot, then each rotation change)
  int64_t redraw_started_us = 0;
  int64_t turn_us = 0;  // this redraw's turning
  uint32_t redraw_px = 0;
};

DisplayOutput display_output;

// The screen colour pass (set_screen_color_tables): tables for what LVGL draws. LVGL lock.
struct ScreenColorPass {
  std::array<uint8_t, 32> red{};
  std::array<uint8_t, 64> green{};
  std::array<uint8_t, 32> blue{};
  bool is_on = false;
};
ScreenColorPass screen_color_pass;

uint16_t to_screen_color(uint16_t pixel) {
  const ScreenColorPass& pass = screen_color_pass;
  return static_cast<uint16_t>((pass.red[pixel >> 11] << 11) | (pass.green[(pixel >> 5) & 0x3F] << 5) |
                               pass.blue[pixel & 0x1F]);
}

// The pass over one area of a frame kPanelPx wide, in place.
void apply_screen_color(uint16_t* frame, const lv_area_t& area) {
  for (int32_t y = area.y1; y <= area.y2; ++y) {
    uint16_t* row = frame + static_cast<size_t>(y) * kPanelPx;
    for (int32_t x = area.x1; x <= area.x2; ++x) row[x] = to_screen_color(row[x]);
  }
}

// Frames the panel has sent (each one, drawn or not). Written only by the panel's ISR (a plain load and store).
std::atomic<uint32_t> panel_frame_count{0};

lv_display_rotation_t to_lv_rotation(int32_t rotation_deg) {
  switch (rotation_deg) {
    case 90:
      return LV_DISPLAY_ROTATION_90;
    case 180:
      return LV_DISPLAY_ROTATION_180;
    case 270:
      return LV_DISPLAY_ROTATION_270;
    default:
      return LV_DISPLAY_ROTATION_0;
  }
}

int32_t to_rotation_deg(lv_display_rotation_t rotation) { return static_cast<int32_t>(rotation) * 90; }

// The panel's ISR, at the end of each frame sent (bounce buffer mode), right after it has switched to the framebuffer
// last handed over: the framebuffer it was sending is free, and one more frame is counted.
IRAM_ATTR bool on_frame_sent(esp_lcd_panel_handle_t, const esp_lcd_rgb_panel_event_data_t*, void* user_ctx) {
  panel_frame_count.store(panel_frame_count.load(std::memory_order_relaxed) + 1, std::memory_order_release);
  BaseType_t need_yield = pdFALSE;
  xSemaphoreGiveFromISR(static_cast<SemaphoreHandle_t>(user_ctx), &need_yield);
  return need_yield == pdTRUE;
}

// Waits until a swap started by start_frame_buffer_swap is over (the panel's next frame end; at most one frame), then
// returns the framebuffer the panel scans. Only after that may LVGL or show_turned_frame write the other one.
uint16_t* get_shown_frame_buffer() {
  DisplayOutput& output = display_output;
  if (output.swapped_in_frame_buffer == nullptr) return output.shown_frame_buffer;
  while (panel_frame_count.load(std::memory_order_acquire) == output.swap_started_frame) {
    xSemaphoreTake(output.frame_sent, portMAX_DELAY);  // given at every frame end; a stale give only loops again
  }
  output.shown_frame_buffer = output.swapped_in_frame_buffer;
  output.swapped_in_frame_buffer = nullptr;
  return output.shown_frame_buffer;
}

// Hands the framebuffer to the panel, which sends it from its next frame end on, and returns at once: the wait for
// that frame end (get_shown_frame_buffer) comes only when something is about to be drawn again, so the LVGL lock is
// free meanwhile. The panel's ISR switches at a frame end to the framebuffer last handed over, then counts the frame
// (on_frame_sent); kSwapSettleUs makes sure a frame end that read the old framebuffer is already in the count read
// here, so the next count is a frame end that switched to this one.
void start_frame_buffer_swap(uint16_t* frame_buffer) {
  DisplayOutput& output = display_output;
  ESP_ERROR_CHECK(esp_lcd_panel_draw_bitmap(output.panel, 0, 0, kPanelPx, kPanelPx, frame_buffer));
  std::atomic_thread_fence(std::memory_order_seq_cst);
  esp_rom_delay_us(kSwapSettleUs);
  output.swap_started_frame = panel_frame_count.load(std::memory_order_acquire);
  output.swapped_in_frame_buffer = frame_buffer;
}

void add_frame_area(FrameAreas& frame_areas, const lv_area_t& area) {
  if (frame_areas.is_full) return;
  if (frame_areas.count == frame_areas.areas.size() ||
      lv_area_get_size(&area) == static_cast<uint32_t>(kPanelPx) * kPanelPx) {
    frame_areas.is_full = true;
    return;
  }
  frame_areas.areas[frame_areas.count++] = area;
}

// Copies one area of LVGL's frame into a framebuffer, turned as lv_display_rotate_area turns it:
// 90: (x, y) -> (y, N-1-x); 180: (N-1-x, N-1-y); 270: (N-1-y, x). Tile by tile: along a row of the source, the
// target index moves by a fixed step (-N, -1 or +N).
void copy_turned_area(const uint16_t* source, uint16_t* target, const lv_area_t& area, lv_display_rotation_t rotation) {
  constexpr int32_t n = kPanelPx;
  int32_t step = 0;
  for (int32_t tile_y = area.y1; tile_y <= area.y2; tile_y += kTurnTilePx) {
    const int32_t tile_y2 = std::min(tile_y + kTurnTilePx - 1, area.y2);
    for (int32_t tile_x = area.x1; tile_x <= area.x2; tile_x += kTurnTilePx) {
      const int32_t tile_x2 = std::min(tile_x + kTurnTilePx - 1, area.x2);
      for (int32_t y = tile_y; y <= tile_y2; ++y) {
        int32_t index = 0;
        switch (rotation) {
          case LV_DISPLAY_ROTATION_90:
            index = (n - 1 - tile_x) * n + y;
            step = -n;
            break;
          case LV_DISPLAY_ROTATION_180:
            index = (n - 1 - y) * n + (n - 1 - tile_x);
            step = -1;
            break;
          case LV_DISPLAY_ROTATION_270:
            index = tile_x * n + (n - 1 - y);
            step = n;
            break;
          case LV_DISPLAY_ROTATION_0:
            index = y * n + tile_x;
            step = 1;
            break;
        }
        const uint16_t* row = source + static_cast<size_t>(y) * n;
        for (int32_t x = tile_x; x <= tile_x2; ++x) {
          target[index] = row[x];
          index += step;
        }
      }
    }
  }
}

// area (LVGL's, unturned) as the panel's own rows and columns for rotation.
lv_area_t to_panel_area(const lv_area_t& area, lv_display_rotation_t rotation) {
  constexpr int32_t last = kPanelPx - 1;
  switch (rotation) {
    case LV_DISPLAY_ROTATION_90:
      return {area.y1, last - area.x2, area.y2, last - area.x1};
    case LV_DISPLAY_ROTATION_180:
      return {last - area.x2, last - area.y2, last - area.x1, last - area.y1};
    case LV_DISPLAY_ROTATION_270:
      return {last - area.y2, area.x1, last - area.y1, area.x2};
    case LV_DISPLAY_ROTATION_0:
      break;
  }
  return area;
}

// The last redraw's areas, already turned in the framebuffer shown, copied row by row into target (as LVGL's own sync
// does unturned): turning them again cost as much as turning the new ones.
void copy_shown_areas(const FrameAreas& frame_areas, const uint16_t* shown, uint16_t* target) {
  const DisplayOutput& output = display_output;
  for (size_t index = 0; index < frame_areas.count; ++index) {
    const lv_area_t panel = to_panel_area(frame_areas.areas[index], output.rotation);
    const size_t row_bytes = static_cast<size_t>(panel.x2 - panel.x1 + 1) * sizeof(uint16_t);
    for (int32_t y = panel.y1; y <= panel.y2; ++y) {
      const size_t offset = static_cast<size_t>(y) * kPanelPx + static_cast<size_t>(panel.x1);
      std::memcpy(target + offset, shown + offset, row_bytes);
    }
  }
}

void copy_turned_areas(const FrameAreas& frame_areas, uint16_t* target) {
  const DisplayOutput& output = display_output;
  for (size_t index = 0; index < frame_areas.count; ++index) {
    copy_turned_area(output.turned_frame, target, frame_areas.areas[index], output.rotation);
  }
}

// Turned: the areas of this frame and the last one go, turned, into the framebuffer not shown, which is then shown.
void show_turned_frame() {
  DisplayOutput& output = display_output;
  uint16_t* shown_frame_buffer = get_shown_frame_buffer();
  uint16_t* target = shown_frame_buffer == output.frame_buffers[0] ? output.frame_buffers[1] : output.frame_buffers[0];
  const int64_t started_us = esp_timer_get_time();
  if (output.frame_areas.is_full) {
    copy_turned_area(output.turned_frame, target, {0, 0, kPanelPx - 1, kPanelPx - 1}, output.rotation);
  } else {
    // The last redraw's areas from the framebuffer shown (turned already), then this one's, turned.
    if (output.previous_frame_areas.is_full) {
      std::memcpy(target, shown_frame_buffer, kFrameBytes);
    } else {
      copy_shown_areas(output.previous_frame_areas, shown_frame_buffer, target);
    }
    copy_turned_areas(output.frame_areas, target);
  }
  output.turn_us += esp_timer_get_time() - started_us;
  start_frame_buffer_swap(target);
  output.previous_frame_areas = output.frame_areas;
  output.frame_areas = {};
}

void on_display_flushed(lv_display_t* display, const lv_area_t* area, uint8_t* pixels) {
  DisplayOutput& output = display_output;
  output.redraw_px += lv_area_get_size(area);
  if (screen_color_pass.is_on) apply_screen_color(reinterpret_cast<uint16_t*>(pixels), *area);  // turned or not
  const bool is_last = lv_display_flush_is_last(display);
  if (output.rotation == LV_DISPLAY_ROTATION_0) {
    if (is_last) start_frame_buffer_swap(reinterpret_cast<uint16_t*>(pixels));
  } else {
    add_frame_area(output.frame_areas, *area);
    if (is_last) show_turned_frame();
  }
  if (is_last) return;  // flushing until the swap is over: LVGL calls on_display_flush_awaited before it draws again
  lv_display_flush_ready(display);
}

// Why this is tear-free although the flush returns before the frame end: LVGL (9.2, direct mode, two framebuffers)
// keeps the display "flushing" after the last area until its flush wait callback returns, and calls it before it
// writes a framebuffer again: at the start of the next redraw, before it copies the last redraw's areas into the other
// framebuffer (refr_sync_areas), and, with one buffer (turned), before each area (refr_area_part). This waits there for
// the swap, so LVGL only ever draws into the framebuffer the panel no longer sends.
void on_display_flush_awaited(lv_display_t*) { get_shown_frame_buffer(); }

// LVGL is about to draw this redraw's areas. Its flush wait has already run when the framebuffers needed it; this waits
// too in case LVGL ever skips it (no areas from the last redraw to copy), so drawing never meets a swap.
void on_render_started(lv_event_t*) { get_shown_frame_buffer(); }

void on_redraw_started(lv_event_t*) {
  DisplayOutput& output = display_output;
  output.redraw_started_us = esp_timer_get_time();
  output.turn_us = 0;
  output.redraw_px = 0;
}

// The first full redraw after boot or a rotation change: its time, turning included.
void on_redraw_done(lv_event_t*) {
  DisplayOutput& output = display_output;
  if (!output.is_redraw_timed || output.redraw_px < static_cast<uint32_t>(kPanelPx) * kPanelPx) return;
  output.is_redraw_timed = false;
  const int64_t redraw_ms = (esp_timer_get_time() - output.redraw_started_us) / 1000;
  ESP_LOGI(kLogTag, "rotation %d: full redraw %lld ms (turning %lld ms)",
           static_cast<int>(to_rotation_deg(output.rotation)), static_cast<long long>(redraw_ms),
           static_cast<long long>(output.turn_us / 1000));
}

// Takes over esp_lvgl_port's flush and the panel's frame-end callback, so the picture can be turned (the port's own
// rotation needs swap_xy, which an RGB panel cannot do while LVGL draws into its framebuffers) and the colour pass runs
// on every area. Under the LVGL lock, before the first redraw.
void start_display_output(lv_display_t* display, esp_lcd_panel_handle_t panel_handle) {
  DisplayOutput& output = display_output;
  output.display = display;
  output.panel = panel_handle;
  output.frame_sent = xSemaphoreCreateBinary();
  if (output.frame_sent == nullptr) {
    ESP_LOGE(kLogTag, "frame semaphore not created");
    abort();
  }
  void* frame_buffer_0 = nullptr;
  void* frame_buffer_1 = nullptr;
  ESP_ERROR_CHECK(esp_lcd_rgb_panel_get_frame_buffer(panel_handle, 2, &frame_buffer_0, &frame_buffer_1));
  output.frame_buffers = {static_cast<uint16_t*>(frame_buffer_0), static_cast<uint16_t*>(frame_buffer_1)};
  output.shown_frame_buffer = output.frame_buffers[0];  // the panel starts on its first framebuffer

  esp_lcd_rgb_panel_event_callbacks_t callbacks{};
  callbacks.on_bounce_frame_finish = on_frame_sent;
  ESP_ERROR_CHECK(esp_lcd_rgb_panel_register_event_callbacks(panel_handle, &callbacks, output.frame_sent));
  lv_display_set_flush_cb(display, on_display_flushed);
  lv_display_set_flush_wait_cb(display, on_display_flush_awaited);
  lv_display_add_event_cb(display, on_redraw_started, LV_EVENT_REFR_START, nullptr);
  lv_display_add_event_cb(display, on_render_started, LV_EVENT_RENDER_START, nullptr);
  lv_display_add_event_cb(display, on_redraw_done, LV_EVENT_REFR_READY, nullptr);
}

// The touch, sampled on its own task every kTouchSampleMs. LVGL reads its input only between redraws (gaps of
// 50–300 ms while the screen changes), so a quick tap could fall inside one and never be seen. The task queues each
// touch's start and end (the edges); LVGL's read takes them one at a time (continue_reading while more wait), so every
// tap reaches LVGL as a press and a release, in order.
constexpr uint32_t kTouchSampleMs = 10;
constexpr size_t kTouchEdgeLimit = 16;

struct TouchEdge {
  bool is_press = false;
  lv_point_t point{};
};

struct TouchSampler {
  esp_lcd_touch_handle_t handle = nullptr;
  portMUX_TYPE lock = portMUX_INITIALIZER_UNLOCKED;
  // Shared with LVGL's read, under lock.
  std::array<TouchEdge, kTouchEdgeLimit> edges{};
  size_t edge_start = 0;
  size_t edge_count = 0;
  bool is_pressed = false;
  lv_point_t point{};
  // The touch task's own.
  bool was_pressed = false;
};
TouchSampler touch_sampler;

void push_touch_edge(TouchSampler& sampler, const TouchEdge& edge) {  // under lock
  if (sampler.edge_count == kTouchEdgeLimit) {  // LVGL stalled: the oldest goes
    sampler.edge_start = (sampler.edge_start + 1) % kTouchEdgeLimit;
    --sampler.edge_count;
  }
  sampler.edges[(sampler.edge_start + sampler.edge_count) % kTouchEdgeLimit] = edge;
  ++sampler.edge_count;
}

void sample_touch(TouchSampler& sampler) {
  esp_lcd_touch_read_data(sampler.handle);
  std::array<esp_lcd_touch_point_data_t, kTouchPointMax> points{};
  uint8_t count = 0;
  const bool is_pressed =
      esp_lcd_touch_get_data(sampler.handle, points.data(), &count, kTouchPointMax) == ESP_OK && count > 0;
  if (is_pressed) {
    const lv_point_t point = {static_cast<int32_t>(points[0].x), static_cast<int32_t>(points[0].y)};
    const bool is_start = !sampler.was_pressed;
    sampler.was_pressed = true;
    taskENTER_CRITICAL(&sampler.lock);
    if (is_start) push_touch_edge(sampler, {.is_press = true, .point = point});
    sampler.is_pressed = true;
    sampler.point = point;
    taskEXIT_CRITICAL(&sampler.lock);
    return;
  }
  if (!sampler.was_pressed) return;
  sampler.was_pressed = false;
  taskENTER_CRITICAL(&sampler.lock);
  push_touch_edge(sampler, {.is_press = false, .point = sampler.point});
  sampler.is_pressed = false;
  taskEXIT_CRITICAL(&sampler.lock);
}

void on_touch_task_started(void*) {
  TickType_t woken = xTaskGetTickCount();
  for (;;) {
    sample_touch(touch_sampler);
    xTaskDelayUntil(&woken, pdMS_TO_TICKS(kTouchSampleMs));
  }
}

// set_touch_callback's: read on the LVGL task only.
std::atomic<void (*)()> touch_callback{nullptr};

// LVGL's touch read (LVGL task): the oldest edge waiting, else the touch as it is now. An edge is told to
// touch_callback before LVGL sees it, so the app counts the touch before the tap's PRESSED.
void on_touch_read(lv_indev_t*, lv_indev_data_t* data) {
  TouchSampler& sampler = touch_sampler;
  taskENTER_CRITICAL(&sampler.lock);
  if (sampler.edge_count > 0) {
    const TouchEdge edge = sampler.edges[sampler.edge_start];
    sampler.edge_start = (sampler.edge_start + 1) % kTouchEdgeLimit;
    --sampler.edge_count;
    data->continue_reading = sampler.edge_count > 0;
    taskEXIT_CRITICAL(&sampler.lock);
    if (void (*on_touch)() = touch_callback.load(std::memory_order_acquire); on_touch != nullptr) on_touch();
    data->point = edge.point;
    data->state = edge.is_press ? LV_INDEV_STATE_PRESSED : LV_INDEV_STATE_RELEASED;
    return;
  }
  data->point = sampler.point;
  data->state = sampler.is_pressed ? LV_INDEV_STATE_PRESSED : LV_INDEV_STATE_RELEASED;
  taskEXIT_CRITICAL(&sampler.lock);
}

// GT911 on I2C, its own sampling task, and an LVGL pointer input. LVGL lock.
void start_touch(lv_display_t* display) {
  i2c_master_bus_config_t bus_config{};
  bus_config.i2c_port = I2C_NUM_0;
  bus_config.sda_io_num = kPinTouchSda;
  bus_config.scl_io_num = kPinTouchScl;
  bus_config.clk_source = I2C_CLK_SRC_DEFAULT;
  bus_config.glitch_ignore_cnt = 7;
  bus_config.flags.enable_internal_pullup = 1;
  i2c_master_bus_handle_t bus_handle = nullptr;
  ESP_ERROR_CHECK(i2c_new_master_bus(&bus_config, &bus_handle));

  // The GT911 answers on 0x5D or 0x14, chosen by the INT level at power-up. INT is not wired, so ask both.
  uint8_t touch_address = ESP_LCD_TOUCH_IO_I2C_GT911_ADDRESS;
  if (i2c_master_probe(bus_handle, ESP_LCD_TOUCH_IO_I2C_GT911_ADDRESS, kTouchProbeTimeoutMs) != ESP_OK) {
    if (i2c_master_probe(bus_handle, ESP_LCD_TOUCH_IO_I2C_GT911_ADDRESS_BACKUP, kTouchProbeTimeoutMs) == ESP_OK) {
      touch_address = ESP_LCD_TOUCH_IO_I2C_GT911_ADDRESS_BACKUP;
    } else {
      ESP_LOGW(kLogTag, "GT911 did not answer on 0x5D or 0x14; using 0x5D");
    }
  }

  // Field by field: the driver's ESP_LCD_TOUCH_IO_I2C_GT911_CONFIG() lists fields out of order, which C++ rejects.
  esp_lcd_panel_io_i2c_config_t io_config{};
  io_config.dev_addr = touch_address;
  io_config.control_phase_bytes = 1;
  io_config.dc_bit_offset = 0;
  io_config.lcd_cmd_bits = 16;
  io_config.lcd_param_bits = 0;
  io_config.flags.disable_control_phase = 1;
  io_config.scl_speed_hz = kTouchI2cClockHz;
  esp_lcd_panel_io_handle_t io_handle = nullptr;
  ESP_ERROR_CHECK(esp_lcd_new_panel_io_i2c_v2(bus_handle, &io_config, &io_handle));

  esp_lcd_touch_config_t touch_config{};
  touch_config.x_max = kPanelWidthPx;
  touch_config.y_max = kPanelHeightPx;
  touch_config.rst_gpio_num = GPIO_NUM_NC;
  touch_config.int_gpio_num = GPIO_NUM_NC;
  esp_lcd_touch_handle_t touch_handle = nullptr;
  ESP_ERROR_CHECK(esp_lcd_touch_new_i2c_gt911(io_handle, &touch_config, &touch_handle));

  touch_sampler.handle = touch_handle;
  constexpr uint32_t kTouchTaskStackBytes = 3 * 1024;
  constexpr UBaseType_t kTouchTaskPriority = 4;
  constexpr BaseType_t kTouchTaskCore = 0;
  if (xTaskCreatePinnedToCore(on_touch_task_started, "touch", kTouchTaskStackBytes, nullptr, kTouchTaskPriority,
                              nullptr, kTouchTaskCore) != pdPASS) {
    ESP_LOGE(kLogTag, "touch task not created");
    abort();
  }
  lv_indev_t* touch = lv_indev_create();
  lv_indev_set_type(touch, LV_INDEV_TYPE_POINTER);
  lv_indev_set_display(touch, display);
  lv_indev_set_read_cb(touch, on_touch_read);
  ui_kit::start_tap_guard(touch);  // a drag never ends as a tap
}

// LVGL's clock in whole milliseconds from esp_timer. esp_lvgl_port's own tick moves in 5 ms steps.
uint32_t get_lvgl_tick_ms() { return static_cast<uint32_t>(esp_timer_get_time() / 1000); }

}  // namespace

lv_display_t* start_board() {
  start_log_output_on_core_1();
  start_backlight();
  esp_lcd_panel_handle_t panel_handle = start_panel();
  lv_display_t* display = start_lvgl_display(panel_handle);
  lvgl_port_lock(0);
  lv_tick_set_cb(get_lvgl_tick_ms);
  start_display_output(display, panel_handle);
  start_touch(display);
  lvgl_port_unlock();
  set_backlight_pct(kBacklightFullPct);
  ESP_LOGI(kLogTag, "display %u x %u ready", kPanelWidthPx, kPanelHeightPx);
  return display;
}

void set_backlight_pct(uint8_t brightness_pct) { set_backlight_level(static_cast<float>(brightness_pct)); }

// Copied from esp32-music-display's board::set_backlight_pct(float) at 63816ace.
void set_backlight_level(float level_pct) {
  const float power_pct = to_backlight_power_pct(level_pct);  // as the eye sees it (backlight_curve.h)
  const auto duty = static_cast<uint32_t>(std::lround(power_pct * kBacklightDutyMax / kBacklightFullPct));
  ESP_ERROR_CHECK(ledc_set_duty(kBacklightSpeedMode, kBacklightChannel, duty));
  ESP_ERROR_CHECK(ledc_update_duty(kBacklightSpeedMode, kBacklightChannel));
}

void set_display_rotation_deg(int32_t rotation_deg) {
  DisplayOutput& output = display_output;
  const lv_display_rotation_t rotation = to_lv_rotation(rotation_deg);
  if (output.display == nullptr || rotation == output.rotation) return;
  uint16_t* shown_frame_buffer = get_shown_frame_buffer();  // a swap still under way ends first
  if (rotation == LV_DISPLAY_ROTATION_0) {
    // Straight into the framebuffers again, starting with the one not shown.
    uint16_t* hidden_frame_buffer = shown_frame_buffer == output.frame_buffers[0] ? output.frame_buffers[1]
                                                                                  : output.frame_buffers[0];
    lv_display_set_buffers(output.display, hidden_frame_buffer, shown_frame_buffer, kFrameBytes,
                           LV_DISPLAY_RENDER_MODE_DIRECT);
  } else {
    if (output.turned_frame == nullptr) {
      output.turned_frame =
          static_cast<uint16_t*>(heap_caps_aligned_alloc(kFrameAlignBytes, kFrameBytes, MALLOC_CAP_SPIRAM));
      if (output.turned_frame == nullptr) {
        ESP_LOGE(kLogTag, "rotation %d: no PSRAM for the turned frame; staying at %d", static_cast<int>(rotation_deg),
                 static_cast<int>(to_rotation_deg(output.rotation)));
        return;
      }
    }
    lv_display_set_buffers(output.display, output.turned_frame, nullptr, kFrameBytes, LV_DISPLAY_RENDER_MODE_DIRECT);
    output.frame_areas = {};
    output.previous_frame_areas = {.is_full = true};  // both framebuffers get the whole turned picture
  }
  output.rotation = rotation;
  output.is_redraw_timed = true;
  lv_display_set_rotation(output.display, rotation);  // LVGL turns the touch points itself (lv_indev.c)
  lv_obj_invalidate(lv_display_get_screen_active(output.display));
  ESP_LOGI(kLogTag, "rotation %d", static_cast<int>(to_rotation_deg(rotation)));
}

void set_screen_color_tables(const uint8_t* red, const uint8_t* green, const uint8_t* blue, bool is_neutral) {
  ScreenColorPass& pass = screen_color_pass;
  if (is_neutral && !pass.is_on) return;
  std::copy_n(red, pass.red.size(), pass.red.begin());
  std::copy_n(green, pass.green.size(), pass.green.begin());
  std::copy_n(blue, pass.blue.size(), pass.blue.begin());
  pass.is_on = !is_neutral;
  if (display_output.display != nullptr) lv_obj_invalidate(lv_display_get_screen_active(display_output.display));
}

void set_touch_callback(void (*on_touch)()) { touch_callback.store(on_touch, std::memory_order_release); }

}  // namespace board
