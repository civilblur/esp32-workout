#include "doctest/doctest.h"
#include "shared/model/json.h"

TEST_CASE("nesting up to 32 levels parses, deeper is protocol_invalid") {
  const auto nested = [](int levels) { return std::string(levels, '[') + std::string(levels, ']'); };
  CHECK(shared::parse_json(nested(shared::kJsonNestingLimit)).has_value());
  CHECK(shared::parse_json(nested(shared::kJsonNestingLimit + 1)).error() == shared::Error::protocol_invalid);
  CHECK(shared::parse_json(nested(1000)).error() == shared::Error::protocol_invalid);
  CHECK(shared::parse_json(R"({"a":)" + nested(40) + "}").error() == shared::Error::protocol_invalid);
}

TEST_CASE("malformed JSON is protocol_invalid") {
  CHECK(shared::parse_json("<html>").error() == shared::Error::protocol_invalid);
}

TEST_CASE("json getters return nullopt for a wrong type") {
  auto tree = shared::parse_json(R"({"a":"x","b":2,"c":true,"d":[1]})");
  REQUIRE(tree.has_value());
  CHECK(shared::get_json_string(tree->get(), "b") == std::nullopt);
  CHECK(shared::get_json_number(tree->get(), "b") == 2);
  CHECK(shared::get_json_bool(tree->get(), "c") == true);
  CHECK(shared::get_json_bool(tree->get(), "a") == std::nullopt);
  CHECK(shared::get_json_array(tree->get(), "d") != nullptr);
  CHECK(shared::get_json_array(tree->get(), "a") == nullptr);
}

TEST_CASE("trailing garbage after the JSON is protocol_invalid") {
  CHECK(shared::parse_json("{}garbage").error() == shared::Error::protocol_invalid);
  CHECK(shared::parse_json("{} \n").has_value());
}
