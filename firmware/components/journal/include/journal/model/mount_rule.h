#pragma once

namespace journal {

// What to do with the journal partition after the first try to mount it.
enum class MountAction { use, format_blank, leave_untouched };

// are_first_blocks_blank: blocks 0 and 1 (LittleFS's superblock pair) are all 0xFF. Only a blank partition is ever
// formatted: one that holds data and won't mount is left as it is.
MountAction decide_mount(bool did_mount, bool are_first_blocks_blank);

}  // namespace journal
