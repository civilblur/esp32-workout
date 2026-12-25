// open_layer and open_confirm (DESIGN-LANGUAGE "Close or back"): a cut frame over a dimmed screen.
#include <memory>
#include <string>
#include <utility>

#include "copy/copy.h"
#include "ui_kit/icons.h"
#include "ui_kit/widgets.h"
#include "widget_internal.h"

namespace ui_kit {
namespace {

constexpr lv_opa_t kScrimOpa = static_cast<lv_opa_t>(LV_OPA_COVER * 78 / 100);  // the mockup's scrim
constexpr int32_t kLayerMargin = kSpace12;  // the screen's edge to the frame
constexpr int32_t kConfirmWidthPct = 80;

lv_obj_t* make_backdrop(lv_obj_t* screen) {
  lv_obj_t* backdrop = internal::make_cover(screen);
  lv_obj_set_style_bg_color(backdrop, kColorBackground, 0);
  lv_obj_set_style_bg_opa(backdrop, kScrimOpa, 0);
  return backdrop;
}

}  // namespace

Layer open_layer(lv_obj_t* screen, std::string_view title, std::function<void()> on_close) {
  lv_obj_t* root = make_backdrop(screen);
  auto is_alive = std::make_shared<bool>(true);
  internal::on_event(root, LV_EVENT_DELETE, [is_alive](lv_event_t*) { *is_alive = false; });
  lv_obj_set_style_pad_all(root, kLayerMargin, 0);
  lv_obj_t* frame = make_cut_frame(root);
  lv_obj_set_height(frame, LV_PCT(100));
  lv_obj_set_style_pad_all(frame, 0, 0);
  lv_obj_set_style_pad_row(frame, 0, 0);
  tags::tag(frame, tags::Kind::widget);

  lv_obj_t* header = internal::make_box(frame);
  lv_obj_set_size(header, LV_PCT(100), size(Size::layer_header));
  lv_obj_set_style_border_side(header, LV_BORDER_SIDE_BOTTOM, 0);
  lv_obj_set_style_border_width(header, kSeparatorPx, 0);
  lv_obj_set_style_border_color(header, kColorSeparator, 0);
  lv_obj_set_style_pad_left(header, kSpace16, 0);
  lv_obj_set_flex_flow(header, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(header, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  tags::tag(header, tags::Kind::widget);

  lv_obj_t* words = internal::make_line_label(header, title, Role::button, Tone::label);
  lv_obj_set_width(words, 0);
  lv_obj_set_flex_grow(words, 1);

  // The close target overlaps the header's line by its last pixel: it is the header's height, not its content's.
  lv_obj_t* close = internal::make_box(header);
  lv_obj_set_size(close, size(Size::layer_header), size(Size::layer_header));
  lv_obj_set_style_bg_color(close, kColorAccentFill, LV_STATE_PRESSED);
  lv_obj_set_style_bg_opa(close, LV_OPA_COVER, LV_STATE_PRESSED);
  lv_obj_set_flex_flow(close, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_flex_align(close, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  tags::tag(close, tags::Kind::widget).is_centred = true;
  internal::make_medium_icon(close, kIconClose, kColorLabel);
  lv_obj_add_flag(header, LV_OBJ_FLAG_OVERFLOW_VISIBLE);
  internal::set_on_tap(close, [root, on_close = std::move(on_close)] {
    internal::delete_later(root);
    if (on_close) on_close();
  });

  lv_obj_t* body = make_scroll_column(frame);
  lv_obj_set_height(body, 0);
  lv_obj_set_flex_grow(body, 1);
  lv_obj_set_style_pad_hor(body, kSpace16, 0);
  lv_obj_set_style_pad_ver(body, kSpace12, 0);
  lv_obj_add_flag(body, internal::kLayerBodyFlag);  // a list first in it: no padding above and below
  return {root, body, is_alive, words};
}

void set_layer_title_two_lines(Layer& layer, std::string_view title) {
  if (layer.title == nullptr) return;
  lv_obj_t* header = lv_obj_get_parent(layer.title);
  lv_obj_update_layout(header);
  const int32_t room = lv_obj_get_width(layer.title);
  lv_obj_t* words = paragraph(header, Role::button, fit_lines(Role::button, title, room, 2), Tone::label);
  lv_obj_set_width(words, 0);
  lv_obj_set_flex_grow(words, 1);
  lv_obj_add_flag(words, kSlTextFlag);
  lv_obj_move_to_index(words, 0);
  lv_obj_delete(layer.title);
  layer.title = words;
}

LayerParts split_layer_body(const Layer& layer) {
  lv_obj_set_style_pad_right(layer.body, 0, 0);
  lv_obj_t* column = stack(layer.body, Gap::in_group);
  lv_obj_set_height(column, LV_PCT(100));
  lv_obj_t* scroll = make_scroll_column(column);
  lv_obj_set_height(scroll, 0);
  lv_obj_set_flex_grow(scroll, 1);
  lv_obj_set_style_pad_all(scroll, 0, 0);
  lv_obj_set_style_pad_right(scroll, kSpace16, 0);
  lv_obj_t* foot = stack(column, Gap::in_group);
  lv_obj_set_height(foot, LV_SIZE_CONTENT);
  lv_obj_set_style_pad_right(foot, kSpace16, 0);
  return {scroll, foot};
}

void close_layer(Layer& layer) {
  // Not alive: gone already (its close glyph, its screen), and root may be another object's address by now. Closed
  // but not yet deleted, delete_later does nothing.
  if (layer.is_alive != nullptr && *layer.is_alive) internal::delete_later(layer.root);
  layer = {nullptr, nullptr};
}

void open_confirm(lv_obj_t* screen, std::string_view text, std::string_view action, ButtonStyle action_style,
                  std::function<void()> on_action, std::function<void()> on_cancel, std::string_view detail) {
  lv_obj_t* root = make_backdrop(screen);
  lv_obj_set_flex_flow(root, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_flex_align(root, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_t* frame = make_cut_frame(root);
  lv_obj_set_width(frame, LV_PCT(kConfirmWidthPct));
  lv_obj_set_style_pad_row(frame, gap(Gap::between_cards), 0);
  tags::tag(frame, tags::Kind::container).gap = Gap::between_cards;
  paragraph(frame, Role::body, text);
  if (!detail.empty()) paragraph(frame, Role::body, detail, Tone::quiet);

  lv_obj_t* buttons = line(frame, Gap::in_line);
  lv_obj_set_width(buttons, LV_PCT(100));
  const auto add = [root, buttons](std::string_view words, ButtonStyle style, std::function<void()> then) {
    lv_obj_t* button = make_button(buttons, BilingualText{std::string(words), {}}, style,
                                   [root, then = std::move(then)] {
                                     internal::delete_later(root);
                                     if (then) then();
                                   });
    lv_obj_set_width(button, 0);
    lv_obj_set_flex_grow(button, 1);
  };
  add(copy::get_copy(copy::CopyId::cancel, copy::Language::en), ButtonStyle::plain, std::move(on_cancel));
  add(action, action_style, std::move(on_action));
}

}  // namespace ui_kit
