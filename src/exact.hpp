// SPDX-FileCopyrightText: 2026 Sigmastone OÜ
// SPDX-License-Identifier: MPL-2.0

// Exact arithmetic on amounts, for the operations the SDK makes itself.
//
// An operation on two amounts is one on two whole numbers, once both have the same number of
// decimal places. Those numbers are wider than any built-in type: the widest here is a product
// of two amounts with 28 more places, which needs 286 bits.

#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <utility>

#include "neurotrader/abi/record.hpp"

namespace neurotrader::detail {

// A whole number from zero up, of at most 320 bits. A result that is wider throws
// `std::overflow_error`.
class Whole {
public:
  constexpr Whole() noexcept = default;
  explicit Whole(std::uint64_t value) noexcept;
  Whole(std::uint64_t high, std::uint64_t low) noexcept;
  // The whole number of an amount, without its sign.
  explicit Whole(const abi::Decimal &amount) noexcept;

  bool is_zero() const noexcept;
  // Whether an amount can hold it.
  bool fits_amount() const noexcept;
  std::uint32_t limb(std::size_t index) const noexcept { return limbs_[index]; }

  // Below zero, zero or above it, as this number is less than `other`, equal or greater.
  int compare(const Whole &other) const noexcept;

  Whole plus(const Whole &other) const;
  // `other` is not greater than this number.
  Whole minus(const Whole &other) const noexcept;
  Whole times(const Whole &other) const;
  Whole times_power_of_ten(int power) const;
  // The quotient and the rest. `divisor` is not zero.
  std::pair<Whole, Whole> divided_by(const Whole &divisor) const noexcept;
  // The same for a small divisor.
  std::pair<Whole, std::uint32_t> divided_by(std::uint32_t divisor) const noexcept;

private:
  static constexpr std::size_t size = 10;

  std::size_t bits() const noexcept;
  Whole doubled() const noexcept;

  // The least significant first.
  std::array<std::uint32_t, size> limbs_{};
};

// The parts of an amount's flags.
constexpr int places_of(const abi::Decimal &amount) noexcept {
  return static_cast<int>((amount.flags >> 16U) & 0xFFU);
}
constexpr bool is_negative(const abi::Decimal &amount) noexcept {
  return (amount.flags >> 31U) != 0;
}
bool is_zero(const abi::Decimal &amount) noexcept;
bool is_positive(const abi::Decimal &amount) noexcept;

// `whole` with this many decimal places, or nothing if no amount has that value.
//
// The places are kept where they fit. Zeros at the end are dropped only as far as they have to
// be.
std::optional<abi::Decimal> make_amount(Whole whole, int places, bool negative);

// Two amounts without their signs, as whole numbers with the same number of places.
struct Aligned {
  Whole left;
  Whole right;
  int places;
};
Aligned aligned(const abi::Decimal &left, const abi::Decimal &right);

// Below zero, zero or above it, as `left` is less than `right`, equal or greater.
int compare(const abi::Decimal &left, const abi::Decimal &right);

// Each is exact, or empty if no amount has the result.
std::optional<abi::Decimal> sum(const abi::Decimal &left, const abi::Decimal &right);
std::optional<abi::Decimal> difference(const abi::Decimal &left, const abi::Decimal &right);
std::optional<abi::Decimal> product(const abi::Decimal &left, const abi::Decimal &right);

} // namespace neurotrader::detail
