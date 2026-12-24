#include "network/service/network_store.h"

#include <doctest/doctest.h>

#include "fakes/memory_kv_store.h"

TEST_CASE("an empty store has no saved networks and writes nothing") {
  MemoryKvStore kv;
  network::NetworkStore store{kv};
  CHECK(store.read_networks().value().empty());
  CHECK(kv.get_write_count() == 0);
}

TEST_CASE("networks are stored under the key wifi and written only when changed") {
  MemoryKvStore kv;
  network::NetworkStore store{kv};
  REQUIRE(store.write_networks({{"Hemma", "demo1234"}}).has_value());
  CHECK(kv.read_string("wifi").value() == R"({"v":1,"networks":[{"ssid":"Hemma","password":"demo1234"}]})");
  REQUIRE(store.write_networks({{"Hemma", "demo1234"}}).has_value());
  CHECK(kv.get_write_count() == 1);
  CHECK(store.read_networks().value() == network::SavedNetworks{{"Hemma", "demo1234"}});
}

TEST_CASE("a write the read would drop is refused") {
  MemoryKvStore kv;
  network::NetworkStore store{kv};
  CHECK(store.write_networks({{"", ""}}).error() == shared::Error::input_invalid);
  CHECK(store.write_networks({{"A", std::string(65, 'x')}}).error() == shared::Error::input_invalid);
  CHECK(kv.get_write_count() == 0);
}

TEST_CASE("a newer format makes the store read-only and is never written over") {
  MemoryKvStore kv;
  (void)kv.write_string("wifi", R"({"v":2,"networks":[{"ssid":"Hemma","password":"x"}]})");
  network::NetworkStore store{kv};
  CHECK(store.read_networks().error() == shared::Error::newer_format);
  CHECK(store.is_read_only());
  CHECK(store.write_networks({{"A", ""}}).error() == shared::Error::unsupported);
  CHECK(kv.read_string("wifi").value() == R"({"v":2,"networks":[{"ssid":"Hemma","password":"x"}]})");
}

TEST_CASE("a newer value found at write time turns the store read-only without writing") {
  MemoryKvStore kv;
  network::NetworkStore store{kv};
  (void)kv.write_string("wifi", R"({"v":3,"networks":[]})");
  CHECK(store.write_networks({{"A", ""}}).error() == shared::Error::newer_format);
  CHECK(store.is_read_only());
}

TEST_CASE("a damaged value is protocol_invalid") {
  MemoryKvStore kv;
  (void)kv.write_string("wifi", "not json");
  network::NetworkStore store{kv};
  CHECK(store.read_networks().error() == shared::Error::protocol_invalid);
  CHECK_FALSE(store.is_read_only());
}
