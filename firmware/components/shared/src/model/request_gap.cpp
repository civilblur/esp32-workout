#include "shared/model/request_gap.h"

#include <algorithm>
#include <ranges>

namespace shared {

int64_t get_request_gap_wait_ms(std::optional<int64_t> last_ended_ms, int64_t now_ms) {
  if (!last_ended_ms) return 0;
  return std::clamp<int64_t>(*last_ended_ms + kRequestGapMs - now_ms, 0, kRequestGapMs);
}

std::string_view get_request_gap_key(std::string_view origin) {
  const size_t scheme_end = origin.find("://");
  std::string_view host = scheme_end == std::string_view::npos ? origin : origin.substr(scheme_end + 3);
  const std::string_view name = host.substr(0, host.find(':'));
  if (name.empty() || name.find_first_not_of("0123456789.") == std::string_view::npos) return host;  // an address
  if (std::ranges::count(name, '.') < 2) return host;
  return host.substr(host.find('.') + 1);
}

}  // namespace shared
