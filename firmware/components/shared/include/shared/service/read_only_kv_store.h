#pragma once
// A safe start's store (app/model/start_plan.h, is_stores_read_only): reads pass to the wrapped store, every write and
// erase answers unsupported and reaches nothing. Pure.
#include <string>
#include <string_view>

#include "shared/port/kv_store.h"

namespace shared {

class ReadOnlyKvStore final : public KvStore {
 public:
  explicit ReadOnlyKvStore(KvStore& inner) : inner_(inner) {}

  Result<std::string> read_string(std::string_view key) const override { return inner_.read_string(key); }
  Result<void> write_string(std::string_view key, std::string_view value) override;
  Result<void> erase_key(std::string_view key) override;
  Result<void> erase_all_keys() override;
  bool is_empty() const override { return inner_.is_empty(); }

 private:
  KvStore& inner_;
};

}  // namespace shared
