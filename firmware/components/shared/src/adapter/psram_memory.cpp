// Copied from esp32-music-display components/shared/src/adapter/psram_memory.cpp at a4cb6b61; changed: nothing
#include "shared/adapter/psram_memory.h"

#include "esp_heap_caps.h"
#include "esp_memory_utils.h"

namespace shared {
namespace {

class PsramMemoryResource final : public std::pmr::memory_resource {
 private:
  void* do_allocate(size_t bytes, size_t alignment) override {
    void* block = heap_caps_aligned_alloc(alignment, bytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    return block != nullptr ? block : std::pmr::new_delete_resource()->allocate(bytes, alignment);
  }
  void do_deallocate(void* block, size_t bytes, size_t alignment) override {
    if (esp_ptr_external_ram(block)) {
      heap_caps_free(block);
    } else {
      std::pmr::new_delete_resource()->deallocate(block, bytes, alignment);
    }
  }
  bool do_is_equal(const std::pmr::memory_resource& other) const noexcept override { return this == &other; }
};

}  // namespace

std::pmr::memory_resource* get_psram_memory() {
  static PsramMemoryResource memory;
  return &memory;
}

}  // namespace shared
