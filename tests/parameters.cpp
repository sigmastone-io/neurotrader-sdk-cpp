// SPDX-FileCopyrightText: 2026 Sigmastone OÜ
// SPDX-License-Identifier: MPL-2.0

// Parameters: the schema the catalog shows, and what a user configured held to it.

#include <stdexcept>
#include <string>
#include <vector>

#include <doctest/doctest.h>

#include "neurotrader.hpp"

namespace nt = neurotrader;

namespace {

std::vector<nt::Param> declared() {
  return {
      nt::param("period", 20).range(2, 200).describe("Candles in the window").title("Window"),
      nt::param("width", 2.0).range(0.5, 4.0),
      nt::param("long_only", true),
      nt::param("mode", "fast").choices({"fast", "slow"}),
      nt::param<int>("lots"),
  };
}

std::string refusal(const nt::Json &given) {
  const auto list = declared();
  try {
    nt::Parameters::resolve("Bands", list, given);
  } catch (const nt::Refusal &refused) {
    return refused.what();
  }
  return {};
}

} // namespace

TEST_CASE("no parameters is no schema") { CHECK(nt::parameter_schema({}).is_null()); }

TEST_CASE("the schema says what the catalog shows of each parameter") {
  const auto list = declared();
  const auto expected = nt::Json::parse(R"({
    "type": "object",
    "additionalProperties": false,
    "required": ["lots"],
    "properties": {
      "period": {"type": "integer", "title": "Window", "description": "Candles in the window",
                 "minimum": 2, "maximum": 200, "default": 20},
      "width": {"type": "number", "minimum": 0.5, "maximum": 4.0, "default": 2.0},
      "long_only": {"type": "boolean", "default": true},
      "mode": {"type": "string", "enum": ["fast", "slow"], "default": "fast"},
      "lots": {"type": "integer"}
    }
  })");
  const auto schema = nt::parameter_schema(list);
  CHECK(schema == expected);
  CHECK(schema["properties"]["period"]["minimum"].is_number_integer());
}

TEST_CASE("a value that was left out has its default") {
  const auto list = declared();
  const auto parameters = nt::Parameters::resolve("Bands", list, {{"lots", 3}, {"width", 3}});
  CHECK(parameters.get<int>("period") == 20);
  CHECK(parameters.get<double>("width") == 3.0);
  CHECK(parameters.get<bool>("long_only"));
  CHECK(parameters.get<std::string>("mode") == "fast");
  CHECK(parameters.get<int>("lots") == 3);
}

TEST_CASE("a whole number written as a float is an integer") {
  const auto list = declared();
  const auto parameters = nt::Parameters::resolve("Bands", list, {{"lots", 3.0}});
  CHECK(parameters.get<int>("lots") == 3);
  CHECK(parameters.json()["lots"].is_number_integer());
}

TEST_CASE("what does not fit is refused in words for the user") {
  CHECK(refusal(nullptr) == "Bands needs a value for lots");
  CHECK(refusal({{"lots", 1}, {"perid", 5}}) ==
        "Bands has no parameter called perid; it has: period, width, long_only, mode, lots");
  CHECK(refusal({{"lots", 2.5}}) == "lots must be a whole number, not 2.5");
  CHECK(refusal({{"lots", "many"}}) == "lots must be a whole number, not \"many\"");
  CHECK(refusal({{"lots", 1}, {"period", 1}}) == "period must be at least 2, not 1");
  CHECK(refusal({{"lots", 1}, {"width", 4.5}}) == "width must be at most 4.0, not 4.5");
  CHECK(refusal({{"lots", 1}, {"mode", "medium"}}) ==
        "mode must be one of \"fast\", \"slow\", not \"medium\"");
  CHECK(refusal({{"lots", 1}, {"long_only", 1}}) == "long_only must be true or false, not 1");
  CHECK(refusal(nt::Json::array()) == "the parameters of Bands must be an object, not []");
}

TEST_CASE("reading a parameter wrongly is a mistake in the algorithm") {
  const auto list = declared();
  const auto parameters = nt::Parameters::resolve("Bands", list, {{"lots", 3}});
  CHECK_THROWS_AS(parameters.get<int>("lot"), std::logic_error);
  CHECK_THROWS_AS(parameters.get<int>("width"), std::logic_error);
  CHECK_THROWS_AS(parameters.get<std::string>("lots"), std::logic_error);
  CHECK(parameters.get<double>("lots") == 3.0);
}

TEST_CASE("a parameter that contradicts itself cannot be published") {
  CHECK_THROWS_AS(nt::param("mode", "fast").range(1, 2).schema(), std::invalid_argument);
  CHECK_THROWS_AS(nt::param("period", 20).range(30, 40).schema(), std::invalid_argument);
  CHECK_THROWS_AS(nt::param("period", 20).range(40, 30).schema(), std::invalid_argument);
  CHECK_THROWS_AS(nt::param("mode", "fast").choices({"slow"}).schema(), std::invalid_argument);
  CHECK_THROWS_AS(nt::param("mode", "fast").choices({1}).schema(), std::invalid_argument);
  const std::vector<nt::Param> twice = {nt::param("a", 1), nt::param("a", 2)};
  CHECK_THROWS_AS(nt::parameter_schema(twice), std::invalid_argument);
}
