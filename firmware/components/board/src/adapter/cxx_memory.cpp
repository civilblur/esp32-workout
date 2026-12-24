// C++'s memory (board/cxx_memory.h): the global operator new and delete, every form, to PSRAM first, as LVGL's
// (lvgl_memory.cpp). A class with its own operator new keeps it (NVS's, ESP-IDF's nvs_memory_management.hpp). The board
// component is a WHOLE_ARCHIVE (CMakeLists.txt), so these replace libstdc++'s on the link line. No exceptions: a new
// that finds no memory in either heap aborts, as libstdc++'s does without exceptions; the nothrow forms return nullptr.
// CONFIG_WORKOUT_CXX_MALLOC_RULE (main/Kconfig.projbuild, diagnostics only): malloc's rule instead, as before, still
// counted.
#include "board/cxx_memory.h"

#include <atomic>
#include <cstddef>
#include <cstdlib>
#include <new>

#include "esp_heap_caps.h"
#include "esp_memory_utils.h"
#include "sdkconfig.h"

namespace {

constexpr uint32_t kPsramCaps = MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT;
constexpr uint32_t kInternalCaps = MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT;

std::atomic<uint32_t> psram_bytes{0};
std::atomic<uint32_t> internal_bytes{0};

void count_block(void* block) {
  const auto size = static_cast<uint32_t>(heap_caps_get_allocated_size(block));
  (esp_ptr_external_ram(block) ? psram_bytes : internal_bytes).fetch_add(size, std::memory_order_relaxed);
}

void uncount_block(void* block) {
  const auto size = static_cast<uint32_t>(heap_caps_get_allocated_size(block));
  (esp_ptr_external_ram(block) ? psram_bytes : internal_bytes).fetch_sub(size, std::memory_order_relaxed);
}

#if defined(CONFIG_WORKOUT_CXX_MALLOC_RULE)
constexpr bool kIsPsramFirst = false;
#else
constexpr bool kIsPsramFirst = true;
#endif

void* allocate(size_t size) noexcept {
  const size_t bytes = size == 0 ? 1 : size;
  void* block = kIsPsramFirst ? heap_caps_malloc_prefer(bytes, 2, kPsramCaps, kInternalCaps) : std::malloc(bytes);
  if (block != nullptr) count_block(block);
  return block;
}

void* allocate_aligned(size_t size, std::align_val_t alignment) noexcept {
  const auto align = static_cast<size_t>(alignment);
  const size_t bytes = size == 0 ? 1 : size;
  void* block = heap_caps_aligned_alloc(align, bytes, kIsPsramFirst ? kPsramCaps : kInternalCaps);
  if (block == nullptr) block = heap_caps_aligned_alloc(align, bytes, kIsPsramFirst ? kInternalCaps : kPsramCaps);
  if (block != nullptr) count_block(block);
  return block;
}

void* allocate_or_abort(void* block) {
  if (block == nullptr) std::abort();
  return block;
}

void release(void* block) noexcept {
  if (block == nullptr) return;
  uncount_block(block);
  heap_caps_free(block);  // an aligned block too (heap_caps_aligned_free is heap_caps_free)
}

}  // namespace

namespace board {

CxxHeapUse get_cxx_heap_use() {
  return {.psram_bytes = psram_bytes.load(std::memory_order_relaxed),
          .internal_bytes = internal_bytes.load(std::memory_order_relaxed)};
}

}  // namespace board

void* operator new(size_t size) { return allocate_or_abort(allocate(size)); }
void* operator new[](size_t size) { return allocate_or_abort(allocate(size)); }
void* operator new(size_t size, const std::nothrow_t&) noexcept { return allocate(size); }
void* operator new[](size_t size, const std::nothrow_t&) noexcept { return allocate(size); }
void* operator new(size_t size, std::align_val_t alignment) {
  return allocate_or_abort(allocate_aligned(size, alignment));
}
void* operator new[](size_t size, std::align_val_t alignment) {
  return allocate_or_abort(allocate_aligned(size, alignment));
}
void* operator new(size_t size, std::align_val_t alignment, const std::nothrow_t&) noexcept {
  return allocate_aligned(size, alignment);
}
void* operator new[](size_t size, std::align_val_t alignment, const std::nothrow_t&) noexcept {
  return allocate_aligned(size, alignment);
}

void operator delete(void* block) noexcept { release(block); }
void operator delete[](void* block) noexcept { release(block); }
void operator delete(void* block, size_t) noexcept { release(block); }
void operator delete[](void* block, size_t) noexcept { release(block); }
void operator delete(void* block, const std::nothrow_t&) noexcept { release(block); }
void operator delete[](void* block, const std::nothrow_t&) noexcept { release(block); }
void operator delete(void* block, std::align_val_t) noexcept { release(block); }
void operator delete[](void* block, std::align_val_t) noexcept { release(block); }
void operator delete(void* block, size_t, std::align_val_t) noexcept { release(block); }
void operator delete[](void* block, size_t, std::align_val_t) noexcept { release(block); }
void operator delete(void* block, std::align_val_t, const std::nothrow_t&) noexcept { release(block); }
void operator delete[](void* block, std::align_val_t, const std::nothrow_t&) noexcept { release(block); }
