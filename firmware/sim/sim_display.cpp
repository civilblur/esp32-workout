#include "sim_display.h"

#include <SDL2/SDL.h>

#include <cstddef>
#include <cstdio>
#include <cstring>
#include <string_view>
#include <system_error>
#include <vector>

#include "lvgl.h"
#include "stb_image_write.h"

namespace sim {
namespace {

constexpr int kWindowTopPx = 80;
constexpr int kWindowLeftPx = 80;

bool is_window_open = false;
bool has_failure = false;
std::vector<uint8_t> headless_buffer;

void on_main_display_deleted(lv_event_t*) { is_window_open = false; }

void on_headless_flushed(lv_display_t* display, const lv_area_t*, uint8_t*) { lv_display_flush_ready(display); }

uint8_t to_8_bit(uint16_t value, int bit_count) {
  const int max_value = (1 << bit_count) - 1;
  return static_cast<uint8_t>((value * 255 + max_value / 2) / max_value);
}

// Blends an ARGB8888 layer snapshot (LVGL byte order B, G, R, A) over 8-bit RGB pixels of the same size.
void set_layer_pixels(std::vector<uint8_t>& rgb, const lv_draw_buf_t& layer_snapshot) {
  const uint32_t width_px = layer_snapshot.header.w;
  for (uint32_t y = 0; y < layer_snapshot.header.h; ++y) {
    const uint8_t* row = layer_snapshot.data + static_cast<std::size_t>(y) * layer_snapshot.header.stride;
    for (uint32_t x = 0; x < width_px; ++x) {
      const uint8_t* pixel = row + static_cast<std::size_t>(x) * 4;
      const uint32_t alpha = pixel[3];
      if (alpha == 0) continue;
      uint8_t* out = &rgb[(static_cast<std::size_t>(y) * width_px + x) * 3];
      for (int channel = 0; channel < 3; ++channel) {
        const uint32_t layer_value = pixel[2 - channel];
        out[channel] = static_cast<uint8_t>((layer_value * alpha + out[channel] * (255 - alpha) + 127) / 255);
      }
    }
  }
}

// Moves the SDL window with this title; LVGL does not expose its SDL windows.
void set_window_position(const char* title, int left_px, int top_px) {
  for (uint32_t window_id = 1; window_id < 16; ++window_id) {
    SDL_Window* window = SDL_GetWindowFromID(window_id);
    if (window != nullptr && std::string_view(SDL_GetWindowTitle(window)) == title) {
      SDL_SetWindowPosition(window, left_px, top_px);
      return;
    }
  }
}

// A focused text area's cursor in its "on" half, so a shot shows it whatever the moment: LVGL's FOCUSED starts the
// blink again on that half.
void show_cursors_on(lv_obj_t* obj) {
  if (lv_obj_check_type(obj, &lv_textarea_class) && lv_obj_has_state(obj, LV_STATE_FOCUSED)) {
    lv_obj_send_event(obj, LV_EVENT_FOCUSED, nullptr);
  }
  for (uint32_t index = 0; index < lv_obj_get_child_count(obj); ++index) {
    show_cursors_on(lv_obj_get_child(obj, static_cast<int32_t>(index)));
  }
}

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

// Copied from esp32-music-display sim/sim_display.cpp (to_panel_pixels); changed: nothing.
// 8-bit RGB pixels as the screen draws them → as the panel shows them, turned as LVGL turns an area
// (lv_display_rotate_area). width_px and height_px become the panel's.
std::vector<uint8_t> to_panel_pixels(const std::vector<uint8_t>& rgb, uint32_t& width_px, uint32_t& height_px,
                                     lv_display_rotation_t rotation) {
  if (rotation == LV_DISPLAY_ROTATION_0) return rgb;
  const uint32_t width = width_px;
  const uint32_t height = height_px;
  const bool is_swapped = rotation == LV_DISPLAY_ROTATION_90 || rotation == LV_DISPLAY_ROTATION_270;
  const uint32_t panel_width = is_swapped ? height : width;
  std::vector<uint8_t> panel(rgb.size());
  for (uint32_t y = 0; y < height; ++y) {
    for (uint32_t x = 0; x < width; ++x) {
      uint32_t panel_x = height - 1 - y;  // 270
      uint32_t panel_y = x;
      if (rotation == LV_DISPLAY_ROTATION_90) {
        panel_x = y;
        panel_y = width - 1 - x;
      } else if (rotation == LV_DISPLAY_ROTATION_180) {
        panel_x = width - 1 - x;
        panel_y = height - 1 - y;
      }
      const std::size_t from = (static_cast<std::size_t>(y) * width + x) * 3;
      const std::size_t to = (static_cast<std::size_t>(panel_y) * panel_width + panel_x) * 3;
      std::memcpy(&panel[to], &rgb[from], 3);
    }
  }
  if (is_swapped) {
    width_px = height;
    height_px = width;
  }
  return panel;
}

}  // namespace

void set_sim_rotation_deg(int32_t rotation_deg) {
  lv_display_t* display = lv_display_get_default();
  const lv_display_rotation_t rotation = to_lv_rotation(rotation_deg);
  if (display == nullptr || lv_display_get_rotation(display) == rotation) return;
  lv_display_set_rotation(display, rotation);
  lv_obj_invalidate(lv_display_get_screen_active(display));
}

std::array<int32_t, 2> to_sim_panel_point(int32_t x, int32_t y) {
  constexpr int32_t kLast = kScreenPx - 1;
  switch (lv_display_get_rotation(lv_display_get_default())) {  // as to_panel_pixels (a square screen)
    case LV_DISPLAY_ROTATION_90:
      return {y, kLast - x};
    case LV_DISPLAY_ROTATION_180:
      return {kLast - x, kLast - y};
    case LV_DISPLAY_ROTATION_270:
      return {kLast - y, x};
    default:
      return {x, y};
  }
}

void start_sim_window() {
  constexpr const char* kTitle = "SIBYL SYSTEM OS";
  lv_display_t* display = lv_sdl_window_create(kScreenPx, kScreenPx);
  lv_sdl_window_set_title(display, kTitle);
  lv_display_add_event_cb(display, on_main_display_deleted, LV_EVENT_DELETE, nullptr);
  is_window_open = true;
  lv_sdl_mouse_create();
  set_window_position(kTitle, kWindowLeftPx, kWindowTopPx);
}

bool is_sim_window_open() { return is_window_open; }

void start_sim_headless() {
  lv_display_t* display = lv_display_create(kScreenPx, kScreenPx);
  const uint32_t stride_bytes = lv_draw_buf_width_to_stride(kScreenPx, lv_display_get_color_format(display));
  headless_buffer.assign(static_cast<std::size_t>(stride_bytes) * kScreenPx, 0);
  lv_display_set_buffers(display, headless_buffer.data(), nullptr, static_cast<uint32_t>(headless_buffer.size()),
                         LV_DISPLAY_RENDER_MODE_DIRECT);
  lv_display_set_flush_cb(display, on_headless_flushed);
}

void set_sim_scenario_failed(std::string_view reason) {
  if (!has_failure) std::fprintf(stderr, "scenario failed: %.*s\n", static_cast<int>(reason.size()), reason.data());
  has_failure = true;
}

bool has_sim_failure() { return has_failure; }

namespace {

// The active screen as the device draws it, 8-bit RGB, the top and sys layers over it. False when it could not.
bool render_screen(std::vector<uint8_t>& rgb, uint32_t& width_px, uint32_t& height_px) {
  lv_obj_t* screen = lv_screen_active();
  if (screen == nullptr) return false;
  show_cursors_on(screen);
  lv_obj_update_layout(screen);
  lv_draw_buf_t* snapshot = lv_snapshot_take(screen, LV_COLOR_FORMAT_RGB565);
  if (snapshot == nullptr) return false;

  width_px = snapshot->header.w;
  height_px = snapshot->header.h;
  rgb.assign(static_cast<std::size_t>(width_px) * height_px * 3, 0);
  for (uint32_t y = 0; y < height_px; ++y) {
    const auto* row =
        reinterpret_cast<const uint16_t*>(snapshot->data + static_cast<std::size_t>(y) * snapshot->header.stride);
    for (uint32_t x = 0; x < width_px; ++x) {
      const uint16_t pixel = row[x];
      uint8_t* out = &rgb[(static_cast<std::size_t>(y) * width_px + x) * 3];
      out[0] = to_8_bit((pixel >> 11) & 0x1F, 5);
      out[1] = to_8_bit((pixel >> 5) & 0x3F, 6);
      out[2] = to_8_bit(pixel & 0x1F, 5);
    }
  }
  lv_draw_buf_destroy(snapshot);

  // The top and sys layers draw over the screen, as on the display; empty parts of a layer snapshot are transparent.
  for (lv_obj_t* layer : {lv_layer_top(), lv_layer_sys()}) {
    if (layer == nullptr || lv_obj_get_child_count(layer) == 0) continue;
    lv_obj_update_layout(layer);
    lv_draw_buf_t* layer_snapshot = lv_snapshot_take(layer, LV_COLOR_FORMAT_ARGB8888);
    if (layer_snapshot == nullptr) return false;
    if (layer_snapshot->header.w == width_px && layer_snapshot->header.h == height_px) {
      set_layer_pixels(rgb, *layer_snapshot);
    }
    lv_draw_buf_destroy(layer_snapshot);
  }
  return true;
}

}  // namespace

std::optional<uint32_t> read_sim_pixel(int32_t x, int32_t y) {
  std::vector<uint8_t> rgb;
  uint32_t width_px = 0, height_px = 0;
  if (!render_screen(rgb, width_px, height_px)) return std::nullopt;
  if (x < 0 || y < 0 || x >= static_cast<int32_t>(width_px) || y >= static_cast<int32_t>(height_px)) return std::nullopt;
  const uint8_t* at = &rgb[(static_cast<std::size_t>(y) * width_px + static_cast<std::size_t>(x)) * 3];
  return (static_cast<uint32_t>(at[0]) << 16) | (static_cast<uint32_t>(at[1]) << 8) | at[2];
}

bool write_screen_png(const std::filesystem::path& png_path) {
  std::vector<uint8_t> rgb;
  uint32_t width_px = 0, height_px = 0;
  if (!render_screen(rgb, width_px, height_px)) return false;
  rgb = to_panel_pixels(rgb, width_px, height_px, lv_display_get_rotation(lv_display_get_default()));

  std::error_code create_error;
  if (png_path.has_parent_path()) std::filesystem::create_directories(png_path.parent_path(), create_error);
  const int written = stbi_write_png(png_path.c_str(), static_cast<int>(width_px), static_cast<int>(height_px), 3,
                                     rgb.data(), static_cast<int>(width_px * 3));
  return written != 0;
}

}  // namespace sim
