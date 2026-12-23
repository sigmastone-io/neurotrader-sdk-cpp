// SPDX-FileCopyrightText: 2026 Sigmastone OÜ
// SPDX-License-Identifier: MPL-2.0

// The operations on the rules of an instrument, against the cases every SDK is held to.
//
// `tests/frames/rules.json` is a copy of the Rust SDK's `frames/rules.json`. A script there
// writes it from the definitions of the operations and uses nothing of an SDK. The Rust and
// Python packages read the same file, so the three give one answer. An answer is compared as
// text, so the places of an amount are part of it.

#include <fstream>
#include <optional>
#include <string>

#include <doctest/doctest.h>

#include "neurotrader.hpp"
#include "neurotrader/json.hpp"

#include "shared.hpp"

namespace {

using nlohmann::json;
namespace nt = neurotrader;

nt::Decimal amount(const json &test, const char *name) {
  return nt::Decimal(test.at(name).get<std::string>().c_str());
}

nt::Rounding rounding(const json &test) {
  const auto word = test.at("rounding").get<std::string>();
  if (word == "down") {
    return nt::Rounding::down;
  }
  if (word == "up") {
    return nt::Rounding::up;
  }
  REQUIRE(word == "nearest");
  return nt::Rounding::nearest;
}

const char *word_of(nt::RulesError::Reason reason) {
  switch (reason) {
  case nt::RulesError::Reason::no_tick:
    return "no_tick";
  case nt::RulesError::Reason::no_step:
    return "no_step";
  case nt::RulesError::Reason::not_a_number:
    return "not_a_number";
  case nt::RulesError::Reason::price_not_positive:
    return "price_not_positive";
  case nt::RulesError::Reason::overflow:
    return "overflow";
  }
  return "unknown";
}

json order(const std::optional<nt::Decimal> &quantity) {
  return quantity ? json(nt::to_string(*quantity)) : json(nullptr);
}

json answer(const nt::InstrumentRules &rules, const json &test) {
  const auto operation = test.at("operation").get<std::string>();
  if (operation == "floor_quantity") {
    return nt::to_string(rules.floor_quantity(amount(test, "quantity")));
  }
  if (operation == "price") {
    if (test.contains("value_f64")) {
      return nt::to_string(rules.price(test.at("value_f64").get<double>(), rounding(test)));
    }
    return nt::to_string(rules.price(amount(test, "value"), rounding(test)));
  }
  if (operation == "is_on_tick") {
    return rules.is_on_tick(amount(test, "price"));
  }
  if (operation == "notional") {
    return nt::to_string(rules.notional(amount(test, "quantity"), amount(test, "price")));
  }
  if (operation == "sellable") {
    return order(rules.sellable(amount(test, "balance"), amount(test, "price")));
  }
  REQUIRE(operation == "affordable");
  return order(rules.affordable(amount(test, "cash"), amount(test, "price")));
}

} // namespace

TEST_CASE("every case of the reference has the answer the definition gives") {
  const std::string path = std::string(NEUROTRADER_SDK_FRAMES_DIR) + "/rules.json";
  std::ifstream file(path);
  REQUIRE_MESSAGE(file.is_open(), "cannot open " << path);
  const json document = json::parse(file);
  const json &tests = document.at("cases");
  REQUIRE(tests.size() > 100);

  // The reader of `setup` takes rules by ticker id, so each instrument is read under one.
  const char *ticker = "10000000-0000-4000-8000-000000000001";
  for (const json &test : tests) {
    const auto name = test.at("instrument").get<std::string>();
    const auto read =
        nt::detail::rules_from_json(json{{ticker, document.at("instruments").at(name)}});
    const nt::InstrumentRules rules = read.empty() ? nt::InstrumentRules{} : read.begin()->second;
    json found;
    try {
      found = json{{"result", answer(rules, test)}};
    } catch (const nt::RulesError &refused) {
      found = json{{"error", word_of(refused.reason())}};
    }
    const json expected = test.contains("error") ? json{{"error", test.at("error")}}
                                                 : json{{"result", test.at("result")}};
    CHECK_MESSAGE(found == expected, test.dump() << " gave " << found.dump());
  }
}
