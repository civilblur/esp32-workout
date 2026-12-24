#pragma once
// The pictures as shapes (REQUIREMENTS J1-J12, GLOSSARY "Artwork"): pure data, no LVGL, so the host tests check them
// (the contrast step, J7) and ui_kit/art.h draws them. Each picture is a round pastel backdrop, the art subject on it
// with its details on top, and decorations around it near the rim. Coordinates are thousandths of the picture's size.
#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace ui_kit {

// What a picture shows (J11). One per theme; days that share a theme share one (the four Easter days: easter).
enum class ArtMotif : uint8_t {
  cake,                // a birthday (BD6): a layered cake with three candles
  fireworks,           // nyårsafton, nyårsdagen
  star,                // trettondedag jul
  easter,              // the Easter days: påskris (birch twigs, feathers) and decorated eggs
  spring_birch,        // första maj: a young birch in spring sun
  bird_at_dawn,        // Kristi himmelsfärdsdag: gökotta, a small bird on a branch at sunrise
  flag,                // Sveriges nationaldag
  lily_of_the_valley,  // pingstdagen
  maypole,             // midsommarafton, midsommardagen
  candles,             // alla helgons dag (calm, J9)
  christmas_tree,      // julafton, juldagen, annandag jul
  zodiac,              // Lunar New Year: the year's zodiac animal (BD8)
  lanterns,            // the Lantern Festival
  dragon_boat,         // the Dragon Boat festival
  moon_and_rabbit,     // Mid-Autumn
  chrysanthemums,      // Chung Yeung (calm)
  willow,              // Qingming (calm)
  tangyuan,            // Winter Solstice: a bowl of tangyuan
  bonfire,             // Valborg
  pumpkin,             // Halloween
  lucia_crown,         // Lucia
  semla,               // Fettisdagen
  hearts,              // Alla hjärtans dag
  bouquet,             // Mors dag
  necktie,             // Fars dag
  advent_candles,      // Första advent: the advent candlestick, the first candle lit
  cinnamon_bun,        // Kanelbullens dag
  fu,                  // a lunar birthday (BD6, owner 2026-12-09): 福 upright in gold on a red diamond
};
inline constexpr int32_t kArtMotifCount = 28;
inline constexpr int32_t kZodiacCount = 12;  // rat, ox, tiger, rabbit, dragon, snake, horse, goat, monkey, rooster, dog, pig

// One picture: its motif, the zodiac animal for the zodiac motif (0 rat ... 11 pig, as calendar::ZodiacAnimal), and
// whether a birthday shares the day (the combined picture, BD7: the cake large, the motif smaller beside it; on a
// lunar birthday the 福 diamond in the cake's place, is_lunar_birthday).
struct ArtSpec {
  ArtMotif motif = ArtMotif::cake;
  int32_t zodiac = 0;
  bool has_birthday = false;
  bool is_lunar_birthday = false;  // with has_birthday: the birthday that leads is a lunar one (福, not the cake)
  bool operator==(const ArtSpec&) const = default;
};

// The picture's name, for screen keys and the snapshot cache: "zodiac-6", "lucia_crown+cake", "lucia_crown+fu", "cake".
std::string get_art_key(const ArtSpec& spec);

namespace art {

// Where a shape belongs: the contrast step (J7) is checked between the backdrop and every subject and decoration
// shape; details sit on the subject (icing, an egg's stripes) and are not checked against the backdrop.
enum class Layer : uint8_t { backdrop, subject, detail, decoration };

// box: p = x, y, width, height; radius the corner radius (-1: fully round, a circle or a capsule).
// triangle: p = x0, y0, x1, y1, x2, y2.
// stroke: p = x0, y0, x1, y1, a straight line with round ends; width the line's width.
// arc: p = centre x, centre y, radius, start and end angle in degrees (0 at the right, clockwise); width its width.
// glyph: p = x, y, size, size: the character 福 (the only one a picture draws, the lunar birthday's) centred in that em
// square, from a font subset of it alone at the sizes the pictures need (ui_kit/fonts.h).
enum class ShapeKind : uint8_t { box, triangle, stroke, arc, glyph };

struct Shape {
  ShapeKind kind = ShapeKind::box;
  Layer layer = Layer::subject;
  std::array<int16_t, 6> p{};
  int16_t radius = -1;     // box: corner radius
  int16_t width = 0;       // stroke and arc: line width
  uint32_t color = 0;      // 0xRRGGBB; a box or triangle's bottom colour
  uint32_t top_color = 0;  // a box or triangle's top colour (a vertical gradient, J7's "a little gradient")
  uint8_t opa = 255;
};

struct Scene {
  std::vector<Shape> shapes;  // in drawing order
};

// The picture's shapes, in thousandths of its size (0..1000 on both axes).
Scene make_scene(const ArtSpec& spec);

// The contrast step's measure: OKLab lightness L (0 black .. 1 white) of a 0xRRGGBB colour.
float get_oklab_lightness(uint32_t rgb);

// J7: every subject and decoration colour at least this far from every backdrop colour, in OKLab L.
inline constexpr float kMinContrastStep = 0.20F;

}  // namespace art
}  // namespace ui_kit
