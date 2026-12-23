// SPDX-FileCopyrightText: 2026 Sigmastone OÜ
// SPDX-License-Identifier: MPL-2.0

// A moving average crossover: long while the fast average is above the slow one, and out of
// the market otherwise.
//
// The class is here, and the two forms it runs in are one short file each: `plugin.cpp` makes
// the library that Neurotrader loads, and `main.cpp` the program that it reaches over the
// network.

#pragma once

#include <optional>
#include <span>
#include <utility>
#include <vector>

#include <neurotrader.hpp>

namespace nt = neurotrader;

class Crossover : public nt::Algorithm {
public:
  static nt::Definition definition() {
    return {
        .id = "5b0f6c1e-3a52-4d0b-9c58-0f4f1f6f7a21",
        .name = "Crossover (C++)",
        .description = "Buys when the fast average crosses above the slow one, and sells when "
                       "it crosses below.",
        .categories = {nt::Category::technical_analysis},
        .parameters =
            {
                nt::param("fast", 9).range(2, 200).describe("Candles in the fast average"),
                nt::param("slow", 21).range(3, 400).describe("Candles in the slow average"),
                nt::param("share", 0.95)
                    .range(0.05, 1.0)
                    .describe("The share of the free balance that a purchase spends"),
            },
    };
  }

  explicit Crossover(const nt::Parameters &parameters)
      : fast_(parameters.get<int>("fast")), slow_(parameters.get<int>("slow")),
        share_(nt::from_f64(parameters.get<double>("share"))) {
    if (fast_ >= slow_) {
      throw nt::Refusal("fast must be shorter than slow");
    }
  }

  void validate(std::span<const nt::Ticker> tickers) override {
    if (tickers.size() != 1) {
      throw nt::Refusal("Crossover trades exactly one ticker");
    }
  }

  std::vector<nt::Indicator> indicators() const override {
    return {nt::sma("fast", fast_), nt::sma("slow", slow_)};
  }

  void setup(std::span<const nt::Ticker> tickers) override {
    ticker_ = tickers.front();
    // Neurotrader holds an amount to eight decimal places where the venue published no step.
    sizes_ = rules(ticker_);
    if (!sizes_.quantity_step) {
      sizes_.quantity_step = nt::Decimal(1, -8);
    }
  }

  std::vector<nt::Action> step(const nt::Step &step) override {
    const auto candle = step.candle(ticker_);
    const auto fast = step.indicator("fast");
    const auto slow = step.indicator("slow");
    if (!candle || !fast || !slow) {
      return {};
    }
    const bool above = *fast > *slow;
    const std::optional<bool> before = std::exchange(above_, above);
    if (!before || *before == above || !step.open_orders().empty()) {
      return {};
    }
    // Each quantity is on the step of the venue, and empty where the order would be too small
    // for it.
    if (above) {
      const nt::Decimal cash = step.holding(ticker_.quote).free * share_;
      if (const auto quantity = sizes_.affordable(cash, candle->close)) {
        log().info("the fast average crossed above the slow one, buying");
        return {nt::buy(ticker_, *quantity)};
      }
    } else {
      const nt::Decimal held = step.holding(ticker_.base).free;
      if (const auto quantity = sizes_.sellable(held, candle->close)) {
        log().info("the fast average crossed below the slow one, selling");
        return {nt::sell(ticker_, *quantity)};
      }
    }
    return {};
  }

  // Where the averages stood at the last step. The engine keeps the averages themselves.
  nt::Json store_state() const override { return above_ ? nt::Json(*above_) : nt::Json(); }

  void restore_state(const nt::Json &state) override {
    if (!state.is_boolean()) {
      throw nt::Refusal("the saved state of Crossover is not one this version wrote");
    }
    above_ = state.get<bool>();
  }

private:
  int fast_;
  int slow_;
  nt::Decimal share_;
  nt::Ticker ticker_;
  nt::InstrumentRules sizes_;
  std::optional<bool> above_;
};
