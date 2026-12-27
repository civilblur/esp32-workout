// Copied from esp32-music-display components/home_assistant/include/home_assistant/model/frame_assembler.h at a4cb6b61; changed: moved to shared (EspWsClient, which HaService and the changes channel use, joins with it)
#pragma once

#include <cstddef>
#include <memory_resource>
#include <optional>
#include <string>
#include <string_view>

namespace shared {

// The longest WebSocket message kept. The device watches a few entities, so real messages are a few KB; a longer one
// is dropped rather than reserving whatever length the server announces (no exceptions: a failed allocation aborts).
inline constexpr size_t kWsMessageMaxBytes = 256 * 1024;

// Reassembles one WebSocket text message that esp_websocket_client delivers in chunks (`offset` into a message of
// `total_len` bytes). A chunk that does not continue the current message drops it; a message longer than
// kWsMessageMaxBytes is dropped with all its chunks. The text is kept in `memory` (on the device PSRAM: a message
// waiting for the main loop would otherwise sit in the chip's RAM, several of them at a track change).
class FrameAssembler {
 public:
  FrameAssembler(std::pmr::memory_resource* memory = std::pmr::get_default_resource()) : text_(memory) {}

  // The full text once complete, in the same memory.
  std::optional<std::pmr::string> apply_chunk(std::string_view chunk, size_t offset, size_t total_len);

 private:
  std::pmr::string text_;
  size_t total_len_ = 0;
};

}  // namespace shared
