#pragma once
// A KvStore kept in memory: the app scenarios' NVS namespaces, filled by the scenario before the app starts. The same
// class as the device demo build's `network` store (components/demo).
#include "demo/memory_kv_store.h"

namespace sim {

using SimMemoryKvStore = demo::MemoryKvStore;

}  // namespace sim
