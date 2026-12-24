// make_art: the scene's shapes (art_scene.h) drawn by one object's draw callback, turned once into a snapshot image
// per picture and size (GLOSSARY "Art snapshot"; owner 2026-12-09: drawn in code, no image files). Which image a
// picture uses, and when an image goes, is art::SnapshotCache's (ui_kit/art_snapshots.h, host-tested); this file makes
// and frees the LVGL draw buffers it names.
#include <algorithm>
#include <array>
#include <cstdlib>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "ui_kit/art.h"
#include "ui_kit/art_snapshots.h"
#include "ui_kit/fonts.h"
#include "ui_kit/layout_tags.h"
#include "widget_internal.h"

namespace ui_kit {
namespace {

using art::Shape;
using art::ShapeKind;

constexpr size_t kMaxSnapshots = 6;  // a day shows one picture; the simulator opens many days

art::SnapshotCache snapshots(kMaxSnapshots);
std::function<void(std::string_view)> log_line;
bool has_logged_no_memory = false;
bool are_snapshots_on = true;

void log(const std::string& line) {
  if (log_line) log_line(line);
}

lv_color_t to_lv_color(uint32_t rgb) { return lv_color_hex(rgb); }

lv_grad_dsc_t get_gradient(const Shape& shape) {
  lv_grad_dsc_t gradient{};
  gradient.dir = LV_GRAD_DIR_VER;
  gradient.stops_count = 2;
  gradient.stops[0] = {to_lv_color(shape.top_color), shape.opa, 0};
  gradient.stops[1] = {to_lv_color(shape.color), shape.opa, 255};
  return gradient;
}

// The largest 福 subset not over em_px (fonts.h: the sizes the pictures need; 1 px over for the em's rounding down, the
// ink is about 0.9 em), so the character never spills past its diamond. Under the smallest (32) the smallest: a
// picture smaller than 160 px (or its combined 60 %) needs a new size in tools/make_fonts.sh.
const lv_font_t* get_fu_font(int32_t em_px) {
  static constexpr std::array<std::pair<int32_t, const lv_font_t*>, 4> kFonts{
      {{32, &font_art_fu_32}, {40, &font_art_fu_40}, {53, &font_art_fu_53}, {67, &font_art_fu_67}}};
  const lv_font_t* chosen = kFonts.front().second;
  for (const auto& font : kFonts) {
    if (font.first <= em_px + 1) chosen = font.second;
  }
  return chosen;
}

// An angle in 0..359, as LVGL's arcs want it.
int32_t to_angle(int32_t degrees) { return ((degrees % 360) + 360) % 360; }

void draw_shape(lv_layer_t* layer, const Shape& shape, int32_t x, int32_t y, int32_t size) {
  const auto px = [size](int32_t value) { return size * value / 1000; };
  const bool has_gradient = shape.top_color != shape.color;
  switch (shape.kind) {
    case ShapeKind::box: {
      lv_draw_rect_dsc_t dsc;
      lv_draw_rect_dsc_init(&dsc);
      dsc.bg_color = to_lv_color(shape.color);
      dsc.bg_opa = shape.opa;
      if (has_gradient) dsc.bg_grad = get_gradient(shape);
      dsc.radius = shape.radius < 0 ? LV_RADIUS_CIRCLE : px(shape.radius);
      const lv_area_t area{x + px(shape.p[0]), y + px(shape.p[1]), x + px(shape.p[0] + shape.p[2]) - 1,
                           y + px(shape.p[1] + shape.p[3]) - 1};
      lv_draw_rect(layer, &dsc, &area);
      return;
    }
    case ShapeKind::triangle: {
      lv_draw_triangle_dsc_t dsc;
      lv_draw_triangle_dsc_init(&dsc);
      dsc.bg_color = to_lv_color(shape.color);
      dsc.bg_opa = shape.opa;
      if (has_gradient) dsc.bg_grad = get_gradient(shape);
      for (int32_t i = 0; i < 3; ++i) {
        dsc.p[i].x = x + px(shape.p[2 * i]);
        dsc.p[i].y = y + px(shape.p[2 * i + 1]);
      }
      lv_draw_triangle(layer, &dsc);
      return;
    }
    case ShapeKind::stroke: {
      lv_draw_line_dsc_t dsc;
      lv_draw_line_dsc_init(&dsc);
      dsc.color = to_lv_color(shape.color);
      dsc.opa = shape.opa;
      dsc.width = std::max<int32_t>(1, px(shape.width));
      dsc.round_start = 1;
      dsc.round_end = 1;
      dsc.p1.x = x + px(shape.p[0]);
      dsc.p1.y = y + px(shape.p[1]);
      dsc.p2.x = x + px(shape.p[2]);
      dsc.p2.y = y + px(shape.p[3]);
      lv_draw_line(layer, &dsc);
      return;
    }
    case ShapeKind::arc: {
      lv_draw_arc_dsc_t dsc;
      lv_draw_arc_dsc_init(&dsc);
      dsc.color = to_lv_color(shape.color);
      dsc.opa = shape.opa;
      dsc.width = std::max<int32_t>(1, px(shape.width));
      dsc.rounded = 1;
      dsc.center.x = x + px(shape.p[0]);
      dsc.center.y = y + px(shape.p[1]);
      dsc.radius = static_cast<uint16_t>(std::max<int32_t>(1, px(shape.p[2])));
      const bool is_whole = shape.p[4] - shape.p[3] >= 360;
      dsc.start_angle = is_whole ? 0 : to_angle(shape.p[3]);
      dsc.end_angle = is_whole ? 360 : to_angle(shape.p[4]);
      lv_draw_arc(layer, &dsc);
      return;
    }
    case ShapeKind::glyph: {
      // 福 centred in its em square: the font's line centred on the square's middle.
      lv_draw_label_dsc_t dsc;
      lv_draw_label_dsc_init(&dsc);
      dsc.font = get_fu_font(px(shape.p[2]));
      dsc.color = to_lv_color(shape.color);
      dsc.opa = shape.opa;
      dsc.align = LV_TEXT_ALIGN_CENTER;
      dsc.text = "\u798F";  // 福
      const int32_t line = lv_font_get_line_height(dsc.font);
      const int32_t middle_y = y + px(shape.p[1] + shape.p[3] / 2);
      const lv_area_t area{x + px(shape.p[0]) - line, middle_y - line / 2, x + px(shape.p[0] + shape.p[2]) + line,
                           middle_y - line / 2 + line - 1};
      lv_draw_label(layer, &dsc, &area);
      return;
    }
  }
}

// The drawing: one object; its main draw step draws the scene's shapes in its box.
void on_draw(lv_event_t* event) {
  lv_obj_t* drawing = lv_event_get_target_obj(event);
  const auto* scene = static_cast<const art::Scene*>(lv_event_get_user_data(event));
  lv_layer_t* layer = lv_event_get_layer(event);
  lv_area_t coords;
  lv_obj_get_coords(drawing, &coords);
  const int32_t size = lv_area_get_width(&coords);
  for (const Shape& shape : scene->shapes) draw_shape(layer, shape, coords.x1, coords.y1, size);
}

lv_obj_t* make_drawing(lv_obj_t* parent, const ArtSpec& spec, int32_t size_px) {
  lv_obj_t* drawing = internal::make_box(parent);
  lv_obj_set_size(drawing, size_px, size_px);
  auto* scene = new art::Scene(art::make_scene(spec));
  lv_obj_add_event_cb(drawing, on_draw, LV_EVENT_DRAW_MAIN, scene);
  lv_obj_add_event_cb(
      drawing, [](lv_event_t* e) { delete static_cast<art::Scene*>(lv_event_get_user_data(e)); }, LV_EVENT_DELETE,
      scene);
  return drawing;
}

// Frees the images the cache let go, and says so.
void free_images(const std::vector<art::SnapshotCache::Image>& images) {
  for (const art::SnapshotCache::Image image : images) {
    auto* buffer = static_cast<lv_draw_buf_t*>(const_cast<void*>(image));
    const uint32_t kilobytes = buffer->data_size / 1024;
    lv_image_cache_drop(buffer);
    lv_draw_buf_destroy(buffer);
    log("art: snapshot freed, " + std::to_string(kilobytes) + " KB, " + std::to_string(snapshots.get_count()) + " kept");
  }
}

// Draws the picture once off screen and returns the image; nullptr when there is no memory for it.
lv_draw_buf_t* take_snapshot(const ArtSpec& spec, const std::string& key, int32_t size_px) {
  free_images(snapshots.make_room());
  const uint32_t started_ms = lv_tick_get();
  lv_obj_t* scratch = lv_obj_create(nullptr);  // a screen never loaded: the drawing lives there for the snapshot
  lv_obj_t* drawing = make_drawing(scratch, spec, size_px);
  lv_draw_buf_t* image = lv_snapshot_take(drawing, LV_COLOR_FORMAT_ARGB8888);
  lv_obj_delete(scratch);  // the shapes are deleted
  if (image == nullptr) {
    if (!has_logged_no_memory) {
      log("art: no memory for a snapshot (" + key + " " + std::to_string(size_px) + " px): drawing the shapes");
      has_logged_no_memory = true;
    }
    return nullptr;
  }
  snapshots.add(key, size_px, image);
  log("art: snapshot " + key + " " + std::to_string(size_px) + " px, " + std::to_string(image->data_size / 1024) +
      " KB, " + std::to_string(lv_tick_elaps(started_ms)) + " ms, " + std::to_string(snapshots.get_count()) + " kept");
  return image;
}

void on_picture_deleted(lv_event_t* event) { free_images(snapshots.release(lv_event_get_user_data(event))); }

}  // namespace

lv_obj_t* make_art(lv_obj_t* parent, const ArtSpec& spec, int32_t size_px) {
  lv_obj_t* picture = nullptr;
  if (are_snapshots_on && size_px > 0) {
    const std::string key = get_art_key(spec);
    const auto* image = static_cast<const lv_draw_buf_t*>(snapshots.use(key, size_px));
    if (image == nullptr) image = take_snapshot(spec, key, size_px);
    if (image != nullptr) {
      picture = lv_image_create(parent);
      lv_obj_remove_style_all(picture);
      lv_image_set_src(picture, image);
      lv_obj_set_size(picture, size_px, size_px);
      lv_obj_add_event_cb(picture, on_picture_deleted, LV_EVENT_DELETE, const_cast<lv_draw_buf_t*>(image));
    }
  }
  if (picture == nullptr) picture = make_drawing(parent, spec, size_px);
  tags::tag(picture, tags::Kind::icon).icon_px = size_px;  // drawn: its box is what shows
  return picture;
}

void forget_art_snapshots() { free_images(snapshots.forget_day()); }

void set_art_log(std::function<void(std::string_view)> log) { log_line = std::move(log); }

void set_art_snapshots(bool is_on) { are_snapshots_on = is_on; }

}  // namespace ui_kit
