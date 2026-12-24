#pragma once

// Where C++ allocates (cxx_memory.cpp): every new and delete of the firmware (std::string, std::vector, std::function,
// the app's models) goes to PSRAM, and to internal RAM only when PSRAM has no room. With the C library's malloc every
// block under CONFIG_SPIRAM_MALLOC_ALWAYSINTERNAL (4096 B), so nearly all of the app's data, would land in internal
// RAM, which Wi-Fi, TLS, task stacks and the panel's DMA buffers need. Measured 2026-12-13 (owner's two commutes, two
// favourites, three TLS connections): with malloc's rule 67 KB of the app's 81 KB of C++ blocks sat in internal RAM 30 s
// after the start and the internal lowest was 32 KB; in PSRAM first the lowest over 2 min was 120 KB, the main loop's
// time the same (busy 807 ms in the first 30 s, longest job 167 ms; before 806 and 164). C code (Wi-Fi, lwIP, mbedTLS, the drivers) keeps
// malloc's rule; LVGL has its own (lvgl_memory.cpp), cJSON too (app_main.cpp, start_json_memory).

#include <cstdint>

namespace board {

// The C++ blocks alive now, by heap (block sizes as the heap counts them).
struct CxxHeapUse {
  uint32_t psram_bytes = 0;
  uint32_t internal_bytes = 0;  // only when PSRAM had no room
};

CxxHeapUse get_cxx_heap_use();

}  // namespace board
