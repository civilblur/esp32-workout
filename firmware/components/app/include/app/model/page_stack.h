#pragma once
// The settings pages' stack, as iOS's navigation stack (owner 2026-12-14): a page comes back where it was scrolled when
// the user left it, and the tab comes back on the page it was left on. Every settings page is built again whenever it
// opens (SettingsController), so the stack keeps each open level's key, scroll and how to open it again, not its
// screen. Pure: no LVGL. RAM only: a restart starts fresh.
#include <cstdint>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

namespace app {

class PageStack {
 public:
  // A page was opened (its screen just loaded) under `key` (the function that built it). Returns the scroll to show:
  // - a page still on the stack (going back to it, at any depth, or the top page built again in place: a toggle, a
  //   choice): its saved scroll; the pages above it are dropped;
  // - any other page: 0 (a fresh open starts at the top), pushed on top.
  // An empty key (a setup step in a session) never restores: it takes the top's place when the top is one too.
  // reopen: how to build this level again (its arguments bound: which exercise, which day); empty for a setup step.
  int32_t open(std::string_view key, std::function<void()> reopen = {});
  // The top page's scroll as the user leaves it (every scroll of the page on show).
  void note_scroll(int32_t scroll_y);
  // Leaving the settings tab, or a list opened from another tab: the next page opened starts a new stack.
  void clear() { pages_.clear(); }
  // Back on the tab (owner 2026-12-14): the deepest level that can be built again (a setup step left half way is
  // dropped, as the session is); the levels above it are dropped. nullptr: none, the main list.
  const std::function<void()>* get_reopen();
  size_t get_depth() const { return pages_.size(); }

 private:
  struct Entry {
    std::string key;
    int32_t scroll_y = 0;
    std::function<void()> reopen;
  };
  std::vector<Entry> pages_;
};

// The scroll to restore once the page is laid out: the saved one, clamped to what the page can scroll now (it may have
// got shorter: a row removed). max_scroll_y: the page's scroll range (its current scroll plus what lies below).
inline int32_t clamp_scroll(int32_t saved_y, int32_t max_scroll_y) {
  if (saved_y < 0 || max_scroll_y <= 0) return 0;
  return saved_y < max_scroll_y ? saved_y : max_scroll_y;
}

}  // namespace app
