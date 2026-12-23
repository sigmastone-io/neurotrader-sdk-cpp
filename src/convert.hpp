// SPDX-FileCopyrightText: 2026 Sigmastone OÜ
// SPDX-License-Identifier: MPL-2.0

// Between the records of the boundary and the types an author reads. An amount changes its form
// here and nowhere else.

#pragma once

#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>

#include "neurotrader/abi/frame.hpp"
#include "neurotrader/abi/record.hpp"
#include "neurotrader/decimal.hpp"
#include "neurotrader/market.hpp"
#include "neurotrader/trading.hpp"

namespace neurotrader::detail {

// A record holds something that no amount is. The fault is the engine's and not the author's.
class RecordError : public std::runtime_error {
public:
  using std::runtime_error::runtime_error;
};

// The record form of `value`. The places are kept where they fit, and zeros at the end are
// dropped where they have to be. Throws `std::invalid_argument`, which names the value `name`,
// for one that does not fit. Nothing is rounded.
abi::Decimal amount_of(std::string_view name, const Decimal &value);

// The value of an amount that is known to be one.
Decimal decimal_of(const abi::Decimal &amount) noexcept;
// The same for one that came from the engine. Throws `RecordError`.
Decimal decimal_of(const abi::Decimal &amount, const char *field);

// The shortest decimal of a double, or nothing for one that has no such amount.
std::optional<abi::Decimal> amount_from_f64(double value);

// An amount as the remote protocol writes it: digits in plain notation. Throws
// `std::invalid_argument` for any other text.
abi::Decimal amount_from_text(std::string_view text);
std::string text_of(const abi::Decimal &amount);

// Exact, or `std::overflow_error` where no amount has the result.
Decimal add(const Decimal &left, const Decimal &right);
Decimal subtract(const Decimal &left, const Decimal &right);
Decimal multiply(const Decimal &left, const Decimal &right);

// Throws `RecordError` if a record of the step holds an amount that is not one, or an order
// lacks a price that its type has.
void check_amounts(const abi::StepRequest &request);

Candle candle_of(const abi::Candle &record);
Holding holding_of(const abi::Holding &record);
Order order_of(const abi::OrderView &record);
Fill fill_of(const abi::Fill &record);
Account account_of(const abi::Account *record, std::span<const abi::Liability> liabilities);

} // namespace neurotrader::detail
