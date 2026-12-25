// Copied from esp32-music-display components/shared/include/shared/adapter/psram_memory.h at a4cb6b61; changed: comment
#pragma once

// PSRAM for std::pmr containers. A buffer under 16 KB from the ordinary heap lands in the chip's RAM, the scarce one
// (CONFIG_SPIRAM_MALLOC_ALWAYSINTERNAL); a container given this resource keeps its buffer in PSRAM instead (Home
// Assistant messages waiting for the main loop; as the default std::pmr resource, its entity states and watches).
// Falls back to the ordinary heap when PSRAM has no block. Any task.

#include <memory_resource>

namespace shared {

std::pmr::memory_resource* get_psram_memory();

}  // namespace shared
