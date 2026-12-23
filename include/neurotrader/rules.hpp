// SPDX-FileCopyrightText: 2026 Sigmastone OÜ
// SPDX-License-Identifier: MPL-2.0

// The rules a venue holds the orders of one instrument to, and the operations an algorithm
// sizes an order with.
//
// A venue publishes a tick for prices, a step for quantities, and the smallest order it takes.
// It refuses an order that breaks one of them. An algorithm reads the rules of an instrument
// from `Algorithm::rules`.
//
// The operations have the names and the definitions of the Rust and Python SDKs. They are
// computed on whole numbers, so they are exact, and the rounding mode of Boost.Decimal does not
// change them.

#pragma once

#include <cstdint>
#include <optional>
#include <stdexcept>

#include "neurotrader/decimal.hpp"

namespace neurotrader {

// An operation on an instrument has no answer.
class RulesError : public std::runtime_error {
public:
  enum class Reason {
    // The instrument has no price tick.
    no_tick,
    // The instrument has no quantity step.
    no_step,
    // The value has no decimal form, as NaN has none.
    not_a_number,
    // A price must be above zero.
    price_not_positive,
    // The result does not fit in an amount.
    overflow,
  };

  explicit RulesError(Reason reason);

  Reason reason() const noexcept { return reason_; }

private:
  Reason reason_;
};

// Which multiple of a tick a price goes to.
enum class Rounding {
  // The multiple that is not above the value.
  down,
  // The multiple that is not below the value.
  up,
  // The closest multiple. A value half way between two goes to the one further from zero.
  nearest,
};

// The finer tick of a low price. US stocks move in cents from one dollar up, and in hundredths
// of a cent below.
struct FinerTick {
  // The price below which the finer tick applies.
  Decimal below{};
  Decimal tick{};
};

// The rules of one instrument, as its venue publishes them.
//
// A value the venue did not publish is empty, and nothing is assumed for it. An operation that
// needs a tick or a step the instrument does not have throws `RulesError`. `InstrumentRules{}`
// is an instrument without rules.
//
// Every operation throws `std::invalid_argument` for an amount that does not fit in one.
struct InstrumentRules {
  // The price of an order must be a multiple of this.
  std::optional<Decimal> price_tick = std::nullopt;
  // The tick of a low price, where the venue has another one for it.
  std::optional<FinerTick> price_tick_below = std::nullopt;
  std::optional<Decimal> price_min = std::nullopt;
  std::optional<Decimal> price_max = std::nullopt;
  // The quantity of an order must be a multiple of this.
  std::optional<Decimal> quantity_step = std::nullopt;
  std::optional<Decimal> quantity_min = std::nullopt;
  std::optional<Decimal> quantity_max = std::nullopt;
  // The smallest price times quantity of an order.
  std::optional<Decimal> notional_min = std::nullopt;
  std::optional<Decimal> notional_max = std::nullopt;
  // Whether the smallest notional holds for a market order too, which is judged at the last
  // price.
  bool notional_applies_to_market = false;
  // How many decimal places a balance of the base asset has.
  std::optional<std::uint32_t> base_places = std::nullopt;
  // How many decimal places a balance of the quote asset has.
  std::optional<std::uint32_t> quote_places = std::nullopt;

  // Whether the venue published neither a tick nor a step.
  bool is_empty() const noexcept { return !price_tick && !quantity_step; }

  // The tick that applies at `price`: the finer one below its threshold, the ordinary one from
  // there up.
  Decimal tick_at(const Decimal &price) const;

  // The largest multiple of the step that is not above `quantity`.
  //
  // A quantity is never rounded up. A buy then never spends more than was meant, and a sell
  // never delivers more than is held.
  Decimal floor_quantity(const Decimal &quantity) const;

  // The multiple of the tick at `value`, in the direction given.
  //
  // This is how a value that came from an indicator or from a division becomes the price of an
  // order, and the one operation that takes a double: `rules.price(50599.99999999999,
  // Rounding::nearest)` is 50600.00 on a tick of 0.01. The broker refuses a price that is off
  // the tick and never moves one, so the direction is chosen here.
  Decimal price(const Decimal &value, Rounding rounding) const;
  Decimal price(double value, Rounding rounding) const;

  // Whether `price` is a multiple of the tick that applies at it.
  bool is_on_tick(const Decimal &price) const;

  // The exact product of a quantity and a price.
  Decimal notional(const Decimal &quantity, const Decimal &price) const;

  // What one order can sell of `balance` at `price`: the balance floored to the step, and at
  // most the largest quantity.
  //
  // This is the answer to "sell everything". Empty says that the venue takes no order this
  // small, because it is under the smallest quantity or the smallest notional. What is left
  // under one step stays in the account.
  std::optional<Decimal> sellable(const Decimal &balance, const Decimal &price) const;

  // The largest quantity on the step whose cost at `price` is not above `cash`, and at most the
  // largest quantity. Empty says that the venue takes no order this small.
  //
  // A fee is not in this figure. An algorithm that buys with everything keeps a margin for it.
  std::optional<Decimal> affordable(const Decimal &cash, const Decimal &price) const;
};

} // namespace neurotrader
