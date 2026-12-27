#pragma once
// The owner's handles and weight plates (GLOSSARY "Handle", "Weight plate").
#include <cstdint>
#include <string>
#include <vector>

#include "journal/model/record.h"

namespace session {

// What a weight plate can be (decode_weight_plate): a weight past it reads as 0 (left out), a count is held to the most,
// so no table the dumbbell view builds grows with a wrong number.
inline constexpr int32_t kMaxPlateWeightG = 100'000;
inline constexpr int32_t kMaxPlateCount = 1'000;
inline constexpr int32_t kMaxHandleWeightG = 100'000;  // a handle past it reads as weight and count 0 (decode_handle)
inline constexpr int32_t kMaxHandleCount = 100;

struct WeightPlate {
  journal::RecordId id;
  int32_t weight_g = 0;
  int32_t count = 0;
  bool is_hidden = false;
  std::string other_keys = "{}";

  bool operator==(const WeightPlate&) const = default;
};

struct Handle {
  journal::RecordId id;
  std::string name;
  int32_t weight_g = 0;
  int32_t count = 0;
  bool is_default = false;
  bool is_hidden = false;
  std::string other_keys = "{}";

  bool operator==(const Handle&) const = default;
};

std::vector<WeightPlate> make_seed_plates();  // protocol/seed.json's
std::vector<Handle> make_seed_handles();

}  // namespace session
