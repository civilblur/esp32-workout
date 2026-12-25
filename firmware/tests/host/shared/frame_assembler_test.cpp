// Copied from esp32-music-display tests/host/home_assistant/frame_assembler_test.cpp at a4cb6b61; changed: moved to shared
#include "shared/model/frame_assembler.h"

#include <doctest/doctest.h>

TEST_CASE("frame assembler joins chunks of one message") {
  shared::FrameAssembler a;
  CHECK_FALSE(a.apply_chunk("{\"ty", 0, 15).has_value());
  CHECK(a.apply_chunk("pe\":\"pong\"}", 4, 15).value() == "{\"type\":\"pong\"}");
  CHECK(a.apply_chunk("{}", 0, 2).value() == "{}");
}

TEST_CASE("frame assembler drops a message with a missing chunk") {
  shared::FrameAssembler a;
  CHECK_FALSE(a.apply_chunk("{\"ty", 0, 15).has_value());
  CHECK_FALSE(a.apply_chunk("\"pong\"}", 8, 15).has_value());
  CHECK(a.apply_chunk("{}", 0, 2).value() == "{}");
}

TEST_CASE("frame assembler drops a message longer than kWsMessageMaxBytes") {
  shared::FrameAssembler a;
  const size_t total_len = shared::kWsMessageMaxBytes + 1;
  CHECK_FALSE(a.apply_chunk("{\"ty", 0, total_len).has_value());
  CHECK_FALSE(a.apply_chunk("pe\"", 4, total_len).has_value());
  CHECK(a.apply_chunk("{}", 0, 2).value() == "{}");
}
