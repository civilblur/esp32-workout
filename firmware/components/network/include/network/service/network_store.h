#pragma once
// The saved networks over one KvStore port: the `network` namespace, key `wifi` (one JSON value). Written only when it
// changed. After a newer_format read, or on demand (safe start), the store is read-only: every write answers
// unsupported and touches nothing.
#include "network/model/saved_networks.h"
#include "shared/model/error.h"
#include "shared/port/kv_store.h"

namespace network {

class NetworkStore {
 public:
  explicit NetworkStore(shared::KvStore& store);

  // Empty when nothing is stored. newer_format (and the store turns read-only) for a newer version; protocol_invalid
  // for a damaged value; storage_failed when the store cannot be read.
  shared::Result<SavedNetworks> read_networks();

  // input_invalid for a list a read would drop from (see is_valid_saved_networks); too_large past the NVS limit.
  shared::Result<void> write_networks(const SavedNetworks& saved);

  void set_read_only(bool is_read_only) { is_read_only_ = is_read_only; }
  bool is_read_only() const { return is_read_only_; }

 private:
  shared::KvStore& store_;
  bool is_read_only_ = false;
};

}  // namespace network
