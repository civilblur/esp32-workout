#include "shared/service/read_only_kv_store.h"

#include <doctest/doctest.h>

#include "fakes/memory_kv_store.h"

using shared::Error;

TEST_CASE("read_only_kv_store: reads pass, every write and erase is unsupported, the inner store is unchanged") {
  MemoryKvStore inner;
  REQUIRE(inner.write_string("key", "value"));
  shared::ReadOnlyKvStore store{inner};

  CHECK(store.read_string("key").value() == "value");
  CHECK(store.read_string("other").error() == Error::not_found);
  CHECK_FALSE(store.is_empty());

  CHECK(store.write_string("key", "new").error() == Error::unsupported);
  CHECK(store.write_string("other", "new").error() == Error::unsupported);
  CHECK(store.erase_key("key").error() == Error::unsupported);
  CHECK(store.erase_all_keys().error() == Error::unsupported);

  CHECK(inner.read_string("key").value() == "value");
  CHECK(inner.read_string("other").error() == Error::not_found);
}
