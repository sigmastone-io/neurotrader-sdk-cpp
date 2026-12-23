// SPDX-FileCopyrightText: 2026 Sigmastone OÜ
// SPDX-License-Identifier: MPL-2.0

// Buys once and holds.

#pragma once

#include <span>
#include <vector>

#include <neurotrader.hpp>

namespace nt = neurotrader;

class Hold : public nt::Algorithm {
public:
  static nt::Definition definition() {
    return {.id = "30000000-0000-4000-8000-0000000000c0",
            .name = "Hold",
            .parameters = {nt::param("quantity", 1.0)}};
  }

  explicit Hold(const nt::Parameters &parameters)
      : quantity_(nt::from_f64(parameters.get<double>("quantity"))) {}

  void setup(std::span<const nt::Ticker> tickers) override { ticker_ = tickers.front(); }

  std::vector<nt::Action> step(const nt::Step &step) override {
    if (step.number() == 1) {
      return {nt::buy(ticker_, quantity_)};
    }
    return {};
  }

private:
  nt::Decimal quantity_;
  nt::Ticker ticker_;
};
