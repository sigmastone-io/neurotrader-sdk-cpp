// SPDX-FileCopyrightText: 2026 Sigmastone OÜ
// SPDX-License-Identifier: MPL-2.0

// Instrument slots: the rule, and the sentences, which are those of the other SDKs word for
// word.

#include <stdexcept>
#include <string>
#include <vector>

#include <doctest/doctest.h>

#include "neurotrader.hpp"

namespace nt = neurotrader;

namespace {

const char *const btc = "20000000-0000-4000-8000-000000000001";
const char *const eur = "20000000-0000-4000-8000-000000000002";
const char *const eth = "20000000-0000-4000-8000-000000000003";
const char *const aapl = "20000000-0000-4000-8000-000000000004";
const char *const usd = "20000000-0000-4000-8000-000000000005";

nt::Ticker ticker(const char *base, const char *quote, std::string symbol,
                  nt::AssetClass base_class = nt::AssetClass::crypto,
                  nt::AssetClass quote_class = nt::AssetClass::fiat) {
  nt::Ticker made;
  made.symbol = std::move(symbol);
  made.base = nt::Id::parse(base);
  made.quote = nt::Id::parse(quote);
  made.base_class = base_class;
  made.quote_class = quote_class;
  return made;
}

const nt::Ticker btceur = ticker(btc, eur, "BTCEUR");
const nt::Ticker etheur = ticker(eth, eur, "ETHEUR");
const nt::Ticker btceth =
    ticker(btc, eth, "BTCETH", nt::AssetClass::crypto, nt::AssetClass::crypto);
const nt::Ticker apple = ticker(aapl, usd, "AAPLUSD", nt::AssetClass::stock);

nt::NamedAsset bitcoin() { return nt::asset(btc, "BTC", "Bitcoin"); }
nt::NamedAsset euro() { return nt::asset(eur, "EUR", "Euro"); }

std::vector<nt::Slot> any() { return {nt::slot("signal", nt::Role::signal), nt::slot("traded")}; }

std::vector<std::string> symbols(const std::vector<nt::Slot> &slots,
                                 const std::vector<nt::Ticker> &tickers) {
  std::vector<std::string> names;
  for (const auto &assigned : nt::assign_slots("A", slots, tickers)) {
    names.push_back(assigned.symbol);
  }
  return names;
}

std::string refusal(const std::vector<nt::Slot> &slots, const std::vector<nt::Ticker> &tickers) {
  try {
    nt::assign_slots("A", slots, tickers);
  } catch (const nt::Refusal &refused) {
    return refused.what();
  }
  return {};
}

} // namespace

TEST_CASE("slots that take anything are filled by position") {
  CHECK(symbols(any(), {etheur, btceur}) == std::vector<std::string>{"ETHEUR", "BTCEUR"});
}

TEST_CASE("a slot takes the first ticker that leaves the others fillable") {
  const std::vector<nt::Slot> slots = {
      nt::slot("signal", nt::Role::signal).base(nt::AssetClass::crypto),
      nt::slot("traded").base(bitcoin())};
  CHECK(symbols(slots, {btceur, etheur}) == std::vector<std::string>{"ETHEUR", "BTCEUR"});
}

TEST_CASE("a set that does not fit is refused in a sentence") {
  CHECK(refusal(any(), {btceur, btceur}) ==
        "A was given BTCEUR and BTCEUR, which are the same instrument; give it one.");
  CHECK(refusal(any(), {btceur}) == "A has no instrument left for its traded role, which takes "
                                    "any instrument: BTCEUR is needed by another role.");
  CHECK(refusal(any(), {}) ==
        "A was given no instrument for its signal role, which takes any instrument.");
  CHECK(refusal(any(), {btceur, etheur, apple}) ==
        "A has two roles and was given three instruments; give it two.");
  CHECK(refusal({nt::slot("traded").base(nt::AssetClass::crypto)}, {btceur, apple}) ==
        "A has one role and was given two instruments; AAPLUSD fills none of them.");
  CHECK(refusal({nt::slot("traded").base(nt::AssetClass::crypto).quote(euro())}, {apple}) ==
        "A takes a crypto asset priced in Euro (EUR) as its traded instrument; AAPLUSD is a "
        "share.");
  CHECK(refusal({nt::slot("traded").quote(nt::AssetClass::fiat).label("hedged")}, {btceth}) ==
        "A takes an instrument priced in a fiat currency as its hedged instrument; BTCETH is "
        "priced in a crypto asset.");
  CHECK(refusal({nt::slot("a").base(bitcoin()), nt::slot("b").base(bitcoin())}, {btceur, etheur}) ==
        "A has no instrument left for its b role, which takes Bitcoin (BTC): BTCEUR is needed by "
        "another role.");
}

TEST_CASE("a ticker whose class the engine did not say cannot fill a slot that requires one") {
  nt::Ticker unknown = btceur;
  unknown.base_class.reset();
  CHECK(refusal({nt::slot("traded").base(nt::AssetClass::stock)}, {unknown}) ==
        "A takes a share as its traded instrument; BTCEUR is of an asset whose class is not "
        "known.");
  CHECK(refusal({nt::slot("traded").base(nt::AssetClass::stock)}, {btceur}) ==
        "A takes a share as its traded instrument; BTCEUR is a crypto asset.");
}

TEST_CASE("the catalog says which instruments an algorithm takes") {
  const auto filter =
      nt::slot("filter", nt::Role::signal).base(nt::asset(eth, "ETH", "Ether")).to_json();
  CHECK(filter == nt::Json::parse(R"({
    "key": "filter", "role": "signal", "label": "filter",
    "base": {"requires": "asset", "asset": {"id": "20000000-0000-4000-8000-000000000003",
                                            "symbol": "ETH", "name": "Ether"}},
    "quote": {"requires": "any"}
  })"));
  const auto traded = nt::slot("traded").quote(nt::AssetClass::fiat).to_json();
  CHECK(traded == nt::Json::parse(R"({
    "key": "traded", "role": "traded", "label": "traded",
    "base": {"requires": "any"}, "quote": {"requires": "class", "class": "fiat"}
  })"));
}

TEST_CASE("a declaration that is not one is the author's mistake") {
  CHECK_THROWS_AS(nt::slot(" "), std::invalid_argument);
  CHECK_THROWS_AS(nt::asset("btc", "BTC", "Bitcoin"), std::invalid_argument);
  const std::vector<nt::Slot> twice = {nt::slot("a"), nt::slot("a")};
  CHECK_THROWS_AS(nt::check_slots("A", twice), std::invalid_argument);
  const std::vector<nt::Slot> many(9, nt::slot("a"));
  CHECK_THROWS_AS(nt::check_slots("A", many), std::invalid_argument);
}
