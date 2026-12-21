// SPDX-FileCopyrightText: 2026 Sigmastone OÜ
// SPDX-License-Identifier: MPL-2.0

#pragma once

#include <stdexcept>

namespace neurotrader {

// The algorithm declines: tickers it cannot trade, a configuration that makes no sense, a
// saved state it cannot read. The message reaches the user as it is written.
//
// Any other exception that leaves a member function is a defect in the algorithm. The engine
// reports it, and the run does not continue.
class Refusal : public std::runtime_error {
public:
  using std::runtime_error::runtime_error;
};

} // namespace neurotrader
