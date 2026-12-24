#pragma once
// The owner's handles and weight chips (GLOSSARY "Handle", "Weight chip").
#include <cstdint>
#include <string>
#include <vector>

#include "journal/model/record.h"

namespace session {

struct WeightChip {
  journal::RecordId id;
  int32_t weight_g = 0;
  int32_t count = 0;
  bool is_hidden = false;
  std::string other_keys = "{}";

  bool operator==(const WeightChip&) const = default;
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

std::vector<WeightChip> make_seed_chips();  // protocol/seed.json's
std::vector<Handle> make_seed_handles();

}  // namespace session
