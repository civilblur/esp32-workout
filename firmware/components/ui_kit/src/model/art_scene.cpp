// make_scene: every picture as shapes (REQUIREMENTS J7, J11, J12, BD7, BD8). A picture is the round backdrop, the
// decorations near its rim, then the subject with its details. Subjects and decorations are pale pastels (OKLab L 0.81
// and up), backdrops muted mid tones (L 0.65 and down), so the contrast step (0.20, J7) holds for every pair; details
// on a subject may be any colour. Faceless (J7): no eyes, no mouths.
#include "ui_kit/art_scene.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace ui_kit {
namespace art {
namespace {

// Subjects and decorations: pale pastels.
constexpr uint32_t kWhite = 0xFFFAF0;
constexpr uint32_t kSnow = 0xF4F8FF;
constexpr uint32_t kCream = 0xFFF3DC;
constexpr uint32_t kSponge = 0xF6E3B8;
constexpr uint32_t kButter = 0xFCE38A;
constexpr uint32_t kButterLight = 0xFFF2C2;
constexpr uint32_t kPink = 0xF9C6D3;
constexpr uint32_t kPinkLight = 0xFDE0E8;
constexpr uint32_t kCoral = 0xFFB8A8;
constexpr uint32_t kCoralLight = 0xFFD3C8;
constexpr uint32_t kPeach = 0xFFD2B0;
constexpr uint32_t kPeachLight = 0xFFE4CC;
constexpr uint32_t kBun = 0xF8D7A8;
constexpr uint32_t kBunLight = 0xFFE7C4;
constexpr uint32_t kWood = 0xE6C9A8;
constexpr uint32_t kMint = 0xC8EDD9;
constexpr uint32_t kLeaf = 0xB9DDB0;
constexpr uint32_t kLeafLight = 0xD5ECC2;
constexpr uint32_t kSky = 0xCFE3F7;
constexpr uint32_t kSkyLight = 0xE0F0FF;
constexpr uint32_t kFlagBlue = 0xBFD9F5;
constexpr uint32_t kLilac = 0xDCCFF2;
constexpr uint32_t kLilacLight = 0xEEE6FB;
constexpr uint32_t kTwig = 0xEBDCC8;
constexpr uint32_t kWillow = 0xE2F2A6;  // willow strands: a light, yellow green (UX review M3)

// Details: on a subject only.
constexpr uint32_t kBirchMark = 0x5E5650;
constexpr uint32_t kWick = 0x6B5D52;
constexpr uint32_t kLeafDark = 0x7FB08A;
constexpr uint32_t kBerry = 0xE86F86;
constexpr uint32_t kTigerStripe = 0xC98A5E;
constexpr uint32_t kRib = 0xF0A878;
constexpr uint32_t kSpiral = 0xC99868;
constexpr uint32_t kCinnamon = 0x8E5A32;  // the bun's spiral: a clear step darker than the dough (UX review L3)
constexpr uint32_t kTieStripe = 0x8FA8D0;
constexpr uint32_t kGlow = 0xFFE7A8;
constexpr uint32_t kBowlBand = 0x9DBCE6;
constexpr uint32_t kComb = 0xF28B9B;
constexpr uint32_t kHorn = 0xD9C3A0;

// Decorations that are dark on purpose (Halloween's bats).
constexpr uint32_t kBat = 0x1C1626;

// Backdrops (top, bottom): muted mid tones.
struct Backdrop {
  uint32_t top;
  uint32_t bottom;
};
constexpr Backdrop kNight{0x6F7DAE, 0x56628F};
constexpr Backdrop kDusk{0x8F88AE, 0x6E6890};
constexpr Backdrop kSpooky{0x6E5A8E, 0x54446F};
constexpr Backdrop kRose{0xA3707F, 0x8D5E6C};
constexpr Backdrop kTeal{0x6E9AA6, 0x58808C};
constexpr Backdrop kLunarRed{0xC0645F, 0xA24F4E};
constexpr Backdrop kSpringBlue{0x6788B5, 0x56769F};
constexpr Backdrop kDawn{0xB37466, 0x6F78A8};
constexpr Backdrop kForest{0x5F8A6E, 0x4C7259};
constexpr Backdrop kSage{0x72967B, 0x5C7E66};
constexpr Backdrop kPlum{0x8A6E9E, 0x6F5882};
constexpr Backdrop kSlate{0x7A8494, 0x626B7A};
constexpr Backdrop kMist{0x7E9A92, 0x66817A};

// The 福 diamond (BD6, owner 2026-12-09): gold (a pale rim, the subject, so the contrast step holds on every backdrop
// it leads on) around red paper (a detail on the rim), the character in gold on it.
constexpr uint32_t kFuGold = 0xFFE08A;
constexpr uint32_t kFuGoldLight = 0xFFF2C2;
constexpr uint32_t kFuRed = 0xE06A64;
constexpr uint32_t kFuRedLight = 0xEA7C74;

// Draws in a square box of the picture: the box's own coordinates are 0..1000, mapped to (x, y, size) of the picture.
class Pen {
 public:
  Pen(Scene& scene, int32_t x, int32_t y, int32_t size) : scene_(scene), x_(x), y_(y), size_(size) {}

  Pen sub(int32_t x, int32_t y, int32_t size) const { return Pen(scene_, map_x(x), map_y(y), scale(size)); }
  void set_layer(Layer layer) { layer_ = layer; }
  Pen& subject() {
    layer_ = Layer::subject;
    return *this;
  }
  Pen& detail() {
    layer_ = Layer::detail;
    return *this;
  }
  Pen& decoration() {
    layer_ = Layer::decoration;
    return *this;
  }

  // A rounded box from (x, y), width w, height h; radius -1 fully round. The colour runs from top at the top.
  void box(int32_t x, int32_t y, int32_t w, int32_t h, uint32_t color, uint32_t top, int32_t radius = -1,
           uint8_t opa = 255) {
    Shape shape{.kind = ShapeKind::box, .layer = layer_};
    shape.p = {to16(map_x(x)), to16(map_y(y)), to16(std::max<int32_t>(1, scale(w))), to16(std::max<int32_t>(1, scale(h)))};
    shape.radius = static_cast<int16_t>(radius < 0 ? -1 : scale(radius));
    shape.color = color;
    shape.top_color = top;
    shape.opa = opa;
    scene_.shapes.push_back(shape);
  }
  void box(int32_t x, int32_t y, int32_t w, int32_t h, uint32_t color) { box(x, y, w, h, color, color); }
  void circle(int32_t cx, int32_t cy, int32_t r, uint32_t color, uint32_t top) {
    box(cx - r, cy - r, 2 * r, 2 * r, color, top);
  }
  void circle(int32_t cx, int32_t cy, int32_t r, uint32_t color) { circle(cx, cy, r, color, color); }
  void triangle(int32_t x0, int32_t y0, int32_t x1, int32_t y1, int32_t x2, int32_t y2, uint32_t color,
                uint32_t top) {
    Shape shape{.kind = ShapeKind::triangle, .layer = layer_};
    shape.p = {to16(map_x(x0)), to16(map_y(y0)), to16(map_x(x1)), to16(map_y(y1)), to16(map_x(x2)), to16(map_y(y2))};
    shape.color = color;
    shape.top_color = top;
    scene_.shapes.push_back(shape);
  }
  void triangle(int32_t x0, int32_t y0, int32_t x1, int32_t y1, int32_t x2, int32_t y2, uint32_t color) {
    triangle(x0, y0, x1, y1, x2, y2, color, color);
  }
  void stroke(int32_t x0, int32_t y0, int32_t x1, int32_t y1, int32_t width, uint32_t color) {
    Shape shape{.kind = ShapeKind::stroke, .layer = layer_};
    shape.p = {to16(map_x(x0)), to16(map_y(y0)), to16(map_x(x1)), to16(map_y(y1)), 0, 0};
    shape.width = to16(std::max<int32_t>(1, scale(width)));
    shape.color = color;
    shape.top_color = color;
    scene_.shapes.push_back(shape);
  }
  // The character 福 in an em square of size s at (x, y) (ShapeKind::glyph).
  void glyph(int32_t x, int32_t y, int32_t s, uint32_t color) {
    Shape shape{.kind = ShapeKind::glyph, .layer = layer_};
    const int32_t em = std::max<int32_t>(1, scale(s));
    shape.p = {to16(map_x(x)), to16(map_y(y)), to16(em), to16(em), 0, 0};
    shape.color = color;
    shape.top_color = color;
    scene_.shapes.push_back(shape);
  }
  // An arc around (cx, cy), radius r, from start to end degrees (0 at the right, clockwise).
  void arc(int32_t cx, int32_t cy, int32_t r, int32_t start, int32_t end, int32_t width, uint32_t color) {
    Shape shape{.kind = ShapeKind::arc, .layer = layer_};
    shape.p = {to16(map_x(cx)), to16(map_y(cy)), to16(std::max<int32_t>(1, scale(r))), to16(start), to16(end), 0};
    shape.width = to16(std::max<int32_t>(1, scale(width)));
    shape.color = color;
    shape.top_color = color;
    scene_.shapes.push_back(shape);
  }

 private:
  static int16_t to16(int32_t value) { return static_cast<int16_t>(value); }
  int32_t map_x(int32_t value) const { return x_ + value * size_ / 1000; }
  int32_t map_y(int32_t value) const { return y_ + value * size_ / 1000; }
  int32_t scale(int32_t value) const { return value * size_ / 1000; }

  Scene& scene_;
  int32_t x_;
  int32_t y_;
  int32_t size_;
  Layer layer_ = Layer::subject;
};

// A point at angle degrees (0 at the right, clockwise, as the arcs) and radius r from (cx, cy).
int32_t at_x(int32_t cx, int32_t r, double degrees) {
  return cx + static_cast<int32_t>(std::lround(r * std::cos(degrees * std::numbers::pi / 180.0)));
}
int32_t at_y(int32_t cy, int32_t r, double degrees) {
  return cy + static_cast<int32_t>(std::lround(r * std::sin(degrees * std::numbers::pi / 180.0)));
}

// A star of `points` points, one pointing up: a triangle each side of each point.
void add_star(Pen& pen, int32_t cx, int32_t cy, int32_t outer, int32_t inner, int32_t points, uint32_t color,
              uint32_t top) {
  const double step = 360.0 / points;
  for (int32_t i = 0; i < points; ++i) {
    const double tip = -90.0 + i * step;
    for (const double side : {-step / 2, step / 2}) {
      pen.triangle(cx, cy, at_x(cx, outer, tip), at_y(cy, outer, tip), at_x(cx, inner, tip + side),
                   at_y(cy, inner, tip + side), color, top);
    }
  }
}

// A four-point sparkle.
void add_sparkle(Pen& pen, int32_t cx, int32_t cy, int32_t size, uint32_t color) {
  add_star(pen, cx, cy, size, size * 30 / 100, 4, color, color);
}

// A heart w wide, its middle at (cx, cy): two circles and a point.
void add_heart(Pen& pen, int32_t cx, int32_t cy, int32_t w, uint32_t color, uint32_t top) {
  const int32_t r = w * 27 / 100;
  pen.circle(cx - w * 23 / 100, cy - w * 12 / 100, r, color, top);
  pen.circle(cx + w * 23 / 100, cy - w * 12 / 100, r, color, top);
  pen.triangle(cx - w * 48 / 100, cy - w * 4 / 100, cx + w * 48 / 100, cy - w * 4 / 100, cx, cy + w * 50 / 100, color,
               top);
}

// A flower: petals in a ring around a centre.
void add_flower(Pen& pen, int32_t cx, int32_t cy, int32_t r, int32_t petals, uint32_t petal, uint32_t middle) {
  for (int32_t i = 0; i < petals; ++i) {
    const double angle = -90.0 + i * 360.0 / petals;
    pen.circle(at_x(cx, r * 62 / 100, angle), at_y(cy, r * 62 / 100, angle), r * 45 / 100, petal);
  }
  pen.circle(cx, cy, r * 40 / 100, middle);
}

// A flame: a round bottom and a point up, h tall, w wide, its bottom at y.
void add_flame(Pen& pen, int32_t cx, int32_t bottom, int32_t w, int32_t h, uint32_t color, uint32_t top) {
  pen.circle(cx, bottom - w / 2, w / 2, color, top);
  pen.triangle(cx - w * 48 / 100, bottom - w * 6 / 10, cx + w * 48 / 100, bottom - w * 6 / 10, cx, bottom - h, top,
               top);
}

// Snow (J12, the winter days): flakes near the rim and a soft bank at the bottom.
void add_snow(Pen& pen, bool has_bank) {
  pen.decoration();
  constexpr int32_t kFlakes[][3] = {{200, 260, 20}, {300, 150, 16}, {720, 170, 18}, {830, 330, 20}, {130, 470, 16},
                                    {880, 520, 16}, {170, 650, 18}, {850, 690, 18}, {420, 110, 14}, {600, 100, 16}};
  for (const auto& flake : kFlakes) pen.circle(flake[0], flake[1], flake[2], kSnow);
  if (has_bank) pen.box(300, 790, 400, 100, kSnow, kWhite);  // inside the disc's chord
}

// Sparkles around a birthday's cake (J12).
void add_birthday_sparkles(Pen& pen) {
  pen.decoration();
  add_sparkle(pen, 170, 300, 50, kButterLight);
  add_sparkle(pen, 790, 240, 56, kButterLight);
  add_sparkle(pen, 880, 470, 40, kPinkLight);
  add_sparkle(pen, 140, 560, 40, kPinkLight);
  add_sparkle(pen, 300, 140, 34, kButter);
  add_sparkle(pen, 720, 860, 34, kButter);
}

// ── The subjects, each in its own 0..1000 box ──

void draw_cake(Pen& pen) {
  pen.subject().box(190, 790, 620, 60, kSkyLight);  // the plate
  pen.box(230, 570, 540, 230, kSponge, kCream, 60);  // bottom layer
  pen.detail().box(230, 560, 540, 70, kPink, kPinkLight, 35);
  pen.subject().box(320, 410, 360, 170, kSponge, kCream, 50);  // top layer
  pen.detail().box(320, 400, 360, 60, kPink, kPinkLight, 30);
  for (const auto& dot : {std::array<int32_t, 3>{300, 700, 0}, {420, 660, 1}, {560, 720, 2}, {680, 670, 0},
                          {400, 500, 2}, {590, 520, 1}}) {
    pen.circle(dot[0], dot[1], 16, dot[2] == 0 ? kMint : dot[2] == 1 ? kSky : kLilac);
  }
  for (const int32_t x : {380, 480, 580}) {
    pen.subject().box(x, 250, 40, 160, kLilac, kLilacLight, 20);  // candle
    pen.detail().circle(x + 20, 190, 60, kGlow, kGlow);
    pen.subject();
    add_flame(pen, x + 20, 240, 44, 100, kButter, kButterLight);
  }
}

void draw_fireworks(Pen& pen) {
  struct Burst {
    int32_t cx, cy, r;
    uint32_t color;
  };
  for (const Burst burst : {Burst{340, 380, 190, kPink}, Burst{670, 330, 160, kButter}, Burst{530, 660, 150, kSky}}) {
    pen.subject();
    for (int32_t i = 0; i < 10; ++i) {
      const double angle = i * 36.0;
      pen.stroke(at_x(burst.cx, burst.r * 30 / 100, angle), at_y(burst.cy, burst.r * 30 / 100, angle),
                 at_x(burst.cx, burst.r * 80 / 100, angle), at_y(burst.cy, burst.r * 80 / 100, angle), 20,
                 burst.color);
      pen.circle(at_x(burst.cx, burst.r, angle), at_y(burst.cy, burst.r, angle), 22, burst.color);
    }
    pen.circle(burst.cx, burst.cy, 30, kWhite);
  }
}

void draw_star(Pen& pen) {
  pen.subject();
  add_star(pen, 500, 380, 250, 105, 5, kButter, kButterLight);
  // Three small houses under it.
  for (const auto& house : {std::array<int32_t, 2>{250, 0}, {440, 1}, {620, 0}}) {
    const int32_t x = house[0];
    const uint32_t wall = house[1] == 0 ? kSkyLight : kCream;
    pen.subject().box(x, 700, 140, 120, wall, wall, 10);
    pen.triangle(x - 20, 710, x + 160, 710, x + 70, 620, kPinkLight);
    pen.detail().box(x + 50, 740, 40, 50, kButter, kButter, 6);  // a lit window
  }
}

// An egg with stripes and dots (J12: Easter's decorated eggs).
void add_egg(Pen& pen, int32_t x, int32_t y, int32_t w, uint32_t color, uint32_t light, uint32_t band, uint32_t dot) {
  const int32_t h = w * 135 / 100;
  pen.decoration().box(x, y, w, h, color, light);
  pen.detail().box(x + w / 10, y + h * 45 / 100, w * 8 / 10, h / 7, band, band, h / 14);
  pen.circle(x + w * 32 / 100, y + h * 28 / 100, w / 12, dot);
  pen.circle(x + w * 66 / 100, y + h * 30 / 100, w / 12, dot);
  pen.circle(x + w / 2, y + h * 75 / 100, w / 12, dot);
}

void draw_easter(Pen& pen) {
  constexpr int32_t kWidth = 18;
  pen.subject();
  pen.stroke(500, 600, 300, 180, kWidth, kTwig);
  pen.stroke(500, 600, 520, 120, kWidth, kTwig);
  pen.stroke(500, 600, 730, 220, kWidth, kTwig);
  pen.stroke(400, 390, 270, 330, kWidth - 4, kTwig);
  pen.stroke(512, 330, 620, 250, kWidth - 4, kTwig);
  pen.stroke(640, 370, 780, 360, kWidth - 4, kTwig);
  for (const auto& bud : {std::array<int32_t, 2>{290, 160}, {515, 100}, {735, 205}, {260, 320}, {625, 240},
                          {785, 350}}) {
    pen.circle(bud[0], bud[1], 24, kLeafLight);
  }
  // Feathers tied to the twigs.
  pen.box(330, 225, 62, 104, kPink, kPinkLight);
  pen.box(545, 165, 62, 104, kButter, kButterLight);
  pen.box(685, 265, 62, 104, kLilac, kLilacLight);
  pen.box(430, 305, 62, 104, kMint, kWhite);
  pen.box(600, 385, 62, 104, kPeach, kPeachLight);
  // The vase.
  pen.box(390, 560, 220, 270, kSky, kSkyLight, 80);
  pen.detail().box(390, 650, 220, 40, kBowlBand, kBowlBand, 0);
}

void decorate_easter(Pen& pen) {
  add_egg(pen, 170, 650, 120, kPink, kPinkLight, kSky, kButter);
  add_egg(pen, 690, 640, 120, kButter, kButterLight, kPink, kMint);
  add_egg(pen, 260, 760, 95, kMint, kWhite, kLilac, kPink);
  add_egg(pen, 640, 770, 95, kLilac, kLilacLight, kButter, kSky);
}

void draw_spring_birch(Pen& pen) {
  pen.subject().circle(700, 290, 110, kButter, kButterLight);  // the sun
  pen.box(260, 780, 480, 100, kLeaf, kLeafLight);               // grass, inside the disc
  pen.stroke(430, 420, 300, 300, 18, kTwig);                    // branches
  pen.stroke(450, 360, 580, 240, 18, kTwig);
  for (const auto& leaf : {std::array<int32_t, 3>{300, 270, 70}, {380, 220, 80}, {470, 190, 85}, {560, 230, 80},
                           {600, 320, 70}, {300, 370, 60}, {520, 330, 60}}) {
    pen.circle(leaf[0], leaf[1], leaf[2], kLeaf, kLeafLight);
  }
  pen.box(410, 300, 70, 540, kWhite, kWhite, 30);  // the trunk
  pen.detail();
  for (const auto& mark : {std::array<int32_t, 2>{420, 420}, {440, 520}, {415, 640}, {445, 730}}) {
    pen.box(mark[0], mark[1], 30, 14, kBirchMark, kBirchMark, 7);
  }
}

void draw_bird_at_dawn(Pen& pen) {
  // Gökotta (UX review M2): the sun half risen over a low horizon at the right, the branch in from the left edge with
  // the bird on it, clear of the sun.
  pen.subject().circle(660, 705, 112, kButter, kButterLight);  // the sun, its lower half behind the ground
  pen.box(200, 700, 600, 120, kLeaf, kLeafLight, 40);         // the ground at the horizon
  pen.stroke(120, 430, 560, 485, 28, kTwig);                   // the branch
  pen.circle(200, 420, 36, kLeafLight);
  pen.circle(520, 455, 40, kLeafLight);
  // The bird on the branch: tail, body, head, beak, wing, feet; no face (J7).
  pen.triangle(250, 360, 320, 410, 170, 300, kSky, kSkyLight);  // tail
  pen.circle(340, 360, 88, kSky, kSkyLight);
  pen.circle(430, 290, 60, kSky, kSkyLight);
  pen.triangle(482, 272, 482, 306, 535, 289, kButter);  // beak
  pen.detail().box(275, 330, 120, 62, kFlagBlue, kSkyLight);  // wing
  pen.subject().stroke(320, 440, 315, 465, 10, kWood);  // feet
  pen.stroke(360, 440, 362, 468, 10, kWood);
}

void draw_flag(Pen& pen) {
  pen.subject().box(260, 790, 480, 100, kLeaf, kLeafLight);  // grass, inside the disc
  pen.stroke(300, 170, 300, 830, 24, kTwig);                  // the pole
  pen.circle(300, 160, 28, kButter);
  pen.box(312, 210, 430, 280, kFlagBlue, kSkyLight, 24);  // the flag
  pen.detail().box(430, 210, 64, 280, kButter, kButter, 0);
  pen.box(312, 318, 430, 64, kButter, kButter, 0);
}

void decorate_flag(Pen& pen) {
  pen.decoration();
  for (const auto& flower : {std::array<int32_t, 2>{430, 780}, {580, 820}, {720, 770}, {200, 700}}) {
    add_flower(pen, flower[0], flower[1], 44, 5, kWhite, kButter);
  }
}

void draw_lily_of_the_valley(Pen& pen) {
  // Pingstdagen (UX review H2): one broad leaf at an angle behind, one arching stem, large white bells hanging from
  // it; never two parallel upright shapes (they read as a pause sign).
  pen.subject().stroke(290, 780, 440, 420, 150, kLeaf);  // the leaf, broad and leaning
  pen.detail().stroke(305, 750, 430, 450, 10, kLeafDark);
  pen.subject().stroke(390, 840, 337, 420, 18, kLeafLight);  // the stem, rising
  pen.arc(540, 470, 210, 195, 345, 18, kLeafLight);          // and arching over to the right
  constexpr int32_t kBells[][2] = {{212, 60}, {246, 58}, {280, 54}, {312, 50}, {340, 44}};  // angle, radius
  for (const auto& bell : kBells) {
    const int32_t x = at_x(540, 210, bell[0]);
    const int32_t y = at_y(470, 210, bell[0]);
    const int32_t r = bell[1];
    pen.stroke(x, y, x, y + 40, 10, kLeafLight);  // its little stalk
    pen.circle(x, y + 40 + r, r, kWhite, kWhite);
    for (const int32_t dx : std::array<int32_t, 3>{-r * 6 / 10, 0, r * 6 / 10}) {  // the bell's scalloped rim
      pen.circle(x + dx, y + 40 + r * 17 / 10, r * 32 / 100, kWhite);
    }
  }
}

void draw_maypole(Pen& pen) {
  pen.subject().box(260, 790, 480, 100, kLeaf, kLeafLight);  // grass, inside the disc
  pen.stroke(500, 140, 500, 830, 40, kTwig);                  // the pole
  pen.stroke(310, 290, 690, 290, 30, kTwig);                  // the cross bar
  pen.arc(330, 420, 95, 0, 360, 36, kLeaf);                   // the two rings
  pen.arc(670, 420, 95, 0, 360, 36, kLeaf);
  pen.detail();
  for (int32_t y = 180; y <= 760; y += 70) pen.circle(500 + ((y / 70) % 2 == 0 ? -12 : 12), y, 26, kLeaf);
  for (const auto& dot : {std::array<int32_t, 3>{330, 325, 0}, {425, 420, 1}, {330, 515, 2}, {235, 420, 0},
                          {670, 325, 1}, {765, 420, 2}, {670, 515, 0}, {575, 420, 1}}) {
    pen.circle(dot[0], dot[1], 18, dot[2] == 0 ? kPink : dot[2] == 1 ? kButter : kSkyLight);
  }
  pen.circle(500, 130, 30, kButter);
}

void decorate_maypole(Pen& pen) {
  pen.decoration();
  add_flower(pen, 250, 770, 40, 5, kPink, kButter);
  add_flower(pen, 760, 760, 40, 5, kLilac, kButter);
  add_flower(pen, 640, 860, 34, 5, kWhite, kButter);
}

// A candle standing on y 820: its wax, wick, flame and a faint glow.
void add_candle(Pen& pen, int32_t x, int32_t height, bool is_lit) {
  constexpr int32_t kWidth = 130;
  constexpr int32_t kBottom = 820;
  const int32_t top = kBottom - height;
  const int32_t middle = x + kWidth / 2;
  if (is_lit) pen.detail().circle(middle, top - 120, 110, kGlow, kGlow);
  pen.subject().box(x, top, kWidth, height, kSponge, kWhite, 30);
  pen.detail().box(middle - 6, top - 40, 12, 46, kWick, kWick, 6);
  if (is_lit) {
    pen.subject();
    add_flame(pen, middle, top - 30, 56, 130, kButter, kButterLight);
  }
}

void draw_candles(Pen& pen) {
  add_candle(pen, 240, 330, true);
  add_candle(pen, 435, 450, true);
  add_candle(pen, 630, 270, true);
  pen.subject().box(210, 800, 580, 50, kLilacLight);  // the plate
}

void draw_christmas_tree(Pen& pen) {
  pen.subject().box(460, 700, 80, 120, kWood, kWood, 12);  // trunk
  pen.triangle(240, 730, 760, 730, 500, 440, kLeaf, kLeafLight);
  pen.triangle(290, 560, 710, 560, 500, 300, kLeaf, kLeafLight);
  pen.triangle(340, 400, 660, 400, 500, 180, kLeaf, kLeafLight);
  add_star(pen, 500, 175, 70, 30, 5, kButter, kButterLight);
  pen.detail();
  for (const auto& bauble : {std::array<int32_t, 3>{420, 360, 0}, {560, 470, 1}, {400, 530, 2}, {600, 650, 0},
                             {470, 660, 1}, {350, 680, 2}}) {
    pen.circle(bauble[0], bauble[1], 24, bauble[2] == 0 ? kPink : bauble[2] == 1 ? kButter : kSkyLight);
  }
  // Two presents.
  pen.subject().box(260, 740, 140, 100, kPink, kPinkLight, 12);
  pen.box(610, 760, 120, 80, kSky, kSkyLight, 12);
  pen.detail().box(318, 740, 24, 100, kWhite, kWhite, 0);
  pen.box(658, 760, 24, 80, kWhite, kWhite, 0);
}

// The zodiac animals (BD8): round, friendly, no face. Each its own shape; legs at y 700..800.
void add_legs(Pen& pen, std::initializer_list<int32_t> xs, int32_t top, int32_t length, int32_t width, uint32_t color) {
  for (const int32_t x : xs) pen.box(x, top, width, length, color, color, width / 2);
}

void draw_zodiac_animal(Pen& pen, int32_t zodiac) {
  pen.subject();
  switch (zodiac) {
    case 0:  // rat: a small round body, big round ears, a long thin tail
      pen.arc(250, 600, 110, 90, 270, 16, kPink);
      pen.box(250, 500, 380, 260, kLilac, kLilacLight);
      pen.circle(650, 560, 120, kLilac, kLilacLight);
      pen.triangle(740, 520, 740, 610, 830, 575, kLilac, kLilacLight);
      pen.circle(600, 430, 70, kLilac, kLilacLight);
      pen.circle(700, 440, 62, kLilac, kLilacLight);
      pen.detail().circle(600, 430, 40, kPink);
      pen.circle(700, 440, 34, kPink);
      break;
    case 1:  // ox: a sturdy body, curved horns, short legs
      add_legs(pen, {300, 400, 560, 650}, 640, 160, 70, kCream);
      pen.box(250, 420, 480, 280, kCream, kWhite, 130);
      pen.circle(700, 430, 120, kCream, kWhite);
      pen.arc(650, 330, 70, 180, 300, 28, kButter);
      pen.arc(760, 330, 70, 240, 360, 28, kButter);
      pen.detail().box(640, 470, 130, 80, kPink, kPinkLight);
      break;
    case 2:  // tiger: peach with stripes, round ears, a striped tail
      pen.stroke(260, 520, 170, 380, 40, kPeach);
      add_legs(pen, {320, 420, 560, 650}, 640, 150, 70, kPeach);
      pen.box(260, 440, 460, 260, kPeach, kPeachLight);
      pen.circle(680, 430, 130, kPeach, kPeachLight);
      pen.circle(610, 310, 45, kPeach, kPeachLight);
      pen.circle(750, 310, 45, kPeach, kPeachLight);
      pen.detail();
      for (const int32_t x : {360, 440, 520}) pen.box(x, 450, 30, 110, kTigerStripe, kTigerStripe);
      pen.box(660, 330, 40, 20, kTigerStripe, kTigerStripe, 10);
      pen.circle(195, 425, 22, kTigerStripe);
      break;
    case 3:  // rabbit: long ears, a round tail
      pen.circle(240, 640, 70, kWhite);
      pen.box(270, 500, 400, 300, kWhite, kWhite);
      pen.circle(640, 480, 130, kWhite);
      pen.box(560, 180, 70, 260, kWhite, kWhite);
      pen.box(660, 200, 70, 250, kWhite, kWhite);
      pen.detail().box(578, 220, 34, 180, kPink, kPinkLight);
      pen.box(678, 240, 34, 170, kPink, kPinkLight);
      break;
    case 4: {  // dragon (UX review M4): an S body of even width in gold, spines, antler horns, a mane, clawed legs
      pen.stroke(250, 560, 160, 660, 46, kButter);  // the tail
      pen.triangle(150, 640, 200, 700, 110, 720, kPeachLight);
      for (const auto& leg : {std::array<int32_t, 2>{300, 600}, {470, 600}, {580, 690}, {720, 690}}) {
        pen.stroke(leg[0], leg[1], leg[0] - 14, leg[1] + 70, 34, kButter);  // a short leg
        for (const int32_t dx : {-30, -12, 6}) pen.stroke(leg[0] - 14, leg[1] + 70, leg[0] - 14 + dx, leg[1] + 92, 14, kButter);
      }
      pen.arc(380, 560, 130, 180, 360, 80, kButter);  // the S: over the first hump
      pen.arc(640, 560, 130, 0, 180, 80, kButter);    // and under the second
      pen.stroke(770, 560, 790, 450, 80, kButter);    // the neck
      for (const int32_t angle : {200, 235, 270, 305, 340}) {  // spines along the hump
        const int32_t x = at_x(380, 130, angle);
        const int32_t y = at_y(560, 130, angle);
        pen.triangle(at_x(x, 30, angle - 90), at_y(y, 30, angle - 90), at_x(x, 30, angle + 90), at_y(y, 30, angle + 90),
                     at_x(x, 75, angle), at_y(y, 75, angle), kPeachLight);
      }
      pen.triangle(830, 440, 870, 520, 900, 420, kPeachLight);  // the mane
      pen.triangle(830, 500, 860, 580, 890, 500, kPeachLight);
      pen.circle(790, 410, 82, kButter, kButterLight);  // the head
      pen.triangle(850, 380, 850, 450, 920, 420, kButter);  // the snout
      for (const int32_t side : {-1, 1}) {  // antler horns, each with a branch
        const int32_t base = 790 + side * 34;
        pen.stroke(base, 345, base + side * 30, 240, 18, kPeachLight);
        pen.stroke(base + side * 15, 290, base + side * 60, 270, 14, kPeachLight);
      }
      break;
    }
    case 5: {  // snake: a winding chain of rounds, the head at its end
      for (int32_t i = 0; i <= 12; ++i) {
        const int32_t x = 220 + i * 38;
        const int32_t y = 540 + static_cast<int32_t>(std::lround(110 * std::sin(i * 0.62)));
        pen.circle(x, y, 46 + i * 2, kLeafLight, kMint);
      }
      pen.circle(715, 600, 82, kLeafLight, kMint);
      pen.detail();
      for (int32_t i = 1; i <= 11; i += 2) {
        pen.circle(220 + i * 38, 540 + static_cast<int32_t>(std::lround(110 * std::sin(i * 0.62))), 14, kLeaf);
      }
      break;
    }
    case 6:  // horse: a long neck, a mane, a flowing tail
      pen.stroke(280, 500, 200, 660, 50, kButter);
      add_legs(pen, {300, 390, 560, 640}, 620, 200, 60, kPeach);
      pen.box(260, 430, 460, 240, kPeach, kPeachLight);
      pen.stroke(620, 480, 690, 330, 130, kPeach);
      pen.box(640, 240, 120, 210, kPeach, kPeachLight);
      pen.triangle(650, 250, 690, 250, 670, 180, kPeach);
      pen.detail();
      for (const int32_t y : {270, 330, 390, 450}) pen.circle(640 - (y - 270) / 6, y, 34, kButter);
      break;
    case 7:  // goat: a woolly body, curled horns, a small beard
      add_legs(pen, {310, 400, 560, 640}, 650, 160, 54, kCream);
      for (const auto& wool : {std::array<int32_t, 3>{330, 540, 110}, {450, 500, 120}, {570, 540, 110},
                               {450, 600, 110}, {300, 620, 80}, {600, 620, 80}}) {
        pen.circle(wool[0], wool[1], wool[2], kWhite);
      }
      pen.box(640, 380, 150, 190, kCream, kWhite);
      pen.arc(660, 360, 60, 150, 360, 26, kHorn);
      pen.arc(760, 360, 60, 180, 390, 26, kHorn);
      pen.triangle(690, 560, 740, 560, 715, 640, kCream);
      break;
    case 8:  // monkey: a round body, ears at the sides, a curly tail, long arms
      pen.arc(280, 560, 90, 90, 360, 26, kPeach);
      pen.circle(480, 600, 170, kPeach, kPeachLight);
      pen.circle(500, 380, 130, kPeach, kPeachLight);
      pen.circle(360, 380, 55, kPeach, kPeachLight);
      pen.circle(640, 380, 55, kPeach, kPeachLight);
      pen.stroke(620, 560, 720, 700, 50, kPeach);
      pen.detail().box(420, 400, 160, 100, kPeachLight, kCream);
      pen.circle(360, 380, 28, kPink);
      pen.circle(640, 380, 28, kPink);
      break;
    case 9:  // rooster: a round body, a fan of tail feathers, a comb
      pen.box(250, 260, 80, 260, kPink, kPinkLight);
      pen.box(320, 230, 80, 280, kButter, kButterLight);
      pen.box(390, 270, 80, 250, kMint, kWhite);
      pen.stroke(470, 760, 460, 830, 16, kButter);
      pen.stroke(560, 760, 570, 830, 16, kButter);
      pen.circle(500, 610, 180, kCream, kWhite);
      pen.circle(630, 400, 100, kCream, kWhite);
      pen.triangle(725, 390, 725, 440, 790, 415, kButter);
      pen.detail().circle(600, 310, 28, kComb);
      pen.circle(640, 300, 30, kComb);
      pen.circle(680, 315, 26, kComb);
      pen.box(690, 450, 40, 60, kComb, kComb);
      break;
    case 10:  // dog: floppy ears, a tail up
      pen.stroke(270, 520, 200, 380, 40, kCream);
      add_legs(pen, {310, 400, 560, 640}, 640, 160, 64, kCream);
      pen.box(260, 450, 460, 250, kCream, kWhite);
      pen.circle(670, 420, 130, kCream, kWhite);
      pen.box(560, 360, 70, 170, kBun, kBunLight);
      pen.box(720, 360, 70, 170, kBun, kBunLight);
      pen.detail().box(650, 470, 110, 70, kBunLight, kBunLight);
      break;
    default:  // 11, pig: round and pink, a snout, small ears, a curly tail
      pen.arc(240, 560, 60, 0, 300, 20, kPink);
      add_legs(pen, {330, 420, 560, 640}, 680, 120, 64, kPink);
      pen.box(280, 450, 440, 300, kPinkLight, kWhite);
      pen.circle(670, 500, 130, kPinkLight, kWhite);
      pen.triangle(600, 400, 650, 380, 610, 320, kPink);
      pen.triangle(700, 380, 750, 400, 740, 320, kPink);
      pen.detail().box(700, 500, 100, 70, kPink, kPink);
      break;
  }
}

// Lunar New Year's plum blossoms near the rim (the animal is the year's own decoration, J12).
// A gold coin with its square hole (Lunar New Year).
void add_coin(Pen& pen, int32_t cx, int32_t cy, int32_t r) {
  pen.decoration().circle(cx, cy, r, kButter, kButterLight);
  pen.detail().box(cx - r * 30 / 100, cy - r * 30 / 100, r * 60 / 100, r * 60 / 100, kSpiral, kSpiral, r / 10);
}

// A mandarin orange with its leaf (Lunar New Year).
void add_mandarin(Pen& pen, int32_t cx, int32_t cy, int32_t r) {
  pen.decoration().circle(cx, cy, r, kPeach, kPeachLight);
  pen.box(cx - r * 10 / 100, cy - r * 115 / 100, r * 60 / 100, r * 40 / 100, kLeaf, kLeafLight, r / 5);
}

// Lunar New Year's decorations depend on the year's animal (owner 2026-12-09): plum blossoms, gold coins or mandarin
// oranges by turn (rat blossoms, ox coins, tiger mandarins …), with a sparkle at the top.
void decorate_zodiac(Pen& pen, int32_t zodiac) {
  constexpr int32_t kPlaces[][3] = {{210, 250, 60}, {800, 230, 50}, {150, 520, 40}, {860, 560, 40}};
  for (const auto& place : kPlaces) {
    switch (zodiac % 3) {
      case 0: add_flower(pen.decoration(), place[0], place[1], place[2], 5, place[2] >= 50 ? kPinkLight : kWhite, kButter);
              break;
      case 1: add_coin(pen, place[0], place[1], place[2] * 80 / 100); break;
      default: add_mandarin(pen, place[0], place[1] + place[2] / 5, place[2] * 75 / 100); break;
    }
  }
  pen.decoration();
  add_sparkle(pen, 500, 130, 40, kButterLight);
}

void draw_lanterns(Pen& pen) {
  struct Lantern {
    int32_t cx, top, w, h;
  };
  for (const Lantern lantern : {Lantern{290, 300, 200, 230}, Lantern{510, 200, 240, 270}, Lantern{720, 340, 180, 210}}) {
    pen.subject().stroke(lantern.cx, 120, lantern.cx, lantern.top, 10, kTwig);
    pen.box(lantern.cx - lantern.w / 2, lantern.top, lantern.w, lantern.h, kCoral, kCoralLight, lantern.w * 4 / 10);
    pen.box(lantern.cx - lantern.w / 4, lantern.top - 20, lantern.w / 2, 40, kButter, kButter, 12);
    pen.box(lantern.cx - lantern.w / 4, lantern.top + lantern.h - 20, lantern.w / 2, 40, kButter, kButter, 12);
    pen.stroke(lantern.cx, lantern.top + lantern.h + 20, lantern.cx, lantern.top + lantern.h + 110, 14, kButter);
    pen.detail().box(lantern.cx - 8, lantern.top + 20, 16, lantern.h - 40, kCoralLight, kCoralLight, 8);
  }
}

void decorate_lanterns(Pen& pen) {
  pen.decoration();
  pen.circle(220, 720, 60, kButterLight);  // the full moon, low
  for (const auto& star : {std::array<int32_t, 2>{380, 790}, {640, 760}, {820, 640}, {160, 450}}) {
    add_sparkle(pen, star[0], star[1], 30, kButterLight);
  }
}

void draw_dragon_boat(Pen& pen) {
  pen.subject();
  // Paddlers: round heads and paddles over the side.
  for (const int32_t x : {340, 440, 540, 640}) {
    pen.stroke(x + 30, 520, x - 30, 690, 14, kTwig);
    pen.circle(x, 470, 40, kCream);
  }
  pen.box(170, 540, 640, 120, kButter, kButterLight);           // the hull
  pen.triangle(170, 600, 230, 560, 140, 440, kButter, kButterLight);  // the tail, up
  pen.stroke(780, 590, 830, 420, 60, kButter);                  // the neck
  pen.circle(830, 400, 60, kButter, kButterLight);              // the head, no face
  pen.detail();
  for (const int32_t x : {260, 360, 460, 560, 660}) pen.arc(x, 600, 40, 20, 160, 10, kRib);
  pen.stroke(800, 360, 790, 300, 12, kRib);
  pen.stroke(850, 360, 870, 300, 12, kRib);
}

void decorate_dragon_boat(Pen& pen) {
  pen.decoration();
  for (const int32_t x : {220, 380, 540, 700}) pen.arc(x, 760, 70, 200, 340, 24, kSkyLight);
  for (const int32_t x : {300, 460, 620}) pen.arc(x, 830, 60, 200, 340, 22, kSkyLight);
}

void draw_moon_and_rabbit(Pen& pen) {
  pen.subject().circle(600, 380, 250, kButter, kButterLight);  // the moon
  pen.detail().circle(520, 300, 40, kButterLight);
  pen.circle(680, 460, 30, kButterLight);
  // The rabbit in front of it, lower left: body, head, ears, tail.
  pen.subject().box(220, 780, 400, 80, kLilacLight, kWhite);  // a cloud it sits on
  pen.circle(200, 690, 50, kWhite);
  pen.box(230, 600, 300, 220, kWhite, kWhite);
  pen.circle(470, 570, 100, kWhite);
  pen.box(410, 340, 55, 220, kWhite, kWhite);
  pen.box(490, 360, 55, 210, kWhite, kWhite);
  pen.detail().box(424, 370, 27, 150, kPink, kPinkLight);
  pen.box(504, 390, 27, 140, kPink, kPinkLight);
}

void decorate_night_stars(Pen& pen) {
  pen.decoration();
  add_sparkle(pen, 200, 280, 36, kButterLight);
  add_sparkle(pen, 300, 160, 26, kButterLight);
  add_sparkle(pen, 860, 640, 30, kButterLight);
}

void draw_chrysanthemums(Pen& pen) {
  pen.subject();
  pen.stroke(330, 440, 420, 830, 18, kLeafLight);
  pen.stroke(640, 380, 560, 830, 18, kLeafLight);
  pen.stroke(500, 560, 490, 830, 18, kLeafLight);
  pen.box(370, 620, 120, 70, kLeaf, kLeafLight);
  pen.box(540, 660, 120, 70, kLeaf, kLeafLight);
  for (const auto& flower : {std::array<int32_t, 4>{330, 400, 150, 0}, {650, 350, 140, 1}, {500, 540, 120, 2}}) {
    const uint32_t petal = flower[3] == 0 ? kButter : flower[3] == 1 ? kWhite : kPeach;
    for (int32_t i = 0; i < 14; ++i) {
      const double angle = i * 360.0 / 14;
      pen.stroke(flower[0], flower[1], at_x(flower[0], flower[2] * 8 / 10, angle),
                 at_y(flower[1], flower[2] * 8 / 10, angle), flower[2] * 30 / 100, petal);
    }
    pen.detail().circle(flower[0], flower[1], flower[2] * 30 / 100, kBun);
    pen.subject();
  }
}

void draw_willow(Pen& pen) {
  // Qingming (UX review M3): a clear trunk, the crown arching from the top, five thick strands of light yellow green.
  pen.subject().stroke(480, 850, 500, 300, 64, kTwig);   // the trunk
  pen.arc(500, 460, 250, 195, 345, 40, kTwig);           // the crown's arch
  for (int32_t i = 0; i < 5; ++i) {
    const double angle = 210.0 + i * 30.0;
    const int32_t x = at_x(500, 235, angle);
    const int32_t top = at_y(500 - 40, 235, angle);
    const int32_t bottom = 640 + (i % 2) * 90;
    pen.stroke(x, top, x + 10, bottom, 26, kWillow);
    for (int32_t y = top + 50; y < bottom - 20; y += 70) {
      pen.box(x - 30 + ((y / 70) % 2) * 32, y, 34, 52, kWillow, kWillow);  // leaves along it, left and right
    }
  }
}

void decorate_willow(Pen& pen) {
  pen.decoration();
  for (const auto& drop : {std::array<int32_t, 2>{200, 400}, {850, 450}, {720, 760}, {430, 790}, {580, 860}}) {
    pen.box(drop[0], drop[1], 22, 56, kSkyLight, kWhite);
  }
}

void draw_tangyuan(Pen& pen) {
  pen.subject();
  pen.circle(420, 500, 80, kWhite);  // the balls, over the rim
  pen.circle(560, 490, 85, kPinkLight, kWhite);
  pen.circle(500, 430, 75, kButterLight, kWhite);
  pen.box(230, 520, 540, 260, kSky, kSkyLight, 130);  // the bowl
  pen.box(210, 510, 580, 60, kSkyLight, kWhite, 30);  // its rim
  pen.box(400, 770, 200, 50, kSky, kSky, 20);         // its foot
  pen.detail().box(250, 640, 500, 36, kBowlBand, kBowlBand, 18);
  pen.subject().stroke(700, 380, 610, 540, 30, kCream);  // the spoon
}

void decorate_steam(Pen& pen) {
  pen.decoration();
  pen.arc(400, 300, 60, 100, 260, 16, kWhite);
  pen.arc(400, 180, 60, 280, 440, 16, kWhite);
  pen.arc(600, 280, 50, 100, 260, 16, kWhite);
  pen.arc(600, 180, 50, 280, 440, 16, kWhite);
}

void draw_bonfire(Pen& pen) {
  pen.subject();
  pen.stroke(270, 820, 730, 720, 50, kWood);  // logs
  pen.stroke(270, 720, 730, 820, 50, kWood);
  add_flame(pen, 400, 760, 180, 380, kPeach, kPeachLight);
  add_flame(pen, 610, 760, 170, 360, kPeach, kPeachLight);
  add_flame(pen, 500, 770, 240, 520, kButter, kButterLight);
  pen.detail();
  add_flame(pen, 500, 760, 120, 280, kButterLight, kWhite);
}

void decorate_bonfire(Pen& pen) {
  pen.decoration();
  for (const auto& spark : {std::array<int32_t, 3>{300, 330, 22}, {690, 300, 20}, {380, 200, 16}, {620, 170, 18},
                            {220, 480, 16}, {780, 450, 18}, {500, 130, 14}}) {
    pen.circle(spark[0], spark[1], spark[2], spark[0] % 3 == 0 ? kPeach : kButter);
  }
  add_sparkle(pen, 250, 260, 30, kButterLight);
  add_sparkle(pen, 760, 220, 34, kButterLight);
}

void draw_pumpkin(Pen& pen) {
  pen.subject();
  pen.stroke(500, 400, 530, 300, 40, kLeafLight);  // the stem
  pen.box(580, 300, 120, 70, kLeaf, kLeafLight);    // a leaf
  pen.box(220, 400, 300, 400, kPeach, kPeachLight);
  pen.box(480, 400, 300, 400, kPeach, kPeachLight);
  pen.box(330, 390, 340, 420, kPeach, kPeachLight);
  pen.detail();
  pen.arc(500, 600, 120, 240, 300, 14, kRib);
  pen.stroke(400, 420, 380, 780, 12, kRib);
  pen.stroke(600, 420, 620, 780, 12, kRib);
}

// A bat: a round body and two pointed wings.
void add_bat(Pen& pen, int32_t cx, int32_t cy, int32_t w) {
  pen.triangle(cx, cy, cx - w / 2, cy - w / 4, cx - w / 3, cy + w / 6, kBat);
  pen.triangle(cx, cy, cx + w / 2, cy - w / 4, cx + w / 3, cy + w / 6, kBat);
  pen.circle(cx, cy, w / 8, kBat);
}

void decorate_pumpkin(Pen& pen) {
  // UX review L5: the moon larger, top left, away from the stem; the bats to the right.
  pen.decoration();
  pen.arc(270, 300, 130, 110, 250, 56, kButterLight);  // a thin moon
  add_bat(pen, 700, 220, 140);
  add_bat(pen, 540, 140, 100);
  add_bat(pen, 820, 520, 100);
  add_sparkle(pen, 180, 560, 26, kButterLight);
}

void draw_lucia_crown(Pen& pen) {
  for (const int32_t x : {270, 380, 470, 560, 670}) {
    const int32_t height = x == 470 ? 300 : x == 380 || x == 560 ? 250 : 200;
    pen.detail().circle(x + 30, 600 - height - 70, 70, kGlow, kGlow);
    pen.subject().box(x, 600 - height, 60, height, kWhite, kWhite, 20);
    add_flame(pen, x + 30, 590 - height, 44, 100, kButter, kButterLight);
  }
  pen.subject().box(220, 580, 560, 150, kLeaf, kLeafLight);  // the wreath of lingonberry leaves
  pen.detail();
  for (int32_t x = 260; x <= 740; x += 60) pen.box(x - 26, 600 + (x / 60 % 2) * 40, 52, 36, kLeafDark, kLeafDark);
  for (const int32_t x : {300, 420, 540, 660}) pen.circle(x, 690, 16, kBerry);
}

void draw_semla(Pen& pen) {
  pen.subject().box(200, 770, 600, 70, kSkyLight);              // the plate
  pen.box(240, 560, 520, 230, kBun, kBunLight, 110);              // the bun
  for (int32_t x = 270; x <= 730; x += 76) pen.circle(x, 520, 62, kWhite);  // the cream
  pen.box(270, 300, 460, 210, kBun, kBunLight);                   // the lid
  pen.detail();
  for (const auto& dot : {std::array<int32_t, 2>{380, 340}, {470, 320}, {560, 330}, {640, 360}, {420, 390},
                          {520, 380}, {610, 410}, {330, 400}}) {
    pen.circle(dot[0], dot[1], 18, kWhite);  // the icing sugar
  }
}

void draw_hearts(Pen& pen) {
  // UX review L4: the small heart clear of the big one, so the big one never looks bitten.
  pen.subject();
  add_heart(pen, 450, 560, 460, kPink, kPinkLight);
  add_heart(pen, 740, 300, 180, kWhite, kWhite);
}

void decorate_hearts(Pen& pen) {
  pen.decoration();
  add_heart(pen, 210, 280, 90, kPinkLight, kWhite);
  add_heart(pen, 820, 650, 80, kPinkLight, kWhite);
  add_heart(pen, 230, 760, 70, kWhite, kWhite);
  add_sparkle(pen, 820, 200, 30, kButterLight);
}

void draw_bouquet(Pen& pen) {
  pen.subject();
  for (const auto& stem : {std::array<int32_t, 2>{340, 330}, {500, 250}, {660, 330}, {420, 420}, {590, 420}}) {
    pen.stroke(500, 700, stem[0], stem[1], 16, kLeafLight);
  }
  pen.box(300, 460, 90, 160, kLeaf, kLeafLight);
  pen.box(610, 460, 90, 160, kLeaf, kLeafLight);
  add_flower(pen, 340, 320, 100, 6, kPink, kButter);
  add_flower(pen, 500, 240, 110, 6, kButter, kWhite);
  add_flower(pen, 660, 320, 100, 6, kLilac, kButter);
  add_flower(pen, 420, 430, 80, 5, kWhite, kPink);
  add_flower(pen, 590, 430, 80, 5, kPeach, kButter);
  pen.triangle(330, 560, 670, 560, 500, 870, kSkyLight, kWhite);  // the paper
  pen.detail().circle(470, 640, 36, kPink);                          // the bow
  pen.circle(530, 640, 36, kPink);
  pen.circle(500, 645, 22, kPinkLight);
}

void draw_necktie(Pen& pen) {
  pen.subject();
  pen.triangle(320, 180, 480, 200, 420, 340, kWhite);  // the collar
  pen.triangle(680, 180, 520, 200, 580, 340, kWhite);
  pen.triangle(440, 220, 560, 220, 530, 320, kFlagBlue, kSkyLight);  // the knot
  pen.triangle(440, 220, 470, 320, 530, 320, kFlagBlue, kSkyLight);
  pen.triangle(470, 320, 530, 320, 600, 700, kFlagBlue, kSkyLight);  // the blade
  pen.triangle(470, 320, 400, 700, 600, 700, kFlagBlue, kSkyLight);
  pen.triangle(400, 700, 600, 700, 500, 830, kFlagBlue, kFlagBlue);
  pen.detail();
  for (const int32_t y : {420, 520, 620, 720}) pen.stroke(430, y + 30, 570, y - 30, 22, kTieStripe);
}

void decorate_necktie(Pen& pen) {
  pen.decoration();
  add_sparkle(pen, 230, 520, 40, kButterLight);
  add_sparkle(pen, 780, 480, 34, kButterLight);
}

void draw_advent_candles(Pen& pen) {
  for (int32_t i = 0; i < 4; ++i) {
    const int32_t x = 250 + i * 135;
    if (i == 0) pen.detail().circle(x + 35, 330, 90, kGlow, kGlow);
    pen.subject().box(x, 420, 70, 230, kLilacLight, kWhite, 20);
    pen.detail().box(x + 29, 390, 12, 36, kWick, kWick, 6);
    if (i == 0) {
      pen.subject();
      add_flame(pen, x + 35, 410, 48, 110, kButter, kButterLight);
    }
  }
  pen.subject().box(180, 640, 640, 120, kBun, kBunLight, 60);  // the candlestick
  pen.detail();
  for (int32_t x = 230; x <= 770; x += 90) pen.circle(x, 650, 26, kLeafDark);
  for (const int32_t x : {290, 470, 650}) pen.circle(x, 655, 14, kBerry);
}

void draw_cinnamon_bun(Pen& pen) {
  pen.subject().box(180, 760, 640, 70, kSkyLight);  // the plate
  pen.circle(500, 500, 280, kBun, kBunLight);
  pen.detail();
  pen.arc(500, 500, 220, 200, 520, 30, kCinnamon);
  pen.arc(520, 490, 150, 40, 340, 30, kCinnamon);
  pen.arc(500, 500, 80, 200, 500, 30, kCinnamon);
  for (const auto& pearl : {std::array<int32_t, 2>{400, 380}, {600, 400}, {470, 600}, {640, 560}, {350, 540},
                            {540, 330}, {420, 470}, {590, 480}}) {
    pen.box(pearl[0] - 14, pearl[1] - 12, 28, 24, kWhite, kWhite, 6);
  }
}

// The lunar birthday (BD6, owner 2026-12-09): 福 upright in gold on a red diamond (a square turned 45°), a gold rim.
void draw_fu(Pen& pen) {
  const auto diamond = [&pen](int32_t half, uint32_t color, uint32_t top) {
    pen.triangle(500 - half, 500, 500 + half, 500, 500, 500 - half, top, top);  // the upper half, lit
    pen.triangle(500 - half, 500, 500 + half, 500, 500, 500 + half, color, color);
  };
  pen.subject();
  diamond(360, kFuGold, kFuGoldLight);
  pen.detail();
  diamond(316, kFuRed, kFuRedLight);
  pen.glyph(335, 335, 330, kFuGold);  // inside the red's inscribed square (half side 158)
}

// ── The pictures ──

Backdrop get_backdrop(ArtMotif motif) {
  switch (motif) {
    case ArtMotif::cake: return kRose;
    case ArtMotif::fireworks: return kNight;
    case ArtMotif::star: return kNight;
    case ArtMotif::easter: return kSage;
    case ArtMotif::spring_birch: return kSpringBlue;
    case ArtMotif::bird_at_dawn: return kDawn;
    case ArtMotif::flag: return kTeal;
    case ArtMotif::lily_of_the_valley: return kForest;
    case ArtMotif::maypole: return kSpringBlue;
    case ArtMotif::candles: return kDusk;
    case ArtMotif::christmas_tree: return kNight;
    case ArtMotif::zodiac: return kLunarRed;
    case ArtMotif::lanterns: return kNight;
    case ArtMotif::dragon_boat: return kTeal;
    case ArtMotif::moon_and_rabbit: return kNight;
    case ArtMotif::chrysanthemums: return kSlate;
    case ArtMotif::willow: return kMist;
    case ArtMotif::tangyuan: return kPlum;
    case ArtMotif::bonfire: return kNight;
    case ArtMotif::pumpkin: return kSpooky;
    case ArtMotif::lucia_crown: return kNight;
    case ArtMotif::semla: return kSpringBlue;
    case ArtMotif::hearts: return kRose;
    case ArtMotif::bouquet: return kSage;
    case ArtMotif::necktie: return kSlate;
    case ArtMotif::advent_candles: return kNight;
    case ArtMotif::cinnamon_bun: return kTeal;
    case ArtMotif::fu: return kNight;  // red and gold stand out on the night blue
  }
  return kNight;
}

void draw_subject(Pen& pen, const ArtSpec& spec) {
  switch (spec.motif) {
    case ArtMotif::cake: draw_cake(pen); break;
    case ArtMotif::fireworks: draw_fireworks(pen); break;
    case ArtMotif::star: draw_star(pen); break;
    case ArtMotif::easter: draw_easter(pen); break;
    case ArtMotif::spring_birch: draw_spring_birch(pen); break;
    case ArtMotif::bird_at_dawn: draw_bird_at_dawn(pen); break;
    case ArtMotif::flag: draw_flag(pen); break;
    case ArtMotif::lily_of_the_valley: draw_lily_of_the_valley(pen); break;
    case ArtMotif::maypole: draw_maypole(pen); break;
    case ArtMotif::candles: draw_candles(pen); break;
    case ArtMotif::christmas_tree: draw_christmas_tree(pen); break;
    case ArtMotif::zodiac: draw_zodiac_animal(pen, std::clamp<int32_t>(spec.zodiac, 0, kZodiacCount - 1)); break;
    case ArtMotif::lanterns: draw_lanterns(pen); break;
    case ArtMotif::dragon_boat: draw_dragon_boat(pen); break;
    case ArtMotif::moon_and_rabbit: draw_moon_and_rabbit(pen); break;
    case ArtMotif::chrysanthemums: draw_chrysanthemums(pen); break;
    case ArtMotif::willow: draw_willow(pen); break;
    case ArtMotif::tangyuan: draw_tangyuan(pen); break;
    case ArtMotif::bonfire: draw_bonfire(pen); break;
    case ArtMotif::pumpkin: draw_pumpkin(pen); break;
    case ArtMotif::lucia_crown: draw_lucia_crown(pen); break;
    case ArtMotif::semla: draw_semla(pen); break;
    case ArtMotif::hearts: draw_hearts(pen); break;
    case ArtMotif::bouquet: draw_bouquet(pen); break;
    case ArtMotif::necktie: draw_necktie(pen); break;
    case ArtMotif::advent_candles: draw_advent_candles(pen); break;
    case ArtMotif::cinnamon_bun: draw_cinnamon_bun(pen); break;
    case ArtMotif::fu: draw_fu(pen); break;
  }
}

// The decorations near the rim (J12), in the whole picture's box.
void draw_decorations(Pen& pen, const ArtSpec& spec) {
  const ArtMotif motif = spec.motif;
  switch (motif) {
    case ArtMotif::cake:
    case ArtMotif::fu: add_birthday_sparkles(pen); break;
    case ArtMotif::fireworks:
    case ArtMotif::christmas_tree:
      // The snow bank is a ground to stand on: none under the hanging 福 sign that leads a lunar birthday's picture.
      add_snow(pen, !(spec.has_birthday && spec.is_lunar_birthday));
      break;
    case ArtMotif::star:
    case ArtMotif::lucia_crown:
    case ArtMotif::advent_candles: add_snow(pen, false); break;
    case ArtMotif::easter: decorate_easter(pen); break;
    case ArtMotif::flag: decorate_flag(pen); break;
    case ArtMotif::maypole: decorate_maypole(pen); break;
    case ArtMotif::zodiac: decorate_zodiac(pen, spec.zodiac); break;
    case ArtMotif::lanterns: decorate_lanterns(pen); break;
    case ArtMotif::dragon_boat: decorate_dragon_boat(pen); break;
    case ArtMotif::moon_and_rabbit: decorate_night_stars(pen); break;
    case ArtMotif::willow: decorate_willow(pen); break;
    case ArtMotif::tangyuan: decorate_steam(pen); break;
    case ArtMotif::bonfire: decorate_bonfire(pen); break;
    case ArtMotif::pumpkin: decorate_pumpkin(pen); break;
    case ArtMotif::hearts: decorate_hearts(pen); break;
    case ArtMotif::necktie: decorate_necktie(pen); break;
    case ArtMotif::spring_birch:
    case ArtMotif::bird_at_dawn:
    case ArtMotif::lily_of_the_valley:
    case ArtMotif::candles:
    case ArtMotif::chrysanthemums:
    case ArtMotif::semla:
    case ArtMotif::bouquet:
    case ArtMotif::cinnamon_bun: break;  // the subject says it all
  }
}

}  // namespace

Scene make_scene(const ArtSpec& spec) {
  Scene scene;
  Pen pen(scene, 0, 0, 1000);
  const Backdrop backdrop = get_backdrop(spec.motif);
  pen.set_layer(Layer::backdrop);
  pen.box(40, 40, 920, 920, backdrop.bottom, backdrop.top);
  const bool is_combined = spec.has_birthday && spec.motif != ArtMotif::cake && spec.motif != ArtMotif::fu;
  if (is_combined) {
    // BD7: the day's decorations and the birthday's sparkles around both; the cake (a lunar birthday's 福 diamond) large
    // at the left, the day's subject smaller at the right, lower.
    draw_decorations(pen, spec);
    add_birthday_sparkles(pen);
    // The day's subject first, so the cake drawn after it stays whole where the two meet (the cake leads). The cake
    // 60 % of the picture, left and higher; the day's subject 50 %, right and lower, large enough to say the day from
    // across a room (UX review M1). Each inside the disc: its own disc (46 % of its box) within the picture's.
    Pen day = pen.sub(430, 350, 500);
    draw_subject(day, spec);
    Pen cake = pen.sub(60, 130, 600);
    if (spec.is_lunar_birthday) {
      draw_fu(cake);
    } else {
      draw_cake(cake);
    }
    return scene;
  }
  draw_decorations(pen, spec);
  draw_subject(pen, spec);
  return scene;
}

float get_oklab_lightness(uint32_t rgb) {
  const auto to_linear = [](uint32_t channel) {
    const double c = static_cast<double>(channel & 0xFFU) / 255.0;
    return c <= 0.04045 ? c / 12.92 : std::pow((c + 0.055) / 1.055, 2.4);
  };
  const double r = to_linear(rgb >> 16);
  const double g = to_linear(rgb >> 8);
  const double b = to_linear(rgb);
  const double l = std::cbrt(0.4122214708 * r + 0.5363325363 * g + 0.0514459929 * b);
  const double m = std::cbrt(0.2119034982 * r + 0.6806995451 * g + 0.1073969566 * b);
  const double s = std::cbrt(0.0883024619 * r + 0.2817188376 * g + 0.6299787005 * b);
  return static_cast<float>(0.2104542553 * l + 0.7936177850 * m - 0.0040720468 * s);
}

}  // namespace art

std::string get_art_key(const ArtSpec& spec) {
  static constexpr const char* kNames[kArtMotifCount] = {
      "cake",          "fireworks",      "star",          "easter",       "spring_birch", "bird_at_dawn",
      "flag",          "lily_of_the_valley", "maypole",   "candles",      "christmas_tree", "zodiac",
      "lanterns",      "dragon_boat",    "moon_and_rabbit", "chrysanthemums", "willow",   "tangyuan",
      "bonfire",       "pumpkin",        "lucia_crown",   "semla",        "hearts",       "bouquet",
      "necktie",       "advent_candles", "cinnamon_bun", "fu"};
  const auto index = static_cast<size_t>(spec.motif);
  std::string key = index < static_cast<size_t>(kArtMotifCount) ? kNames[index] : "unknown";
  if (spec.motif == ArtMotif::zodiac) key += "-" + std::to_string(std::clamp<int32_t>(spec.zodiac, 0, kZodiacCount - 1));
  if (spec.has_birthday && spec.motif != ArtMotif::cake && spec.motif != ArtMotif::fu) {
    key += spec.is_lunar_birthday ? "+fu" : "+cake";
  }
  return key;
}

}  // namespace ui_kit
