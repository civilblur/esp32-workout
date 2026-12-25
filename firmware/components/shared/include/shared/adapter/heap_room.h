// Copied from esp32-music-display components/shared/include/shared/adapter/heap_room.h at a4cb6b61; changed: has_free_block only
#pragma once

// Whether the heap has a block of `bytes` right now, asked by allocating one (malloc's own path) and freeing it at
// once: O(1) in ESP-IDF's TLSF heap. Not heap_caps_get_largest_free_block: that walks every block with interrupts
// off, which holds the panel's bounce-buffer refill off (a lost frame). For the room checks before a big buffer (no
// exceptions: a failed allocation in a container aborts). Any task.

#include <cstddef>

namespace shared {

bool has_free_block(std::size_t bytes);

}  // namespace shared
