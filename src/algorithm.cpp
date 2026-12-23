// SPDX-FileCopyrightText: 2026 Sigmastone OÜ
// SPDX-License-Identifier: MPL-2.0

#include "neurotrader/algorithm.hpp"

#include <stdexcept>
#include <utility>

namespace neurotrader {

void Algorithm::validate(std::span<const Ticker>) {}

std::vector<Indicator> Algorithm::indicators() const { return {}; }

void Algorithm::setup(std::span<const Ticker>) {}

Json Algorithm::store_state() const { return nullptr; }

void Algorithm::restore_state(const Json &) {}

const InstrumentRules &Algorithm::rules(const Id &ticker) const {
  static const InstrumentRules none;
  if (!rules_) {
    throw std::logic_error("rules() is known from setup() on: the engine sets the rules before it, "
                           "so ask there or in step(), or call set_rules() in a test");
  }
  const auto found = rules_->find(ticker);
  return found == rules_->end() ? none : found->second;
}

void Algorithm::set_rules(std::unordered_map<Id, InstrumentRules> rules) noexcept {
  rules_ = std::move(rules);
}

Random &Algorithm::random() {
  if (!random_) {
    if (!seed_) {
      throw std::logic_error("random() has no seed yet: the engine sets it after the "
                             "constructor, so draw from validate() on, or call seed() in a test");
    }
    random_.emplace(*seed_);
  }
  return *random_;
}

void Algorithm::seed(std::uint64_t seed) noexcept {
  seed_ = seed;
  random_.reset();
}

std::optional<std::uint64_t> Algorithm::random_state() const noexcept {
  if (random_) {
    return random_->state();
  }
  return std::nullopt;
}

} // namespace neurotrader
