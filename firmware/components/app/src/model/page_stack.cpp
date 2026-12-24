#include "app/model/page_stack.h"

#include <algorithm>

namespace app {

int32_t PageStack::open(std::string_view key, std::function<void()> reopen) {
  if (key.empty()) {  // a setup step: never restored, one level whatever its step
    if (pages_.empty() || !pages_.back().key.empty()) pages_.push_back({});
    pages_.back().scroll_y = 0;
    return 0;
  }
  const auto found = std::ranges::find_if(pages_, [&](const Entry& entry) { return entry.key == key; });
  if (found != pages_.end()) {  // back to it, or built again in place
    pages_.erase(found + 1, pages_.end());
    if (reopen) pages_.back().reopen = std::move(reopen);
    return pages_.back().scroll_y;
  }
  pages_.push_back({std::string(key), 0, std::move(reopen)});
  return 0;
}

const std::function<void()>* PageStack::get_reopen() {
  while (!pages_.empty() && !pages_.back().reopen) pages_.pop_back();
  return pages_.empty() ? nullptr : &pages_.back().reopen;
}

void PageStack::note_scroll(int32_t scroll_y) {
  if (!pages_.empty()) pages_.back().scroll_y = scroll_y;
}

}  // namespace app
