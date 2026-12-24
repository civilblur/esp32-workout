#pragma once

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string_view>

namespace sim {

inline constexpr int32_t kScreenPx = 480;

// Opens the 480x480 "SIBYL SYSTEM OS" window (mouse = finger). Call after lv_init().
void start_sim_window();

// Whether the window is still open.
bool is_sim_window_open();

// Creates a 480x480 display that renders to memory, with no window. Call after lv_init().
void start_sim_headless();

// Marks the running scenario failed (the reason on stderr): the headless run then exits with 3.
void set_sim_scenario_failed(std::string_view reason);
bool has_sim_failure();

// Renders the active screen as the device would (RGB565), with the top and sys layers over it, and writes it as a PNG.
// A focused text area's cursor is shot in its "on" half (its blink starts again there). Returns false when it could not.
bool write_screen_png(const std::filesystem::path& png_path);

// The colour (0xRRGGBB) the active screen draws at (x, y): the RGB565 frame as write_screen_png renders it, the top and
// sys layers over it. Compare with lv_color_to_u16 of the expected colour (the panel keeps 5-6-5 bits). None off screen.
std::optional<uint32_t> read_sim_pixel(int32_t x, int32_t y);

}  // namespace sim
