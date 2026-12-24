#include "journal/model/mount_rule.h"

namespace journal {

MountAction decide_mount(bool did_mount, bool are_first_blocks_blank) {
  if (did_mount) return MountAction::use;
  return are_first_blocks_blank ? MountAction::format_blank : MountAction::leave_untouched;
}

}  // namespace journal
