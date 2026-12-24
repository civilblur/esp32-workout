// LVGL's memory (CONFIG_LV_USE_CUSTOM_MALLOC), copied from esp32-music-display's board component without its
// counters: every LVGL allocation (objects, styles, label texts) goes to PSRAM, and to internal RAM only when PSRAM has
// no room. With the C library's malloc every block under CONFIG_SPIRAM_MALLOC_ALWAYSINTERNAL, so nearly all of LVGL,
// would land in internal RAM, which task stacks and the panel's DMA buffers need.
// These are LVGL 9.2's memory core functions, as in its src/stdlib/clib/lv_mem_core_clib.c. The board component is a
// WHOLE_ARCHIVE (CMakeLists.txt): LVGL's library comes after it on the link line, so the linker would not pull these in
// otherwise. The simulator keeps LVGL's own heap (sim/lv_conf.h).
#include <cstddef>

#include "esp_heap_caps.h"
#include "lvgl.h"

namespace {

constexpr uint32_t kPsramCaps = MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT;
constexpr uint32_t kInternalCaps = MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT;

}  // namespace

extern "C" {

void lv_mem_init(void) {}

void lv_mem_deinit(void) {}

lv_mem_pool_t lv_mem_add_pool(void*, size_t) { return nullptr; }  // no pools: the system heap

void lv_mem_remove_pool(lv_mem_pool_t) {}

void* lv_malloc_core(size_t size) { return heap_caps_malloc_prefer(size, 2, kPsramCaps, kInternalCaps); }

// Moves the block to PSRAM when it was in internal RAM and PSRAM has room. On failure the old block stays.
void* lv_realloc_core(void* block, size_t new_size) {
  void* new_block = heap_caps_realloc(block, new_size, kPsramCaps);
  if (new_block == nullptr) new_block = heap_caps_realloc(block, new_size, kInternalCaps);
  return new_block;
}

void lv_free_core(void* block) { heap_caps_free(block); }

void lv_mem_monitor_core(lv_mem_monitor_t*) {}  // not supported, as with the C library's malloc

lv_result_t lv_mem_test_core(void) { return LV_RESULT_OK; }

}  // extern "C"
