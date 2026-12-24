// make_qr_code: LVGL's QR code (LV_USE_QRCODE) on a white card. The card is white and the modules black in both
// appearances: phone cameras read dark modules on a light ground, with a quiet zone around them.
#include <string_view>

#include "ui_kit/layout_tags.h"
#include "ui_kit/tokens.h"
#include "ui_kit/widgets.h"

namespace ui_kit {
namespace {

constexpr int32_t kQrQuietZonePx = kSpace12;  // with the modules' own margin, the quiet zone a camera needs
constexpr int32_t kQrCodePx = 208;            // ~6 px a module for a 33-module code (the page's address)
constexpr int32_t kQrCardPx = kQrCodePx + 2 * kQrQuietZonePx;  // 232

}  // namespace

lv_obj_t* make_qr_code(lv_obj_t* parent, std::string_view data) {
  lv_obj_t* card = lv_obj_create(parent);
  lv_obj_remove_style_all(card);
  lv_obj_set_size(card, kQrCardPx, kQrCardPx);
  lv_obj_set_style_bg_color(card, lv_color_white(), 0);
  lv_obj_set_style_bg_opa(card, LV_OPA_COVER, 0);
  lv_obj_set_style_radius(card, kRadius, 0);
  lv_obj_set_style_pad_all(card, kQrQuietZonePx, 0);
  lv_obj_remove_flag(card, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_remove_flag(card, LV_OBJ_FLAG_CLICKABLE);
  tags::tag(card, tags::Kind::widget);

  lv_obj_t* code = lv_qrcode_create(card);
  lv_qrcode_set_size(code, kQrCodePx);
  lv_qrcode_set_dark_color(code, lv_color_black());
  lv_qrcode_set_light_color(code, lv_color_white());
  if (lv_qrcode_update(code, data.data(), static_cast<uint32_t>(data.size())) != LV_RESULT_OK) {
    lv_obj_delete(card);
    return nullptr;
  }
  tags::tag(code, tags::Kind::widget);
  return card;
}

}  // namespace ui_kit
