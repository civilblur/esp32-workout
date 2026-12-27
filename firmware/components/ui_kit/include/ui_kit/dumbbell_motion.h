#pragma once
// The dumbbell drawing's plate motion as pure numbers (GLOSSARY "Dumbbell view", DESIGN-LANGUAGE "Motion"): when the
// load changes, the plates both loads share from the grip outwards stay and move to their new places; the rest come off
// at the sleeve's outer end (slide outwards and fade, gone before they are dropped), then the new ones go on there
// (slide inwards and fade in). A run is kPlateRunMs, ease-out, once: plates come off in its first half and go on in its
// second. The end collar never stands over a plate drawn: it steps out ahead of the plates going on (in the first half)
// and comes back in after the plates coming off are gone (in the second). A new load while a run plays starts a new run
// from what is shown then: nothing jumps and nothing queues, and a plate on its way off that the new load wants back
// turns around. make_dumbbell_drawing (ui_kit/widgets.h) draws get_frame's plates; the host
// tests check the sums. Places are the drawing's units on its left side (the right side mirrors it); outwards is a
// smaller x. Times are a millisecond tick that may wrap.
#include <cstddef>
#include <cstdint>
#include <limits>
#include <span>
#include <vector>

namespace ui_kit {

inline constexpr uint32_t kPlateRunMs = 300;
inline constexpr uint32_t kPlatePhaseMs = 150;  // plates off (and the collar out), then on (and the collar in)
inline constexpr int32_t kPlateSlideUnits = 24;  // how far outside its place a plate comes on from, or goes off to
inline constexpr int32_t kEaseFull = 1024;
inline constexpr int32_t kPlateOpaFull = 255;

// A plate where a load puts it.
struct PlateTarget {
  int32_t weight_g = 0;
  bool is_missing = false;  // not enough owned: drawn dashed in warn
  int32_t x = 0;            // left edge, units
  int32_t w = 0;
  bool is_named = false;  // its weight is written under it

  bool operator==(const PlateTarget&) const = default;
};

// A plate in one frame. opa and label_opa: 0..kPlateOpaFull.
struct PlateFrame {
  int32_t weight_g = 0;
  bool is_missing = false;
  int32_t x = 0;
  int32_t w = 0;
  int32_t opa = kPlateOpaFull;
  int32_t label_opa = kPlateOpaFull;
};

struct DumbbellFrame {
  std::vector<PlateFrame> plates;  // the load's from the grip outwards, then the ones coming off (none unseen of those)
  int32_t end_x = 0;               // the end collar's left edge; the sleeve reaches past it
  bool is_moving = false;
};

// How many plates two sides share from the grip outwards (same weights; the look may differ).
size_t count_kept_plates(std::span<const PlateTarget> from, std::span<const PlateTarget> to);

// 0..kEaseFull for elapsed_ms of duration_ms, ease-out (cubic): fast first, slowing into place. Full at and past the end.
int32_t ease_out(uint32_t elapsed_ms, uint32_t duration_ms);

class DumbbellMotion {
 public:
  // collar_offset: from a plate's left edge to the end collar's left edge when it stands right outside it. min_end_x:
  // the collar never further out (the drawing's edge, past the sleeve's tail): plates slide less on a full sleeve.
  explicit DumbbellMotion(int32_t collar_offset, int32_t min_end_x = std::numeric_limits<int32_t>::min() / 2)
      : collar_offset_(collar_offset), min_end_x_(min_end_x) {}
  // The load at once, nothing moving (the drawing's first load).
  void show(std::span<const PlateTarget> plates, int32_t end_x);
  // A new load at now_ms. The same load as the last one changes nothing.
  void move_to(std::span<const PlateTarget> plates, int32_t end_x, uint32_t now_ms);
  DumbbellFrame get_frame(uint32_t now_ms) const;
  void get_frame(uint32_t now_ms, DumbbellFrame& frame) const;  // into frame, reusing its buffer (no allocation)
  bool is_moving(uint32_t now_ms) const;

 private:
  struct Look {
    int32_t x = 0, w = 0, opa = 0, label_opa = 0;
  };
  enum class Part { stays, goes_on, comes_off };
  struct Shown {
    PlateTarget plate;  // for one coming off: what it was
    size_t slot = 0;    // its place from the grip in the load it belongs to, or came off
    Part part = Part::stays;
    Look from, to;
    uint32_t start_ms = 0, end_ms = 0;  // within the run
  };
  static Look get_look(const Shown& shown, uint32_t elapsed_ms);
  int32_t get_base_end_x(uint32_t elapsed_ms) const;  // the collar's path, before keeping it outside the plates

  int32_t collar_offset_;
  int32_t min_end_x_;
  std::vector<PlateTarget> target_;
  int32_t target_end_x_ = 0;
  std::vector<Shown> shown_;
  int32_t from_end_x_ = 0;
  int32_t middle_end_x_ = 0;      // where the collar is at half the run, when plates go on or come off
  bool is_collar_stepping_ = false;  // out in the first half, in in the second
  uint32_t run_start_ms_ = 0;
  uint32_t run_ms_ = 0;  // 0: shown at once
};

}  // namespace ui_kit
