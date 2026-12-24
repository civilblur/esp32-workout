#pragma once
// GLOSSARY "Rest timer": counted from the last set's record time, so it survives a restart.
#include <cstdint>

namespace session {

inline constexpr int32_t kRestStepS = 60;  // what +1 MIN adds

struct RestView {
  bool is_shown = false;
  bool is_over = false;
  int32_t seconds = 0;   // left; when over, past the end
  int32_t permille = 0;  // elapsed; 1000 when over
};

// Shown from the set until the readout would pass 9:59 over.
RestView get_rest(int64_t last_set_ms, int32_t rest_s, int32_t extra_s, int64_t now_ms);

}  // namespace session
