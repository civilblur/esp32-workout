#include "ui_kit/art_scene.h"

#include <algorithm>
#include <cmath>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "doctest/doctest.h"

using namespace ui_kit;
using namespace ui_kit::art;

namespace {

bool is_birthday_motif(ArtMotif motif) { return motif == ArtMotif::cake || motif == ArtMotif::fu; }

// Every picture the device can show: each motif alone, the twelve zodiac animals, and each day's motif with a
// birthday, the cake's or the lunar birthday's 福 leading (BD7).
std::vector<ArtSpec> get_every_spec() {
  std::vector<ArtSpec> specs;
  for (int32_t motif = 0; motif < kArtMotifCount; ++motif) {
    const auto art_motif = static_cast<ArtMotif>(motif);
    const int32_t animals = art_motif == ArtMotif::zodiac ? kZodiacCount : 1;
    for (int32_t zodiac = 0; zodiac < animals; ++zodiac) {
      specs.push_back({art_motif, zodiac, false});
      if (is_birthday_motif(art_motif)) continue;
      specs.push_back({art_motif, zodiac, true});
      specs.push_back({art_motif, zodiac, true, true});
    }
  }
  return specs;
}

std::vector<uint32_t> get_colors(const Scene& scene, Layer layer) {
  std::vector<uint32_t> colors;
  for (const Shape& shape : scene.shapes) {
    if (shape.layer != layer) continue;
    colors.push_back(shape.color);
    if (shape.kind == ShapeKind::box || shape.kind == ShapeKind::triangle) colors.push_back(shape.top_color);
  }
  return colors;
}

// The smallest contrast step between the backdrop's colours and the layer's.
float get_smallest_step(const Scene& scene, Layer layer) {
  float smallest = 1.0F;
  for (const uint32_t backdrop : get_colors(scene, Layer::backdrop)) {
    for (const uint32_t color : get_colors(scene, layer)) {
      smallest = std::min(smallest, std::fabs(get_oklab_lightness(color) - get_oklab_lightness(backdrop)));
    }
  }
  return smallest;
}


// The round backdrop: the circle of radius 460 around (500, 500) (make_scene's backdrop box 40, 40, 920, 920).
constexpr double kBackdropCx = 500.0;
constexpr double kBackdropCy = 500.0;
constexpr double kBackdropR = 460.0;
constexpr double kTolerance = 2.0;  // a sample's rounding

bool is_on_backdrop(double x, double y) {
  return std::hypot(x - kBackdropCx, y - kBackdropCy) <= kBackdropR + kTolerance;
}

// Points inside a shape, every 4 thousandths (its painted area, as art.cpp draws it).
std::vector<std::pair<double, double>> get_samples(const Shape& shape) {
  std::vector<std::pair<double, double>> points;
  constexpr double kStep = 4.0;
  switch (shape.kind) {
    case ShapeKind::box: {
      const double x0 = shape.p[0], y0 = shape.p[1], w = shape.p[2], h = shape.p[3];
      const double r = shape.radius < 0 ? std::min(w, h) / 2 : std::min<double>(shape.radius, std::min(w, h) / 2);
      for (double y = y0; y <= y0 + h; y += kStep) {
        for (double x = x0; x <= x0 + w; x += kStep) {
          // Inside the rounded box: within r of the inner rectangle.
          const double dx = std::max({x0 + r - x, 0.0, x - (x0 + w - r)});
          const double dy = std::max({y0 + r - y, 0.0, y - (y0 + h - r)});
          if (std::hypot(dx, dy) <= r) points.emplace_back(x, y);
        }
      }
      break;
    }
    case ShapeKind::triangle: {
      const double ax = shape.p[0], ay = shape.p[1], bx = shape.p[2], by = shape.p[3], cx = shape.p[4], cy = shape.p[5];
      const auto side = [](double px, double py, double qx, double qy, double x, double y) {
        return (qx - px) * (y - py) - (qy - py) * (x - px);
      };
      for (double y = std::min({ay, by, cy}); y <= std::max({ay, by, cy}); y += kStep) {
        for (double x = std::min({ax, bx, cx}); x <= std::max({ax, bx, cx}); x += kStep) {
          const double d1 = side(ax, ay, bx, by, x, y), d2 = side(bx, by, cx, cy, x, y), d3 = side(cx, cy, ax, ay, x, y);
          const bool has_negative = d1 < 0 || d2 < 0 || d3 < 0, has_positive = d1 > 0 || d2 > 0 || d3 > 0;
          if (!(has_negative && has_positive)) points.emplace_back(x, y);
        }
      }
      points.emplace_back(ax, ay);
      points.emplace_back(bx, by);
      points.emplace_back(cx, cy);
      break;
    }
    case ShapeKind::stroke: {
      const double length = std::hypot(shape.p[2] - shape.p[0], shape.p[3] - shape.p[1]);
      const int32_t steps = std::max(1, static_cast<int32_t>(length / kStep));
      for (int32_t i = 0; i <= steps; ++i) {
        const double t = static_cast<double>(i) / steps;
        const double x = shape.p[0] + t * (shape.p[2] - shape.p[0]), y = shape.p[1] + t * (shape.p[3] - shape.p[1]);
        for (int32_t a = 0; a < 360; a += 30) {  // the round pen: width / 2 around the line
          points.emplace_back(x + shape.width / 2.0 * std::cos(a * 3.14159265 / 180),
                              y + shape.width / 2.0 * std::sin(a * 3.14159265 / 180));
        }
      }
      break;
    }
    case ShapeKind::glyph: {
      // The character's em box (p = x, y, size, size): the glyph is drawn inside it.
      for (double y = shape.p[1]; y <= shape.p[1] + shape.p[3]; y += kStep) {
        for (double x = shape.p[0]; x <= shape.p[0] + shape.p[2]; x += kStep) points.emplace_back(x, y);
      }
      break;
    }
    case ShapeKind::arc: {
      // LVGL paints an arc from r - w to r, with round caps (w / 2) past both end angles (art.cpp: rounded).
      const double cx = shape.p[0], cy = shape.p[1], r = shape.p[2], w = shape.width;
      const int32_t start = shape.p[3];
      const bool is_whole = shape.p[4] - shape.p[3] >= 360;
      const int32_t end = is_whole ? start + 360 : start + ((shape.p[4] - start) % 360 + 360) % 360;
      const auto at = [&](double radius, double degrees) {
        return std::pair<double, double>{cx + radius * std::cos(degrees * 3.14159265 / 180),
                                         cy + radius * std::sin(degrees * 3.14159265 / 180)};
      };
      for (int32_t a = start; a <= end; a += 2) {
        for (double radius = std::max(0.0, r - w); radius <= r; radius += kStep) points.push_back(at(radius, a));
        points.push_back(at(r, a));
      }
      if (!is_whole) {
        for (const int32_t a : {start, end}) {
          const auto [mx, my] = at(r - w / 2, a);
          for (int32_t d = 0; d < 360; d += 30) {
            points.emplace_back(mx + w / 2 * std::cos(d * 3.14159265 / 180), my + w / 2 * std::sin(d * 3.14159265 / 180));
          }
        }
      }
      break;
    }
  }
  return points;
}

}  // namespace

TEST_CASE("OKLab lightness") {
  CHECK(get_oklab_lightness(0x000000) == doctest::Approx(0.0F).epsilon(0.001));
  CHECK(get_oklab_lightness(0xFFFFFF) == doctest::Approx(1.0F).epsilon(0.001));
  CHECK(get_oklab_lightness(0x808080) == doctest::Approx(0.5999F).epsilon(0.002));
  CHECK(get_oklab_lightness(0xFF0000) == doctest::Approx(0.6280F).epsilon(0.002));
}

TEST_CASE("the old pastel placeholders fail the contrast step (the owner's complaint, J7)") {
  // Task 33's colours: the cake's sponge on its rose backdrop, the zodiac animal on its coral disc, the rabbit on the
  // moon, an Easter egg on the sage backdrop.
  CHECK(std::fabs(get_oklab_lightness(0xF4DDB4) - get_oklab_lightness(0xF6CAD8)) < kMinContrastStep);
  CHECK(std::fabs(get_oklab_lightness(0xF4DDB4) - get_oklab_lightness(0xF2B5A6)) < kMinContrastStep);
  CHECK(std::fabs(get_oklab_lightness(0xC8B6E6) - get_oklab_lightness(0xF6E3A6)) < kMinContrastStep);
  CHECK(std::fabs(get_oklab_lightness(0xF5BACB) - get_oklab_lightness(0xC6E2C0)) < kMinContrastStep);
}

TEST_CASE("every picture's subject and decorations stand out from its backdrop (J7)") {
  for (const ArtSpec& spec : get_every_spec()) {
    const Scene scene = make_scene(spec);
    CAPTURE(get_art_key(spec));
    REQUIRE_FALSE(get_colors(scene, Layer::backdrop).empty());
    REQUIRE_FALSE(get_colors(scene, Layer::subject).empty());
    CHECK(get_smallest_step(scene, Layer::subject) >= kMinContrastStep);
    CHECK(get_smallest_step(scene, Layer::decoration) >= kMinContrastStep);
  }
}


TEST_CASE("every subject, detail and decoration stays on the round backdrop (J7: the subject against its backdrop)") {
  for (const ArtSpec& spec : get_every_spec()) {
    const Scene scene = make_scene(spec);
    CAPTURE(get_art_key(spec));
    for (size_t i = 0; i < scene.shapes.size(); ++i) {
      const Shape& shape = scene.shapes[i];
      if (shape.layer == Layer::backdrop) continue;
      int32_t outside = 0;
      for (const auto& [x, y] : get_samples(shape)) outside += is_on_backdrop(x, y) ? 0 : 1;
      CAPTURE(i);
      CHECK(outside == 0);
    }
  }
}

TEST_CASE("the backdrop comes first, subjects are opaque, every shape stays inside the picture") {
  for (const ArtSpec& spec : get_every_spec()) {
    const Scene scene = make_scene(spec);
    CAPTURE(get_art_key(spec));
    REQUIRE_FALSE(scene.shapes.empty());
    CHECK(scene.shapes.front().layer == Layer::backdrop);
    for (const Shape& shape : scene.shapes) {
      if (shape.layer == Layer::subject) CHECK(shape.opa == 255);
      switch (shape.kind) {
        case ShapeKind::box:
          CHECK(shape.p[0] >= 0);
          CHECK(shape.p[1] >= 0);
          CHECK(shape.p[2] > 0);
          CHECK(shape.p[3] > 0);
          CHECK(shape.p[0] + shape.p[2] <= 1000);
          CHECK(shape.p[1] + shape.p[3] <= 1000);
          break;
        case ShapeKind::triangle:
          for (const int16_t value : shape.p) CHECK((value >= 0 && value <= 1000));
          break;
        case ShapeKind::stroke:
          for (int32_t i = 0; i < 4; ++i) CHECK((shape.p[i] >= 0 && shape.p[i] <= 1000));
          CHECK(shape.width > 0);
          break;
        case ShapeKind::glyph:
          CHECK(shape.p[0] >= 0);
          CHECK(shape.p[1] >= 0);
          CHECK(shape.p[2] > 0);
          CHECK(shape.p[2] == shape.p[3]);  // an em square
          CHECK(shape.p[0] + shape.p[2] <= 1000);
          CHECK(shape.p[1] + shape.p[3] <= 1000);
          break;
        case ShapeKind::arc:
          CHECK(shape.p[0] - shape.p[2] >= 0);
          CHECK(shape.p[0] + shape.p[2] <= 1000);
          CHECK(shape.p[1] - shape.p[2] >= 0);
          CHECK(shape.p[1] + shape.p[2] <= 1000);
          CHECK(shape.width > 0);
          break;
      }
    }
  }
}

TEST_CASE("each picture is its own: no two motifs, zodiac animals or combined pictures draw the same shapes") {
  std::set<std::string> drawings;
  std::set<std::string> keys;
  for (const ArtSpec& spec : get_every_spec()) {
    const Scene scene = make_scene(spec);
    std::string drawing;
    for (const Shape& shape : scene.shapes) {
      for (const int16_t value : shape.p) drawing += std::to_string(value) + ",";
      drawing += std::to_string(shape.color) + ";";
    }
    CAPTURE(get_art_key(spec));
    CHECK(drawings.insert(drawing).second);
    CHECK(keys.insert(get_art_key(spec)).second);
  }
}

TEST_CASE("the combined picture: the cake leads, the day's motif smaller beside it (BD7)") {
  const Scene lucia = make_scene({ArtMotif::lucia_crown, 0, false});
  const Scene combined = make_scene({ArtMotif::lucia_crown, 0, true});
  const Scene cake = make_scene({ArtMotif::cake, 0, false});
  // The cake's shapes and the crown's are both in it, with the day's backdrop and decorations and the cake's sparkles.
  CHECK(combined.shapes.size() > lucia.shapes.size());
  CHECK(combined.shapes.front().color == lucia.shapes.front().color);  // the day's backdrop
  const auto count = [](const Scene& scene, Layer layer) {
    return std::count_if(scene.shapes.begin(), scene.shapes.end(), [layer](const Shape& s) { return s.layer == layer; });
  };
  CHECK(count(combined, Layer::decoration) >= count(lucia, Layer::decoration) + count(cake, Layer::decoration));
  CHECK(get_art_key({ArtMotif::lucia_crown, 0, true}) == "lucia_crown+cake");
  CHECK(get_art_key({ArtMotif::zodiac, 6, false}) == "zodiac-6");
  CHECK(get_art_key({ArtMotif::cake, 0, false}) == "cake");
}

TEST_CASE("the combined picture: the cake (or 福) drawn last, whole, and larger than the day's subject (BD7, the birthday leads)") {
  const auto get_lead_shapes = [](ArtMotif motif) {
    std::vector<Shape> shapes;
    for (const Shape& shape : make_scene({motif, 0, false}).shapes) {
      if (shape.layer == Layer::subject || shape.layer == Layer::detail) shapes.push_back(shape);
    }
    return shapes;
  };
  // The width of the boxes (and with_triangles the triangles: the 福 diamond is two) from begin to end.
  const auto get_width = [](auto begin, auto end, bool with_triangles = false) {
    int32_t left = 1000, right = 0;
    for (auto it = begin; it != end; ++it) {
      if (it->kind != ShapeKind::box && !(with_triangles && it->kind == ShapeKind::triangle)) continue;
      if (it->kind == ShapeKind::triangle) {
        left = std::min<int32_t>(left, std::min({it->p[0], it->p[2], it->p[4]}));
        right = std::max<int32_t>(right, std::max({it->p[0], it->p[2], it->p[4]}));
        continue;
      }
      left = std::min<int32_t>(left, it->p[0]);
      right = std::max<int32_t>(right, it->p[0] + it->p[2]);
    }
    return right - left;
  };
  for (const ArtSpec& spec : get_every_spec()) {
    if (!spec.has_birthday) continue;
    CAPTURE(get_art_key(spec));
    const std::vector<Shape> cake_shapes = get_lead_shapes(spec.is_lunar_birthday ? ArtMotif::fu : ArtMotif::cake);
    const Scene combined = make_scene(spec);
    REQUIRE(combined.shapes.size() > cake_shapes.size());
    const auto cake_begin = combined.shapes.end() - static_cast<std::ptrdiff_t>(cake_shapes.size());
    for (size_t i = 0; i < cake_shapes.size(); ++i) CHECK(cake_begin[static_cast<std::ptrdiff_t>(i)].color == cake_shapes[i].color);
    const auto day_begin = std::find_if(combined.shapes.begin(), cake_begin, [](const Shape& shape) {
      return shape.layer == Layer::subject;
    });
    CHECK(get_width(cake_begin, combined.shapes.end(), true) > get_width(day_begin, cake_begin));
  }
}

TEST_CASE("Lunar New Year's decorations depend on the year's animal (owner 2026-12-09)") {
  const auto get_decoration_colors = [](int32_t zodiac) {
    std::vector<uint32_t> colors;
    for (const Shape& shape : make_scene({ArtMotif::zodiac, zodiac, false}).shapes) {
      if (shape.layer == Layer::decoration) colors.push_back(shape.color);
    }
    return colors;
  };
  CHECK(get_decoration_colors(0) != get_decoration_colors(1));  // rat, ox
  CHECK(get_decoration_colors(1) != get_decoration_colors(2));  // ox, tiger
  CHECK(get_decoration_colors(0) != get_decoration_colors(2));
}

// BD6 (owner 2026-12-09): the lunar birthday's picture, 福 upright in gold on a red diamond, the birthday's sparkles.
TEST_CASE("the 福 picture: one character, gold on the red diamond, the birthday's sparkles") {
  const Scene fu = make_scene({ArtMotif::fu, 0, false});
  std::vector<Shape> glyphs;
  std::vector<uint32_t> diamond;  // the red paper: a detail on the gold rim (the subject, J7's step on any backdrop)
  for (const Shape& shape : fu.shapes) {
    if (shape.kind == ShapeKind::glyph) glyphs.push_back(shape);
    if (shape.kind == ShapeKind::triangle && shape.layer == Layer::detail) {
      diamond.push_back(shape.color);
      diamond.push_back(shape.top_color);
    }
  }
  REQUIRE(glyphs.size() == 1);
  CHECK(glyphs[0].layer == Layer::detail);  // on the diamond, not on the backdrop
  // Centred on the picture: the diamond is the picture's middle.
  CHECK(glyphs[0].p[0] + glyphs[0].p[2] / 2 == doctest::Approx(500).epsilon(0.02));
  REQUIRE_FALSE(diamond.empty());
  for (const uint32_t red : diamond) {
    CHECK(std::fabs(get_oklab_lightness(glyphs[0].color) - get_oklab_lightness(red)) >= kMinContrastStep);
  }
  // The birthday's sparkles, as around the cake.
  const auto decorations = [](const Scene& scene) {
    std::vector<std::array<int16_t, 6>> points;
    for (const Shape& shape : scene.shapes) {
      if (shape.layer == Layer::decoration) points.push_back(shape.p);
    }
    return points;
  };
  CHECK(decorations(fu) == decorations(make_scene({ArtMotif::cake, 0, false})));
  CHECK(get_art_key({ArtMotif::fu, 0, false}) == "fu");
  CHECK(get_art_key({ArtMotif::lucia_crown, 0, true, true}) == "lucia_crown+fu");
}
