// The CJK fallback (ui_kit/cjk_font.h): two LVGL fonts drawn from the glyph table in a GlyphStore, each the fallback of
// a twin of one Saira font. After esp32-music-display's ui_kit/ui/unifont.cpp (the store, the cache, the descents);
// changed: a masked block index, the title's 1.5× drawn with snapped 2 × 2 px pixels, U+FFFD for a missing character
// and nothing for an emoji, the fallback only on the twins (the media metadata), not on every font.
#include "ui_kit/cjk_font.h"

#include <algorithm>
#include <array>
#include <optional>
#include <span>

#include "ui_kit/cjk_table_id.h"
#include "ui_kit/fonts.h"
#include "ui_kit/model/glyph_scale.h"
#include "ui_kit/model/glyph_table.h"

namespace ui_kit {
namespace {

constexpr size_t kGlyphCacheSlotCount = 128;  // direct-mapped by code point; about 4.6 KB of PSRAM
constexpr uint32_t kAccentedCapital = 0x00D6;  // Ö: the top of the uppercase diacritics
// The index is read in pieces this big: the flash driver bounces a read into PSRAM through an internal-RAM buffer as big
// as the read (docs/foundations/flash-and-crashes.md), and internal RAM is the scarce one.
constexpr size_t kIndexReadBytes = 1024;

// One CJK size beside one Saira font (DESIGN-LANGUAGE "Type scale and spacing"): a wide glyph spans about the Latin
// letters' whole height, Ö's top to g's bottom (Saira 16: 16 px, 28: 26 px). 16 px is Unifont's own grid; the title's
// 24 px (1.5×) is the nearest snapped size (ui_kit/model/glyph_scale.h: every stroke 2 px, one even weight).
struct CjkLook {
  const lv_font_t* line_font;
  int32_t size_px;
  int32_t wide_descent_px = 0;    // a 16 px wide cell's bottom below the baseline
  int32_t narrow_descent_px = 0;  // an 8 px wide cell's bottom below the baseline
};

struct CachedGlyph {
  uint32_t codepoint = 0;  // 0 = empty (never a table glyph)
  std::array<uint8_t, kGlyphMaxBytes> bitmap{};
};

// The started table. Touched only under the LVGL lock (drawing, start_cjk_font), so by one task at a time: LVGL draws in
// the task that holds the lock, with one software draw unit. With LVGL's OS layer on, a draw unit runs in a thread of
// its own, and two of them would race on the glyph cache: this fails the build then, until the cache has a lock.
static_assert(LV_USE_OS == LV_OS_NONE || LV_DRAW_SW_DRAW_UNIT_CNT == 1,
              "the CJK glyph cache has no lock: one drawing thread only");
struct CjkState {
  const GlyphStore* store = nullptr;
  uint8_t* index_bytes = nullptr;   // lv_malloc'd: PSRAM (board/adapter/lvgl_memory.cpp)
  size_t index_size = 0;
  std::optional<GlyphIndex> index;
  CachedGlyph* cache = nullptr;     // kGlyphCacheSlotCount slots, lv_malloc'd
};

CjkState& get_state() {
  static CjkState state;
  return state;
}

LineMetrics get_line_metrics(const lv_font_t& font) {
  lv_font_glyph_dsc_t accented{};
  lv_font_glyph_dsc_t descender{};
  lv_font_glyph_dsc_t capital{};
  lv_font_get_glyph_dsc(&font, &capital, 'H', 0);
  const int32_t top_px = lv_font_get_glyph_dsc(&font, &accented, kAccentedCapital, 0)
                             ? accented.box_h + accented.ofs_y
                             : capital.box_h + capital.ofs_y;
  const int32_t bottom_px = lv_font_get_glyph_dsc(&font, &descender, 'g', 0) ? descender.ofs_y : 0;
  return {.line_height = font.line_height, .base_line = font.base_line, .top_px = top_px, .bottom_px = bottom_px};
}

CjkLook make_look(const lv_font_t& line_font, int32_t size_px) {
  const LineMetrics line = get_line_metrics(line_font);
  return {.line_font = &line_font,
          .size_px = size_px,
          .wide_descent_px = get_wide_descent_px(line, size_px),
          .narrow_descent_px = get_narrow_descent_px(line, size_px)};
}

// The glyph's bitmap from the cache, else read from the store into its slot; nullptr when the read fails.
const uint8_t* get_glyph_rows(const GlyphRef& glyph) {
  CjkState& state = get_state();
  CachedGlyph& slot = state.cache[glyph.codepoint % kGlyphCacheSlotCount];
  if (slot.codepoint == glyph.codepoint) return slot.bitmap.data();
  const std::span<uint8_t> rows(slot.bitmap.data(), get_glyph_bytes(glyph.width_px));
  if (!state.store->read_glyph_bytes(glyph.offset, rows)) {
    slot.codepoint = 0;
    return nullptr;
  }
  slot.codepoint = glyph.codepoint;
  return slot.bitmap.data();
}

std::optional<GlyphRef> find_shown_glyph(uint32_t letter) {
  const CjkState& state = get_state();
  return state.index ? state.index->find_shown(letter) : std::nullopt;
}

bool get_cjk_glyph_dsc(const lv_font_t* font, lv_font_glyph_dsc_t* dsc_out, uint32_t letter, uint32_t /*next*/) {
  const std::optional<GlyphRef> glyph = find_shown_glyph(letter);
  if (!glyph) return false;
  const auto& look = *static_cast<const CjkLook*>(font->dsc);
  const int32_t width_px = glyph->width_px == 0 ? 0 : get_scaled_width_px(glyph->width_px, look.size_px);
  dsc_out->adv_w = static_cast<uint16_t>(glyph->is_combining ? 0 : width_px);
  dsc_out->box_w = static_cast<uint16_t>(width_px);
  dsc_out->box_h = static_cast<uint16_t>(width_px == 0 ? 0 : look.size_px);
  dsc_out->ofs_x = static_cast<int16_t>(glyph->is_combining ? -width_px : 0);  // over the character before it
  dsc_out->ofs_y = static_cast<int16_t>(-(glyph->width_px == 16 ? look.wide_descent_px : look.narrow_descent_px));
  dsc_out->format = width_px == 0 ? LV_FONT_GLYPH_FORMAT_NONE : LV_FONT_GLYPH_FORMAT_A8;
  dsc_out->is_placeholder = 0;
  dsc_out->gid.index = glyph->codepoint;  // U+FFFD for a missing character
  return true;
}

const void* get_cjk_glyph_bitmap(lv_font_glyph_dsc_t* dsc, lv_draw_buf_t* draw_buf) {
  const std::optional<GlyphRef> glyph = find_shown_glyph(dsc->gid.index);
  if (!glyph || glyph->width_px == 0 || draw_buf == nullptr) return nullptr;
  const auto& look = *static_cast<const CjkLook*>(dsc->resolved_font->dsc);
  if (look.size_px > kGlyphScaledMaxPx) return nullptr;
  const uint8_t* rows = get_glyph_rows(*glyph);
  if (rows == nullptr) return nullptr;
  const uint32_t stride = draw_buf->header.stride;
  scale_glyph(std::span(rows, get_glyph_bytes(glyph->width_px)), glyph->width_px, look.size_px,
              std::span(draw_buf->data, static_cast<size_t>(stride) * static_cast<size_t>(look.size_px)), stride);
  return draw_buf;
}

lv_font_t make_cjk_font(const CjkLook& look) {
  lv_font_t font{};
  font.get_glyph_dsc = get_cjk_glyph_dsc;
  font.get_glyph_bitmap = get_cjk_glyph_bitmap;
  font.line_height = look.line_font->line_height;  // never used: the fallback draws on its twin's line
  font.base_line = look.line_font->base_line;
  font.subpx = LV_FONT_SUBPX_NONE;
  font.kerning = LV_FONT_KERNING_NONE;
  font.dsc = &look;
  return font;
}

// A Saira font with the CJK fallback behind it.
struct Twin {
  CjkLook look;
  lv_font_t fallback;
  lv_font_t font;
  explicit Twin(const lv_font_t& line_font, int32_t size_px)
      : look(make_look(line_font, size_px)), fallback(make_cjk_font(look)), font(line_font) {
    font.fallback = &fallback;
  }
  Twin(const Twin&) = delete;
  Twin& operator=(const Twin&) = delete;
};

// The twin of a role font, or nullptr. Made on first use (the looks read Saira's metrics).
const lv_font_t* get_twin(const lv_font_t* font) {
  static const Twin body(font_body, 16);
  static const Twin title(font_title, 24);
  for (const Twin* twin : {&body, &title}) {
    if (font == twin->look.line_font || font == &twin->font) return &twin->font;
  }
  return nullptr;
}

bool read_in_pieces(const GlyphStore& store, uint32_t offset, std::span<uint8_t> bytes) {
  for (size_t done = 0; done < bytes.size(); done += kIndexReadBytes) {
    const std::span<uint8_t> piece = bytes.subspan(done, std::min(kIndexReadBytes, bytes.size() - done));
    if (!store.read_glyph_bytes(offset + static_cast<uint32_t>(done), piece)) return false;
  }
  return true;
}

CjkFontStart fail_start(uint8_t* index_bytes, CjkFontStart why) {
  lv_free(index_bytes);
  return why;
}

}  // namespace

CjkFontStart start_cjk_font(const GlyphStore& store) {
  std::array<uint8_t, kGlyphTableHeaderBytes> header_bytes{};
  if (!store.read_glyph_bytes(0, header_bytes)) return CjkFontStart::unreadable;
  const std::optional<GlyphTableHeader> header = parse_glyph_table_header(header_bytes);
  if (!header) return CjkFontStart::unsound;
  // Another table than the one this firmware was built with (an update that wrote only the app): its glyphs could be
  // others than the index promises, so none is drawn.
  if (header->table_id != kCjkTableId) return CjkFontStart::other_table;
  // The whole table is there: its last byte reads (a table cut short would fail glyph by glyph, drawing nothing).
  std::array<uint8_t, 1> last_byte{};
  if (!store.read_glyph_bytes(static_cast<uint32_t>(get_glyph_table_bytes(*header) - 1), last_byte)) {
    return CjkFontStart::unsound;
  }
  const size_t index_size = get_glyph_index_bytes(*header);
  auto* index_bytes = static_cast<uint8_t*>(lv_malloc(index_size));
  if (index_bytes == nullptr) return CjkFontStart::no_memory;
  if (!read_in_pieces(store, kGlyphTableHeaderBytes, std::span(index_bytes, index_size))) {
    return fail_start(index_bytes, CjkFontStart::unreadable);
  }
  std::optional<GlyphIndex> index = GlyphIndex::make(*header, std::span<const uint8_t>(index_bytes, index_size));
  if (!index) return fail_start(index_bytes, CjkFontStart::unsound);
  CjkState& state = get_state();
  if (state.cache == nullptr) {
    state.cache = static_cast<CachedGlyph*>(lv_malloc(kGlyphCacheSlotCount * sizeof(CachedGlyph)));
    if (state.cache == nullptr) return fail_start(index_bytes, CjkFontStart::no_memory);
  }
  for (size_t slot = 0; slot < kGlyphCacheSlotCount; ++slot) state.cache[slot] = CachedGlyph{};
  lv_free(state.index_bytes);  // a restart's old index (lv_free ignores nullptr)
  state.store = &store;
  state.index_bytes = index_bytes;
  state.index_size = index_size;
  state.index = index;
  return CjkFontStart::started;
}

const char* to_cjk_font_start_text(CjkFontStart start) {
  switch (start) {
    case CjkFontStart::started:
      return "started";
    case CjkFontStart::unreadable:
      return "fonts partition missing or unreadable";
    case CjkFontStart::unsound:
      return "table unsound or cut short";
    case CjkFontStart::other_table:
      return "another table than this firmware's (flash the fonts partition)";
    case CjkFontStart::no_memory:
      return "no PSRAM for the index";
  }
  return "?";
}

size_t get_cjk_font_bytes() {
  const CjkState& state = get_state();
  return state.index ? state.index_size + kGlyphCacheSlotCount * sizeof(CachedGlyph) : 0;
}

void use_cjk_fallback(lv_obj_t* label) {
  if (const lv_font_t* twin = get_twin(lv_obj_get_style_text_font(label, LV_PART_MAIN))) {
    lv_obj_set_style_text_font(label, twin, 0);
  }
}

}  // namespace ui_kit
