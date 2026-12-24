#include <doctest/doctest.h>

#include <functional>
#include <string>

#include "app/model/page_stack.h"

// The settings pages' scroll memory (owner bug report 2026-12-14: as iOS, a page comes back where it was scrolled).

TEST_CASE("page stack: back to a page, at every depth, shows its scroll; a fresh page starts at the top") {
  app::PageStack stack;
  CHECK(stack.open("main") == 0);
  stack.note_scroll(240);
  CHECK(stack.open("commutes") == 0);  // fresh: the top
  stack.note_scroll(90);
  CHECK(stack.open("commute_detail") == 0);
  stack.note_scroll(30);
  CHECK(stack.get_depth() == 3);
  CHECK(stack.open("commutes") == 90);  // back one level
  CHECK(stack.get_depth() == 2);
  CHECK(stack.open("commute_detail") == 0);  // opened again: fresh, the old one was dropped
  CHECK(stack.open("main") == 240);          // back two levels at once
  CHECK(stack.get_depth() == 1);
}

TEST_CASE("page stack: a page built again in place keeps its scroll") {
  app::PageStack stack;
  stack.open("main");
  stack.open("display");
  stack.note_scroll(120);
  CHECK(stack.open("display") == 120);  // a toggle rebuilt it
  CHECK(stack.get_depth() == 2);
}

TEST_CASE("page stack: setup steps keep no scroll and stay one level; the page under them comes back") {
  app::PageStack stack;
  stack.open("main");
  stack.open("commutes");
  stack.note_scroll(60);
  CHECK(stack.open("") == 0);
  stack.note_scroll(500);
  CHECK(stack.open("") == 0);  // the next step: no memory
  CHECK(stack.get_depth() == 3);
  CHECK(stack.open("commutes") == 60);
}

TEST_CASE("page stack: back on the tab, the page it was left on is built again, at its scroll") {
  app::PageStack stack;
  std::string opened;
  stack.open("main", [&] { opened = "main"; });
  stack.note_scroll(240);
  stack.open("display", [&] { opened = "display"; });
  stack.note_scroll(68);
  stack.open("auto_dim", [&] { opened = "auto_dim"; });
  stack.open("auto_dim", {});  // built again in place without one: its own reopen stays
  const std::function<void()>* reopen = stack.get_reopen();
  REQUIRE(reopen != nullptr);
  (*reopen)();
  CHECK(opened == "auto_dim");
  CHECK(stack.open("auto_dim") == 0);  // the reopened page: its scroll (never scrolled)
  CHECK(stack.open("display") == 68);  // back from there: each level as before
  CHECK(stack.open("main") == 240);
}

TEST_CASE("page stack: a setup step (or a page that can't be built again) gives way to the level under it") {
  app::PageStack stack;
  std::string opened;
  stack.open("main", [&] { opened = "main"; });
  stack.open("commutes", [&] { opened = "commutes"; });
  stack.note_scroll(60);
  stack.open("");  // a setup step, dropped with its session
  stack.open("wifi_network", {});
  const std::function<void()>* reopen = stack.get_reopen();
  REQUIRE(reopen != nullptr);
  (*reopen)();
  CHECK(opened == "commutes");
  CHECK(stack.get_depth() == 2);
  CHECK(stack.open("commutes") == 60);
}

TEST_CASE("page stack: nothing to build again: the main list") {
  app::PageStack stack;
  CHECK(stack.get_reopen() == nullptr);
  stack.open("");
  CHECK(stack.get_reopen() == nullptr);
  CHECK(stack.get_depth() == 0);
}

TEST_CASE("page stack: cleared (the tab left), the main list starts at the top") {
  app::PageStack stack;
  stack.open("main");
  stack.note_scroll(240);
  stack.clear();
  CHECK(stack.open("main") == 0);
}

TEST_CASE("clamp_scroll: a page that got shorter shows its end; a page that doesn't scroll its top") {
  CHECK(app::clamp_scroll(240, 400) == 240);
  CHECK(app::clamp_scroll(240, 100) == 100);
  CHECK(app::clamp_scroll(240, 0) == 0);
  CHECK(app::clamp_scroll(-5, 100) == 0);
}
