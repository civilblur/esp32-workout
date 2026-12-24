#pragma once
// The day's picture on a screen (REQUIREMENTS J1-J12, GLOSSARY "Artwork", "Art snapshot"). The shapes come from
// ui_kit/art_scene.h; the first time a picture is needed at a size they are drawn once into one image (an LVGL
// snapshot, ARGB8888: LVGL allocates it in PSRAM on the device) and deleted, and every screen showing that picture at
// that size draws the image. With no memory for a snapshot the shapes stay and draw each frame (logged once).
#include <cstdint>
#include <functional>
#include <string_view>

#include "lvgl.h"
#include "ui_kit/art_scene.h"

namespace ui_kit {

// The picture in a size_px square. Layout key: an icon box of size_px (layout_tags.h).
lv_obj_t* make_art(lv_obj_t* parent, const ArtSpec& spec, int32_t size_px);

// The day changed: snapshots no screen shows are freed now, the others when their last picture is deleted.
void forget_art_snapshots();

// Where the art logs (`art: snapshot …`, `art: no memory for a snapshot …`): the app's log line. Empty: nothing.
void set_art_log(std::function<void(std::string_view)> log);

// Test builds (measuring the snapshot, Task 34): off draws the shapes every frame, as before the snapshots. On by
// default; the change shows on the next screen built.
void set_art_snapshots(bool is_on);

}  // namespace ui_kit
