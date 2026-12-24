#include "journal/model/mount_rule.h"

#include <doctest/doctest.h>

TEST_CASE("journal.mount_rule") {
  using journal::MountAction;
  CHECK(journal::decide_mount(true, false) == MountAction::use);
  CHECK(journal::decide_mount(true, true) == MountAction::use);
  CHECK(journal::decide_mount(false, true) == MountAction::format_blank);
  CHECK(journal::decide_mount(false, false) == MountAction::leave_untouched);
}
