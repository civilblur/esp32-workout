#pragma once
// The owner's handles and weight plates (GLOSSARY "Handle", "Weight plate").
#include <cstdint>
#include <string>
#include <vector>

#include "journal/model/record.h"

namespace session {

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
