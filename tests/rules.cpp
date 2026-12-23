// SPDX-FileCopyrightText: 2026 Sigmastone OÜ
// SPDX-License-Identifier: MPL-2.0

// The rules of an instrument, with the answers that the Rust and Python SDKs give.

#include <limits>
#include <optional>
#include <stdexcept>
#include <type_traits>

#include <doctest/doctest.h>

#include "neurotrader.hpp"

namespace nt = neurotrader;
using nt::Decimal;
using nt::Rounding;
using nt::to_string;
using Reason = nt::RulesError::Reason;

namespace {

// BTCUSDT on Binance, as its exchange information gave the filters on 2026-10-09.
nt::InstrumentRules btcusdt() {
  return {.price_tick = Decimal("0.01"),
          .price_min = Decimal("0.01"),
          .price_max = Decimal(1000000),
          .quantity_step = Decimal("0.00001"),
          .quantity_min = Decimal("0.00001"),
          .quantity_max = Decimal(9000),
          .notional_min = Decimal(5),
          .notional_max = Decimal(9000000),
          .notional_applies_to_market = true,
          .base_places = 8,
          .quote_places = 8};
}

nt::InstrumentRules stock() {
  return {.price_tick = Decimal("0.01"),
          .price_tick_below = nt::FinerTick{Decimal(1), Decimal("0.0001")},
          .quantity_step = Decimal(1)};
}

template <class Call> std::optional<Reason> refusal(Call &&call) {
  try {
    static_cast<void>(call());
  } catch (const nt::RulesError &error) {
    return error.reason();
  }
  return std::nullopt;
}

} // namespace

TEST_CASE("a balance floors to the steps it holds") {
  const auto rules = btcusdt();
  // 29 steps. A double makes 28 of them.
  CHECK(to_string(rules.floor_quantity(Decimal("0.00029"))) == "0.00029");
  CHECK(rules.sellable(Decimal("0.00029"), Decimal(50600)) == Decimal("0.00029"));
  // A hair under 20 steps is 19.
  CHECK(to_string(rules.floor_quantity(Decimal("0.0001999999999"))) == "0.00019");
  CHECK(rules.floor_quantity(Decimal("-0.000011")) == Decimal("-0.00002"));
  CHECK(stock().floor_quantity(Decimal("12.9")) == Decimal(12));
}

TEST_CASE("a close at the stop is at the stop") {
  const auto rules = btcusdt();
  const double computed = 55000.0 * (1.0 - 2.0 * (1.0 - 48000.0 / 50000.0));
  // Doubles miss it.
  CHECK_FALSE(50600.0 <= computed);
  const Decimal stop = rules.price(computed, Rounding::nearest);
  CHECK(to_string(stop) == "50600.00");
  CHECK(Decimal("50600") <= stop);
  CHECK(to_string(rules.price(50599.99999999999, Rounding::nearest)) == "50600.00");
}

TEST_CASE("a price goes to the tick in the direction named") {
  const auto rules = btcusdt();
  CHECK(rules.price(Decimal("50000.005"), Rounding::down) == Decimal("50000"));
  CHECK(rules.price(Decimal("50000.005"), Rounding::up) == Decimal("50000.01"));
  CHECK(rules.price(Decimal("50000.005"), Rounding::nearest) == Decimal("50000.01"));
  CHECK(rules.price(50000.004, Rounding::nearest) == Decimal("50000"));
  CHECK(rules.price(Decimal("50000.01"), Rounding::up) == Decimal("50000.01"));
  // Below zero, down is further from zero, and a half still goes away from it.
  CHECK(rules.price(Decimal("-0.014"), Rounding::down) == Decimal("-0.02"));
  CHECK(rules.price(Decimal("-0.014"), Rounding::up) == Decimal("-0.01"));
  CHECK(rules.price(Decimal("-0.014"), Rounding::nearest) == Decimal("-0.01"));
  CHECK(rules.price(Decimal("-0.015"), Rounding::nearest) == Decimal("-0.02"));
  CHECK(rules.is_on_tick(Decimal("50000.01")));
  CHECK(rules.is_on_tick(Decimal("50000.0100")));
  CHECK_FALSE(rules.is_on_tick(Decimal("50000.005")));
}

TEST_CASE("the rounding mode of the library does not change an operation") {
  const auto before = boost::decimal::fegetround();
  boost::decimal::fesetround(boost::decimal::rounding_mode::fe_dec_upward);
  const auto rules = btcusdt();
  const auto floored = rules.floor_quantity(Decimal("0.0001999999999"));
  const auto bought = rules.affordable(Decimal(1000), Decimal("50600.01"));
  boost::decimal::fesetround(before);
  CHECK(floored == Decimal("0.00019"));
  CHECK(bought == Decimal("0.01976"));
}

TEST_CASE("a low price uses the finer tick") {
  const auto rules = stock();
  CHECK(rules.tick_at(Decimal("0.9999")) == Decimal("0.0001"));
  CHECK(rules.tick_at(Decimal(1)) == Decimal("0.01"));
  CHECK(rules.price(Decimal("0.12345"), Rounding::down) == Decimal("0.1234"));
  CHECK(rules.price(Decimal("1.2345"), Rounding::down) == Decimal("1.23"));
  CHECK(rules.price(Decimal("0.99996"), Rounding::up) == Decimal(1));
  CHECK(rules.is_on_tick(Decimal("0.9999")));
  CHECK_FALSE(rules.is_on_tick(Decimal("1.0001")));
}

TEST_CASE("what is too small for the venue is not sellable") {
  const auto rules = btcusdt();
  const Decimal price(50000);
  CHECK_FALSE(rules.sellable(Decimal("0.000009"), price).has_value());
  // 0.00009 at 50,000 is 4.5, under the smallest notional of 5.
  CHECK_FALSE(rules.sellable(Decimal("0.00009999"), price).has_value());
  CHECK(rules.sellable(Decimal("0.0001"), price) == Decimal("0.0001"));
  CHECK(rules.sellable(Decimal("9500.123456789"), price) == Decimal(9000));
  CHECK_FALSE(rules.sellable(Decimal(0), price).has_value());
}

TEST_CASE("what cash affords never costs more than the cash") {
  const auto rules = btcusdt();
  CHECK(rules.affordable(Decimal(1000), Decimal(50000)) == Decimal("0.02"));
  CHECK(rules.affordable(Decimal(1000), Decimal("50600.01")) == Decimal("0.01976"));
  CHECK_FALSE(rules.affordable(Decimal("4.99"), Decimal(50000)).has_value());
  CHECK_FALSE(rules.affordable(Decimal(-1), Decimal(50000)).has_value());
  CHECK(rules.affordable(Decimal(1000000000), Decimal(50000)) == Decimal(9000));

  const nt::InstrumentRules loose{.quantity_step = Decimal("0.00001")};
  CHECK(loose.affordable(Decimal(1000), Decimal(3)) == Decimal("333.33333"));
  CHECK(loose.affordable(Decimal("0.07"), Decimal("0.007")) == Decimal(10));
  CHECK(loose.affordable(Decimal("99999.99999999"), Decimal("33333.33333333")) == Decimal(3));

  // The widest calculation there is: 28 places on every side.
  const nt::InstrumentRules fine{.quantity_step = Decimal(1, -28)};
  CHECK(fine.affordable(Decimal("7.9228162514264337593543950335"),
                        Decimal("7.9228162514264337593543950335")) == Decimal(1));
}

TEST_CASE("an operation without an answer says why") {
  const nt::InstrumentRules none;
  const auto rules = btcusdt();
  CHECK(none.is_empty());
  CHECK_FALSE(rules.is_empty());
  CHECK(refusal([&] { return none.floor_quantity(Decimal(1)); }) == Reason::no_step);
  CHECK(refusal([&] { return none.sellable(Decimal(1), Decimal(10)); }) == Reason::no_step);
  CHECK(refusal([&] { return none.affordable(Decimal(1), Decimal(10)); }) == Reason::no_step);
  CHECK(refusal([&] { return none.tick_at(Decimal(1)); }) == Reason::no_tick);
  CHECK(refusal([&] { return none.price(10.005, Rounding::nearest); }) == Reason::no_tick);
  CHECK(refusal([&] { return none.is_on_tick(Decimal(1)); }) == Reason::no_tick);
  CHECK(refusal([&] { return none.affordable(Decimal(1), Decimal(0)); }) ==
        Reason::price_not_positive);
  CHECK(refusal([&] {
          return rules.price(std::numeric_limits<double>::quiet_NaN(), Rounding::nearest);
        }) == Reason::not_a_number);
  CHECK(refusal([&] { return rules.price(1e300, Rounding::nearest); }) == Reason::not_a_number);

  const nt::InstrumentRules broken{.price_tick = Decimal(0), .quantity_step = Decimal(-1)};
  CHECK(refusal([&] { return broken.price(1.0, Rounding::up); }) == Reason::overflow);
  CHECK(refusal([&] { return broken.floor_quantity(Decimal(1)); }) == Reason::overflow);
  CHECK(refusal([&] { return broken.affordable(Decimal(1), Decimal(1)); }) == Reason::overflow);
  CHECK_FALSE(broken.is_on_tick(Decimal(1)));

  CHECK_THROWS_AS(rules.floor_quantity(Decimal(1) / Decimal(3)), std::invalid_argument);
}

TEST_CASE("a notional is the exact product, or none") {
  const nt::InstrumentRules none;
  CHECK(to_string(none.notional(Decimal("0.00029"), Decimal("50600.01"))) == "14.6740029");
  // 30 places. No amount has them, and none is rounded away.
  CHECK(refusal([&] { return none.notional(Decimal(1, -15), Decimal(1, -15)); }) ==
        Reason::overflow);
  CHECK(refusal([&] { return none.notional(Decimal(1, 20), Decimal(1, 20)); }) == Reason::overflow);
}
