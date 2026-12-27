// Copied from esp32-music-display components/shared/src/adapter/heap_room.cpp at a4cb6b61; changed: has_free_block only
#include "shared/adapter/heap_room.h"

#include <cstdlib>

namespace shared {

bool has_free_block(std::size_t bytes) {
  void* probe = std::malloc(bytes);
  if (probe == nullptr) return false;
  std::free(probe);
  return true;
}

}  // namespace shared
