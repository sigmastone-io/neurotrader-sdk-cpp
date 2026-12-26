// SPDX-FileCopyrightText: 2026 Sigmastone OÜ
// SPDX-License-Identifier: MPL-2.0

// The generator for every random decision of an algorithm.
//
// The engine chooses the seed and records it, so that a run can be repeated. The arithmetic is
// SplitMix64, written out here and the same as in the Rust SDK, because a recorded seed
// repeats a run only if the arithmetic never changes.
//
// Use the member functions for decisions. The generator also fits the distributions of
// `<random>`, but those are implemented differently by each standard library, so a run that
// uses them gives other results on another system.

#pragma once

#include <cstdint>
#include <limits>

#include "neurotrader/id.hpp"

namespace neurotrader {

class Random {
public:
  using result_type = std::uint64_t;

  constexpr explicit Random(std::uint64_t seed) noexcept : state_(seed) {}

  static constexpr result_type min() noexcept { return 0; }
  static constexpr result_type max() noexcept { return std::numeric_limits<result_type>::max(); }

  // The next 64 bits.
  constexpr result_type operator()() noexcept {
    state_ += 0x9e3779b97f4a7c15ULL;
    std::uint64_t z = state_;
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ULL;
    z = (z ^ (z >> 27)) * 0x94d049bb133111ebULL;
    return z ^ (z >> 31);
  }

  // A number from 0 up to, and not including, 1.
  constexpr double uniform() noexcept { return static_cast<double>((*this)() >> 11) * 0x1.0p-53; }

  // A whole number from 0 up to, and not including, `bound`. Zero for a bound of zero.
  constexpr std::uint64_t below(std::uint64_t bound) noexcept {
    if (bound == 0) {
      return 0;
    }
    // Values under the threshold would make the low results more likely, so they are drawn
    // again.
    const std::uint64_t threshold = (0 - bound) % bound;
    for (;;) {
      const std::uint64_t value = (*this)();
      if (value >= threshold) {
        return value % bound;
      }
    }
  }

  // True with the given probability.
  constexpr bool chance(double probability) noexcept { return uniform() < probability; }

  // A new id, for a group of orders. It is drawn from the generator, so a repeated run makes
  // the same ids.
  constexpr Id id() noexcept {
    abi::Id bytes{};
    for (std::size_t half = 0; half < 2; ++half) {
      const std::uint64_t value = (*this)();
      for (std::size_t at = 0; at < 8; ++at) {
        bytes[half * 8 + at] = static_cast<std::uint8_t>(value >> (56 - 8 * at));
      }
    }
    // The marks of a random UUID: version 4, and the variant of RFC 4122.
    bytes[6] = static_cast<std::uint8_t>((bytes[6] & 0x0fU) | 0x40U);
    bytes[8] = static_cast<std::uint8_t>((bytes[8] & 0x3fU) | 0x80U);
    return Id(bytes);
  }

  // The position of the generator, which a pause saves and a resume restores.
  constexpr std::uint64_t state() const noexcept { return state_; }
  constexpr void set_state(std::uint64_t state) noexcept { state_ = state; }

private:
  std::uint64_t state_;
};

} // namespace neurotrader
