// SPDX-FileCopyrightText: 2026 Sigmastone OÜ
// SPDX-License-Identifier: MPL-2.0

#include "neurotrader/rules.hpp"

#include "convert.hpp"
#include "exact.hpp"

namespace neurotrader {

namespace {

using detail::amount_of;
using detail::decimal_of;
using detail::Whole;
using Reason = RulesError::Reason;

const char *message(Reason reason) noexcept {
  switch (reason) {
  case Reason::no_tick:
    return "the instrument has no price tick";
  case Reason::no_step:
    return "the instrument has no quantity step";
  case Reason::not_a_number:
    return "the value has no decimal form";
  case Reason::price_not_positive:
    return "a price must be above zero";
  case Reason::overflow:
    return "the result does not fit in a decimal";
  }
  return "the operation has no answer";
}

abi::Decimal fitting(const std::optional<abi::Decimal> &made) {
  if (!made) {
    throw RulesError(Reason::overflow);
  }
  return *made;
}

abi::Decimal tick_of(const InstrumentRules &rules, const abi::Decimal &price) {
  if (rules.price_tick_below &&
      detail::compare(price, amount_of("below", rules.price_tick_below->below)) < 0) {
    return amount_of("tick", rules.price_tick_below->tick);
  }
  if (!rules.price_tick) {
    throw RulesError(Reason::no_tick);
  }
  return amount_of("price_tick", *rules.price_tick);
}

abi::Decimal step_of(const InstrumentRules &rules) {
  if (!rules.quantity_step) {
    throw RulesError(Reason::no_step);
  }
  return amount_of("quantity_step", *rules.quantity_step);
}

// A multiple of `step`, with the places of the step.
abi::Decimal to_multiple(const abi::Decimal &value, const abi::Decimal &step, Rounding rounding) {
  if (!detail::is_positive(step)) {
    throw RulesError(Reason::overflow);
  }
  const auto both = detail::aligned(value, step);
  auto [count, rest] = both.left.divided_by(both.right);
  // The division is one of numbers without a sign, so it goes towards zero, and `away` is the
  // other neighbour. Below zero, that is the lower one.
  const bool negative = detail::is_negative(value);
  bool away = false;
  switch (rounding) {
  case Rounding::down:
    away = negative && !rest.is_zero();
    break;
  case Rounding::up:
    away = !negative && !rest.is_zero();
    break;
  case Rounding::nearest:
    away = rest.plus(rest).compare(both.right) >= 0;
    break;
  }
  if (away) {
    count = count.plus(Whole(1));
  }
  return fitting(detail::make_amount(count.times(Whole(step)), detail::places_of(step), negative));
}

abi::Decimal capped(const InstrumentRules &rules, const abi::Decimal &quantity) {
  if (rules.quantity_max) {
    const auto largest = amount_of("quantity_max", *rules.quantity_max);
    if (detail::compare(quantity, largest) > 0) {
      return to_multiple(largest, step_of(rules), Rounding::down);
    }
  }
  return quantity;
}

// `quantity` where the venue takes an order of it at `price`, and nothing where it does not.
std::optional<Decimal> orderable(const InstrumentRules &rules, const abi::Decimal &quantity,
                                 const abi::Decimal &price) {
  if (!detail::is_positive(quantity)) {
    return std::nullopt;
  }
  if (rules.quantity_min &&
      detail::compare(quantity, amount_of("quantity_min", *rules.quantity_min)) < 0) {
    return std::nullopt;
  }
  if (rules.notional_min) {
    const auto least = amount_of("notional_min", *rules.notional_min);
    // Compared as whole numbers, because the exact product can have more places than an
    // amount. The numbers have no sign, so the signs decide first: the quantity is above zero
    // here, and the product has the sign of the price.
    const Whole cost =
        Whole(quantity).times(Whole(price)).times_power_of_ten(detail::places_of(least));
    const Whole needed =
        Whole(least).times_power_of_ten(detail::places_of(quantity) + detail::places_of(price));
    const bool cost_below_zero = detail::is_negative(price);
    const bool needed_below_zero = detail::is_negative(least);
    const bool below =
        cost_below_zero != needed_below_zero
            ? cost_below_zero
            : (cost_below_zero ? cost.compare(needed) > 0 : cost.compare(needed) < 0);
    if (below) {
      return std::nullopt;
    }
  }
  return decimal_of(quantity);
}

} // namespace

RulesError::RulesError(Reason reason) : std::runtime_error(message(reason)), reason_(reason) {}

Decimal InstrumentRules::tick_at(const Decimal &price) const {
  return decimal_of(tick_of(*this, amount_of("price", price)));
}

Decimal InstrumentRules::floor_quantity(const Decimal &quantity) const {
  return decimal_of(to_multiple(amount_of("quantity", quantity), step_of(*this), Rounding::down));
}

Decimal InstrumentRules::price(const Decimal &value, Rounding rounding) const {
  const auto amount = amount_of("value", value);
  return decimal_of(to_multiple(amount, tick_of(*this, amount), rounding));
}

Decimal InstrumentRules::price(double value, Rounding rounding) const {
  const auto amount = detail::amount_from_f64(value);
  if (!amount) {
    throw RulesError(Reason::not_a_number);
  }
  return decimal_of(to_multiple(*amount, tick_of(*this, *amount), rounding));
}

bool InstrumentRules::is_on_tick(const Decimal &price) const {
  const auto amount = amount_of("price", price);
  const auto tick = tick_of(*this, amount);
  if (!detail::is_positive(tick)) {
    return false;
  }
  const auto both = detail::aligned(amount, tick);
  return both.left.divided_by(both.right).second.is_zero();
}

Decimal InstrumentRules::notional(const Decimal &quantity, const Decimal &price) const {
  return decimal_of(
      fitting(detail::product(amount_of("quantity", quantity), amount_of("price", price))));
}

std::optional<Decimal> InstrumentRules::sellable(const Decimal &balance,
                                                 const Decimal &price) const {
  const auto at = amount_of("price", price);
  const auto quantity = to_multiple(amount_of("balance", balance), step_of(*this), Rounding::down);
  return orderable(*this, capped(*this, quantity), at);
}

std::optional<Decimal> InstrumentRules::affordable(const Decimal &cash,
                                                   const Decimal &price) const {
  const auto money = amount_of("cash", cash);
  const auto cost = amount_of("price", price);
  if (!detail::is_positive(cost)) {
    throw RulesError(Reason::price_not_positive);
  }
  const auto step = step_of(*this);
  if (!detail::is_positive(step)) {
    throw RulesError(Reason::overflow);
  }
  // The number of whole steps in cash / (price * step), with every scale brought to the same
  // side. Cash below zero goes down as well, away from zero.
  auto [steps, rest] =
      Whole(money)
          .times_power_of_ten(detail::places_of(cost) + detail::places_of(step))
          .divided_by(Whole(cost).times(Whole(step)).times_power_of_ten(detail::places_of(money)));
  const bool negative = detail::is_negative(money);
  if (negative && !rest.is_zero()) {
    steps = steps.plus(Whole(1));
  }
  const auto quantity =
      fitting(detail::make_amount(steps.times(Whole(step)), detail::places_of(step), negative));
  return orderable(*this, capped(*this, quantity), cost);
}

} // namespace neurotrader
