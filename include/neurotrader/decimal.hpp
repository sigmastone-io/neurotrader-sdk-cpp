// SPDX-FileCopyrightText: 2026 Sigmastone OÜ
// SPDX-License-Identifier: MPL-2.0

// The type of a price, a quantity, a balance and a fee.
//
// An amount is exact, because an order is decided with it: 0.00029 is 29 steps of 0.00001, and
// a double makes it 28. The type is `decimal128_t` of Boost.Decimal, which the SDK carries. It
// has the arithmetic operators and the comparisons, and is made of a whole number, of a whole
// number and an exponent, or of text:
//
//   nt::Decimal(5), nt::Decimal(1, -2), nt::Decimal("0.01")
//
// A double does not become a `Decimal` by itself. `from_f64` converts one, and
// `InstrumentRules::price` makes the price of an order of one.
//
// The operators keep 34 digits and round what is longer, as a division has to. What sizes an
// order is therefore better left to the operations of `InstrumentRules`, which are exact.
//
// An amount that reaches Neurotrader has at most 28 decimal places and a whole number of at most
// 96 bits, which is 28 digits. The SDK refuses one that does not fit, and never rounds it.
//
// This header includes the type alone. Include <boost/decimal.hpp> for the mathematical
// functions of the library.

#pragma once

#include <string>

#include <boost/decimal/decimal128_t.hpp>

namespace neurotrader {

using Decimal = boost::decimal::decimal128_t;

// The shortest decimal that reads back as the same double, which is the number a person sees
// when the double is printed: 0.1 gives one tenth. Throws `std::invalid_argument` for a value
// that is not finite, or that is too large or too fine for an amount.
Decimal from_f64(double value);

// The double nearest to `value`, for an indicator or a statistic.
double to_f64(const Decimal &value);

// The digits of `value` in plain notation, with its decimal places, such as "50600.00".
std::string to_string(const Decimal &value);

} // namespace neurotrader
