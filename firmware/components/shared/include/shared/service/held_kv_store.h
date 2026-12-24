#pragma once
// The test builds' write hold (docs/DEVELOPMENT.md, "Simulating the day on the board"): while a `clock-jump` or a
// `soak` runs, no store write or erase reaches NVS, so a jumped day's seen dates, the clock's last date, a soak's
// thousand refreshes or a tap that saves a setting leave the board's settings, commutes (a version 1-5 one included)
// and seen keys exactly as they were. A held write answers unsupported, the app's read-only answer: the app goes on
// with the change in RAM for this run, as in a safe start. A restart clears the hold. The firmware wraps every NVS
// store in a HeldKvStore (main/app_main.cpp); without a hold it passes everything on. Pure.
#include <cstdint>
#include <functional>
#include <string>
#include <string_view>

#include "shared/port/kv_store.h"

namespace shared {

enum class HoldReason : uint32_t { clock_jump = 1u << 0, soak = 1u << 1 };

class WriteHold {
 public:
  void set(HoldReason reason, bool is_on);
  bool is_on() const { return reasons_ != 0; }
  bool is_on(HoldReason reason) const { return (reasons_ & static_cast<uint32_t>(reason)) != 0; }
  // One line for each write held, e.g. "test hold: commute/seen_c0 not written": the key, never the value
  // (network/wifi holds the passwords). Empty: none.
  std::function<void(std::string_view)> log;

 private:
  friend class HeldKvStore;
  void note(std::string_view name_space, std::string_view key, std::string_view what) const;

  uint32_t reasons_ = 0;
};

class HeldKvStore final : public KvStore {
 public:
  HeldKvStore(KvStore& inner, WriteHold& hold, std::string_view name_space)
      : inner_(inner), hold_(hold), name_space_(name_space) {}

  Result<std::string> read_string(std::string_view key) const override { return inner_.read_string(key); }
  Result<void> write_string(std::string_view key, std::string_view value) override;
  Result<void> erase_key(std::string_view key) override;
  Result<void> erase_all_keys() override;
  bool is_empty() const override { return inner_.is_empty(); }

 private:
  KvStore& inner_;
  WriteHold& hold_;
  std::string name_space_;
};

}  // namespace shared
