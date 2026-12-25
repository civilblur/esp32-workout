// Copied from esp32-music-display components/home_assistant/src/model/frame_assembler.cpp at a4cb6b61; changed: nothing
#include "home_assistant/model/frame_assembler.h"

#include <utility>

namespace home_assistant {

std::optional<std::pmr::string> FrameAssembler::apply_chunk(std::string_view chunk, size_t offset, size_t total_len) {
  if (offset == 0) {
    text_.clear();
    total_len_ = 0;
    if (total_len > kWsMessageMaxBytes) return std::nullopt;  // its later chunks continue no message: dropped too
    text_.reserve(total_len);
    total_len_ = total_len;
  } else if (offset != text_.size() || total_len != total_len_) {
    text_.clear();
    total_len_ = 0;
    return std::nullopt;
  }
  text_.append(chunk);
  if (text_.size() < total_len_) {
    return std::nullopt;
  }
  std::pmr::string complete = std::move(text_);
  text_.clear();
  total_len_ = 0;
  if (complete.size() != total_len) {
    return std::nullopt;
  }
  return complete;
}

}  // namespace home_assistant
