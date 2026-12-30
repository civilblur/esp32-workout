// MUSIC (media/ui/music_screen.h) and the session screen's media bar in the real app, on the demo player:
//   music                      playing: the ring's ticks to the position, 11 of 24 volume segments; next, previous,
//                              a tap and a drag on the volume
//   music.paused               the ring's button tapped
//   music.unavailable          no player: the line that says so, the controls off
//   session.media              the bar's song; play/pause and next; the player's news goes to the screen on show
//   session.media_unavailable  no player on the session screen
//   music.cjk_<zh|ja|ko|mixed>, session.media_cjk_<zh|ja|ko|mixed>
//                              the song's words in Chinese, Japanese, Korean, and Latin with Japanese: every character
//                              drawn by Saira or the CJK fallback (ui_kit/cjk_font.h), none by LVGL's box or U+FFFD
//   music.cjk_missing, session.media_cjk_missing
//                              a character in no font (𠮷, beyond the first plane): U+FFFD; an emoji: nothing
//   music.cjk_long, session.media_cjk_long
//                              a Japanese title and artist longer than their lines: cut with "…" as Latin is
#include <array>
#include <cmath>
#include <numbers>
#include <string>

#include "app/find_label.h"
#include "demo/demo_media_source.h"
#include "lvgl.h"
#include "src/misc/lv_text_private.h"
#include "media/port/media_source.h"
#include "media/ui/media_view.h"
#include "sim_app.h"
#include "sim_display.h"
#include "sim_finger.h"
#include "sim_scenarios.h"
#include "ui_kit/tokens.h"

namespace sim {
namespace {

bool is_shown(std::string_view text) { return app::find_label_centre(text).has_value(); }

void expect(bool is_ok, const std::string& what) {
  if (!is_ok) set_sim_scenario_failed("music: " + what);
}

void expect_text(std::string_view text) { expect(is_shown(text), "no '" + std::string(text) + "'"); }
void expect_no_text(std::string_view text) { expect(!is_shown(text), "'" + std::string(text) + "' shows"); }

void settle() {
  advance_sim_app(20);
  lv_obj_update_layout(lv_screen_active());
}

lv_obj_t* get_child(lv_obj_t* obj, std::initializer_list<int32_t> path) {
  for (const int32_t index : path) obj = lv_obj_get_child(obj, index);
  return obj;
}

lv_area_t get_area(lv_obj_t* obj) {
  lv_area_t area;
  lv_obj_get_coords(obj, &area);
  return area;
}

lv_point_t get_centre(lv_obj_t* obj) {
  const lv_area_t area = get_area(obj);
  return {area.x1 + lv_area_get_width(&area) / 2, area.y1 + lv_area_get_height(&area) / 2};
}

// MUSIC: the frame's content holds one column: the song, the controls, the volume.
lv_obj_t* get_music() { return get_child(lv_screen_active(), {1, 0}); }
lv_obj_t* get_title() { return get_child(get_music(), {0, 1}); }
lv_obj_t* get_previous() { return get_child(get_music(), {1, 0, 1}); }
lv_obj_t* get_ring() { return get_child(get_music(), {1, 1}); }
lv_obj_t* get_next() { return get_child(get_music(), {1, 2, 0}); }
lv_obj_t* get_volume() { return get_child(get_music(), {2, 1, 0}); }

// The play triangle as drawn in the large ring: Music.dc.html's is 14 x 16 px.
void check_play_glyph() {
  lv_obj_t* label = lv_obj_get_child(get_ring(), 0);
  const lv_font_t* font = lv_obj_get_style_text_font(label, LV_PART_MAIN);
  uint32_t at = 0;
  const uint32_t code = lv_text_encoded_next(lv_label_get_text(label), &at);
  lv_font_glyph_dsc_t glyph{};
  expect(lv_font_get_glyph_dsc(font, &glyph, code, 0), "the ring has no glyph");
  expect(glyph.box_w >= 12 && glyph.box_w <= 15 && glyph.box_h >= 15 && glyph.box_h <= 17,
         "the play glyph is " + std::to_string(glyph.box_w) + " x " + std::to_string(glyph.box_h) + " px, not about 14 x 16");
}

// The session screen's media bar: page, the media box, its slot, the bar.
lv_obj_t* get_bar() { return get_child(lv_screen_active(), {0, 2, 1, 0}); }
lv_obj_t* get_bar_title() { return get_child(get_bar(), {1, 0}); }
lv_obj_t* get_bar_ring() { return get_child(get_bar(), {0, 1}); }
lv_obj_t* get_bar_next() { return get_child(get_bar(), {0, 2}); }

void tap_at(lv_point_t point) {
  const SimStep step{.tap_at = std::array<int32_t, 2>{point.x, point.y}};
  run_sim_walk(std::span<const SimStep>(&step, 1));
  settle();
}
void tap(lv_obj_t* obj) { tap_at(get_centre(obj)); }

bool is_accent(int32_t x, int32_t y) {
  const auto pixel = read_sim_pixel(x, y);
  return pixel && lv_color_to_u16(lv_color_hex(*pixel)) == lv_color_to_u16(ui_kit::kColorAccent);
}

// Whether there is anything near the accent in the object's box (an anti-aliased stroke too).
bool has_accent(lv_obj_t* obj) {
  lv_refr_now(nullptr);
  const lv_area_t area = get_area(obj);
  for (int32_t y = area.y1; y <= area.y2; ++y) {
    for (int32_t x = area.x1; x <= area.x2; ++x) {
      if (is_accent(x, y)) return true;
    }
  }
  return false;
}

// The ring's lit ticks: at the middle of each of the 60, whether the 3 x 3 px there holds an accent pixel.
int32_t count_lit_ticks() {
  lv_refr_now(nullptr);
  const lv_point_t centre = get_centre(get_ring());
  int32_t lit = 0;
  for (int32_t tick = 0; tick < 60; ++tick) {
    const float angle = (static_cast<float>(tick) + 0.17F) * 2.0F * std::numbers::pi_v<float> / 60.0F;
    const auto x = static_cast<int32_t>(std::lround(static_cast<float>(centre.x) - 0.5F + 48.0F * std::sin(angle)));
    const auto y = static_cast<int32_t>(std::lround(static_cast<float>(centre.y) - 0.5F - 48.0F * std::cos(angle)));
    bool is_lit = false;
    for (int32_t dx = -1; dx <= 1; ++dx) {
      for (int32_t dy = -1; dy <= 1; ++dy) is_lit = is_lit || is_accent(x + dx, y + dy);
    }
    lit += is_lit ? 1 : 0;
  }
  return lit;
}

// The volume's lit segments: the row 2 px up from their foot, each run of the text colour.
int32_t count_lit_segments() {
  lv_refr_now(nullptr);
  const lv_area_t bar = get_area(get_volume());
  const auto lit_color = lv_color_to_u16(ui_kit::kColorLabel);
  int32_t count = 0;
  bool was_lit = false;
  for (int32_t x = bar.x1; x <= bar.x2; ++x) {
    const auto pixel = read_sim_pixel(x, bar.y2 - 12);
    const bool is_lit = pixel && lv_color_to_u16(lv_color_hex(*pixel)) == lit_color;
    count += is_lit && !was_lit ? 1 : 0;
    was_lit = is_lit;
  }
  return count;
}

bool is_tappable(lv_obj_t* obj) { return lv_obj_has_flag(obj, LV_OBJ_FLAG_CLICKABLE); }

std::string get_label(lv_obj_t* label) { return lv_label_get_text(label); }

media::MediaState get_player() { return get_sim_media()->get_state(); }

void open_music(const AppStart& start) {
  start_sim_app(start);
  tap_sim_text("Music");
  settle();
}

void open_playing() {
  open_music({});
  expect_text("Playing");
  expect(get_label(get_title()) == "MIDNIGHT CITY", "the title is '" + get_label(get_title()) + "', not upper case");
  expect_text("M83");
  expect_text("Volume");
  expect_text("04:03");
  expect_text(media::ui::make_media_view(get_player()).position);
  expect(get_player().position_s >= 134 && get_player().position_s < 150, "the demo position is not about 2:14");
  const lv_area_t ring = get_area(get_ring());
  expect(lv_area_get_width(&ring) == 104 && lv_area_get_height(&ring) == 104, "the ring is not 104 px");
  const int32_t ticks = count_lit_ticks();
  expect(ticks >= 32 && ticks <= 36, std::to_string(ticks) + " lit ticks, not about 55 % of 60");
  expect(count_lit_segments() == 11, std::to_string(count_lit_segments()) + " lit volume segments, not 11");
  // The position moves on the screen.
  const std::string before = media::ui::make_media_view(get_player()).position;
  advance_sim_app(2'000);
  settle();
  expect(media::ui::make_media_view(get_player()).position != before, "the position does not move");
  expect_text(media::ui::make_media_view(get_player()).position);
  expect_no_text(before);

  tap(get_next());
  expect_text("Reunion");
  tap(get_previous());
  expect_text("Midnight City");

  // A drag sets the volume as the finger lifts, not on the way.
  const lv_area_t volume = get_area(get_volume());
  const int32_t y = get_centre(get_volume()).y;
  const SimStep held{.drag = std::array<int32_t, 4>{volume.x1 + 20, y, volume.x2, y}, .is_held = true};
  run_sim_walk(std::span<const SimStep>(&held, 1));
  expect(get_player().volume_pct == 45, "the volume changed during the drag");
  expect(count_lit_segments() == 24, "the segments do not follow the finger");
  const SimStep release{.is_release = true};
  run_sim_walk(std::span<const SimStep>(&release, 1));
  settle();
  expect(get_player().volume_pct == 100, "the drag set " + std::to_string(get_player().volume_pct) + " %, not 100");
  // A tap sets it where it lands.
  tap_at({volume.x1 + (lv_area_get_width(&volume) - 1) * 45 / 100, y});
  expect(std::abs(get_player().volume_pct - 45) <= 1,
         "the tap set " + std::to_string(get_player().volume_pct) + " %, not 45");
  expect(count_lit_segments() == 11, "not 11 segments after the tap");

  // Leaving the tab gives the player's callback back; coming again shows what happened meanwhile.
  tap_sim_text("Home");
  settle();
  expect(!get_sim_media()->on_changed, "the callback is still held after leaving MUSIC");
  get_sim_media()->next();
  tap_sim_text("Music");
  settle();
  expect_text("Reunion");
  get_sim_media()->previous();
  settle();
  expect_text("Midnight City");

  // The shot: the player as it starts.
  open_music({});
}

void open_paused() {
  open_music({});
  tap(get_ring());
  expect(!get_player().is_playing, "the tap did not pause");
  expect_text("Paused");
  check_play_glyph();
  expect_no_text("Playing");
  const lv_obj_t* bar = get_child(get_music(), {0, 0, 0, 0});
  expect(lv_obj_get_height(bar) == 3, "the level bars are not flat");
  const lv_area_t flat = get_area(const_cast<lv_obj_t*>(bar));
  const lv_area_t box = get_area(get_child(get_music(), {0, 0, 0}));
  expect(flat.y2 == box.y2, "the flat bars do not stand on the box's foot");
  expect(count_lit_ticks() >= 32, "the position is not lit while paused");
  const std::string position = media::ui::make_media_view(get_player()).position;
  advance_sim_app(3'000);
  settle();
  expect_text(position);
}

void open_unavailable() {
  open_music({.has_media = false});
  expect_text("Music controls come with Home Assistant");
  expect_no_text("Playing");
  expect_no_text("Paused");
  expect_text("Volume");
  expect_no_text("00:00");
  expect_no_text("0 %");
  expect(!is_tappable(get_ring()), "play/pause takes a tap");
  expect(!is_tappable(get_previous()) && !is_tappable(get_next()), "a skip button takes a tap");
  expect(!is_tappable(get_volume()), "the volume takes a tap");
  expect(!has_accent(get_ring()), "the ring is not off");
  expect(count_lit_segments() == 0, "volume segments are lit");
  check_play_glyph();
}

void check_bar_place() {
  const lv_area_t bar = get_area(get_bar());
  expect(bar.y1 >= 424 && bar.y2 == 479, "the media bar is at " + std::to_string(bar.y1) + ".." + std::to_string(bar.y2));
}

void open_session_media() {
  start_sim_app({.running_minutes_ago = 5});
  // From MUSIC, by the status bar's pill: the session takes the player's callback over.
  tap_sim_text("Music");
  settle();
  tap_sim_text("Routine B · B1");
  settle();
  expect(get_label(get_bar_title()) == "Midnight City", "the bar's song is not as given");
  expect_text("M83");
  check_bar_place();
  const lv_area_t ring = get_area(get_bar_ring());
  expect(lv_area_get_width(&ring) == 40, "the bar's ring is not 40 px");
  expect(has_accent(get_bar_ring()), "the bar's ring shows no position");
  tap(get_bar_ring());
  expect(!get_player().is_playing, "a tap on play/pause did not pause");
  tap(get_bar_ring());
  expect(get_player().is_playing, "a second tap did not play");
  tap(get_bar_next());
  expect_text("Reunion");
  get_sim_media()->previous();
  settle();
  expect_text("Midnight City");
  // Back HOME: nothing holds the callback; a later change harms nothing, and the next screen shows it.
  tap_sim_text("HOME");
  settle();
  expect(!get_sim_media()->on_changed, "the callback is still held after leaving the session");
  get_sim_media()->next();
  tap_sim_text("Routine B");
  settle();
  expect_text("Reunion");
  get_sim_media()->previous();
  settle();
  expect_text("Midnight City");
  // The shot: half into the song, so the ring shows it.
  advance_sim_app(122'000);
  settle();
}

void open_session_media_unavailable() {
  start_sim_app({.has_media = false});
  tap_sim_text("Routine B");
  settle();
  expect_text("Music controls come with Home Assistant");
  expect_no_text("Midnight City");
  check_bar_place();
  expect(!is_tappable(get_bar_ring()) && !is_tappable(get_bar_next()), "a disabled control takes a tap");
  expect(!has_accent(get_bar_ring()), "the bar's ring is not off");
}

// A song with CJK words (the owner's request, 2026-12-29: no more boxes).
struct CjkSong {
  const char* name;  // the scenario name's end
  const char* title;
  const char* artist;
  bool has_missing;  // has a character in no font: U+FFFD is drawn for it
};
constexpr std::array<CjkSong, 6> kCjkSongs{{
    {"zh", "晴天", "周杰倫", false},
    {"ja", "残酷な天使のテーゼ", "高橋洋子", false},
    {"ko", "봄날", "방탄소년단", false},
    {"mixed", "Lemon (レモン) Live", "米津玄師 Kenshi Yonezu", false},
    {"missing", "𠮷野家の歌 🎵", "똠양꿍 아티스트", true},
    {"long", "残酷な天使のテーゼ (TVサイズ) 〜新世紀エヴァンゲリオン オープニングテーマ〜",
     "高橋洋子、林原めぐみ、宮村優子、三石琴乃、緒方恵美、石田彰、山口由里子", false},
}};

// Every character label shows draws a glyph of its own (Saira's or the table's), or U+FFFD when has_missing allows it;
// never LVGL's box.
void check_cjk_drawn(lv_obj_t* label, bool has_missing) {
  const lv_font_t* font = lv_obj_get_style_text_font(label, LV_PART_MAIN);
  const char* text = lv_label_get_text(label);
  uint32_t at = 0;
  bool has_replacement = false;
  while (const uint32_t code = lv_text_encoded_next(text, &at)) {
    lv_font_glyph_dsc_t glyph{};
    const bool is_found = lv_font_get_glyph_dsc(font, &glyph, code, 0);
    expect(is_found && !glyph.is_placeholder, "U+" + std::to_string(code) + " in '" + text + "' draws LVGL's box");
    if (code >= 0x1F000 && code <= 0x1FAFF) expect(glyph.adv_w == 0 && glyph.box_w == 0, "an emoji in '" + std::string(text) + "' draws");
    if (code != 0xFFFD && glyph.resolved_font != font && glyph.gid.index == 0xFFFD) has_replacement = true;
  }
  expect(has_replacement == has_missing, std::string("'") + text + (has_missing ? "' draws no U+FFFD" : "' draws U+FFFD"));
}

void set_cjk_song(const CjkSong& song) {
  static_cast<demo::DemoMediaSource*>(get_sim_media())->set_song_words(song.title, song.artist);
  settle();
}

// A song's line: whole when the words fit, else cut with the one "…" inside the label's width (as a Latin line).
void check_cut(lv_obj_t* label, bool is_long) {
  const std::string text = lv_label_get_text(label);
  const bool is_cut = text.ends_with("\u2026");
  expect(is_cut == is_long, "'" + text + (is_long ? "' is not cut" : "' is cut"));
  lv_point_t size{};
  lv_text_get_size(&size, text.c_str(), lv_obj_get_style_text_font(label, LV_PART_MAIN),
                   lv_obj_get_style_text_letter_space(label, LV_PART_MAIN), 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
  expect(size.x <= lv_obj_get_content_width(label), "'" + text + "' is wider than its line");
}

void open_music_cjk(const CjkSong& song) {
  open_music({});
  set_cjk_song(song);
  lv_obj_t* artist = get_child(get_music(), {0, 2});
  check_cjk_drawn(get_title(), song.has_missing);
  check_cjk_drawn(artist, false);
  const bool is_long = std::string_view(song.name) == "long";
  check_cut(get_title(), is_long);
  check_cut(artist, is_long);
}

void open_session_media_cjk(const CjkSong& song) {
  start_sim_app({.running_minutes_ago = 5});
  tap_sim_text("Routine B");
  settle();
  set_cjk_song(song);
  check_bar_place();
  lv_obj_t* artist = get_child(get_bar(), {1, 1});
  check_cjk_drawn(get_bar_title(), song.has_missing);
  check_cjk_drawn(artist, false);
  const bool is_long = std::string_view(song.name) == "long";
  check_cut(get_bar_title(), is_long);
  check_cut(artist, is_long);
}

}  // namespace

void add_sim_scenarios_music(std::vector<SimScenario>& scenarios) {
  add_sim_scenario(scenarios, "music", open_playing);
  add_sim_scenario(scenarios, "music.paused", open_paused);
  add_sim_scenario(scenarios, "music.unavailable", open_unavailable);
  add_sim_scenario(scenarios, "session.media", open_session_media);
  add_sim_scenario(scenarios, "session.media_unavailable", open_session_media_unavailable);
  for (const CjkSong& song : kCjkSongs) {
    add_sim_scenario(scenarios, std::string("music.cjk_") + song.name, [&song] { open_music_cjk(song); });
    add_sim_scenario(scenarios, std::string("session.media_cjk_") + song.name, [&song] { open_session_media_cjk(song); });
  }
}

}  // namespace sim
