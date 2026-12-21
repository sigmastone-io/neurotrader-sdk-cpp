// SPDX-FileCopyrightText: 2026 Sigmastone OÜ
// SPDX-License-Identifier: MPL-2.0

// From the records of the boundary to the types an author reads.

#pragma once

#include <span>

#include "neurotrader/abi/record.hpp"
#include "neurotrader/market.hpp"
#include "neurotrader/trading.hpp"

namespace neurotrader::detail {

Candle candle_of(const abi::Candle &record) noexcept;
Order order_of(const abi::OrderView &record) noexcept;
Fill fill_of(const abi::Fill &record) noexcept;
Account account_of(const abi::Account *record, std::span<const abi::Liability> liabilities);

} // namespace neurotrader::detail
