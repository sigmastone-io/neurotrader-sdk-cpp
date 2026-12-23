// SPDX-FileCopyrightText: 2026 Sigmastone OÜ
// SPDX-License-Identifier: MPL-2.0

#include "exact.hpp"

#include <algorithm>
#include <bit>
#include <stdexcept>

namespace neurotrader::detail {

namespace {

constexpr std::uint32_t low_half(std::uint64_t value) noexcept {
  return static_cast<std::uint32_t>(value & 0xFFFF'FFFFU);
}

constexpr std::uint32_t high_half(std::uint64_t value) noexcept {
  return static_cast<std::uint32_t>(value >> 32U);
}

[[noreturn]] void too_wide() { throw std::overflow_error("the calculation is too wide"); }

} // namespace

Whole::Whole(std::uint64_t value) noexcept : Whole(0, value) {}

Whole::Whole(std::uint64_t high, std::uint64_t low) noexcept {
  limbs_[0] = low_half(low);
  limbs_[1] = high_half(low);
  limbs_[2] = low_half(high);
  limbs_[3] = high_half(high);
}

Whole::Whole(const abi::Decimal &amount) noexcept {
  limbs_[0] = amount.lo;
  limbs_[1] = amount.mid;
  limbs_[2] = amount.hi;
}

bool Whole::is_zero() const noexcept {
  return std::all_of(limbs_.begin(), limbs_.end(), [](std::uint32_t limb) { return limb == 0; });
}

bool Whole::fits_amount() const noexcept {
  return std::all_of(limbs_.begin() + 3, limbs_.end(),
                     [](std::uint32_t limb) { return limb == 0; });
}

int Whole::compare(const Whole &other) const noexcept {
  for (std::size_t index = size; index-- > 0;) {
    if (limbs_[index] != other.limbs_[index]) {
      return limbs_[index] < other.limbs_[index] ? -1 : 1;
    }
  }
  return 0;
}

Whole Whole::plus(const Whole &other) const {
  Whole result;
  std::uint64_t carry = 0;
  for (std::size_t index = 0; index < size; ++index) {
    carry += std::uint64_t{limbs_[index]} + other.limbs_[index];
    result.limbs_[index] = low_half(carry);
    carry >>= 32U;
  }
  if (carry != 0) {
    too_wide();
  }
  return result;
}

Whole Whole::minus(const Whole &other) const noexcept {
  Whole result;
  std::uint64_t borrow = 0;
  for (std::size_t index = 0; index < size; ++index) {
    const std::uint64_t taken = std::uint64_t{other.limbs_[index]} + borrow;
    borrow = limbs_[index] < taken ? 1 : 0;
    result.limbs_[index] = low_half((borrow << 32U) + limbs_[index] - taken);
  }
  return result;
}

Whole Whole::times(const Whole &other) const {
  Whole result;
  for (std::size_t left = 0; left < size; ++left) {
    if (limbs_[left] == 0) {
      continue;
    }
    std::uint64_t carry = 0;
    for (std::size_t right = 0; right < size; ++right) {
      const std::uint64_t product = std::uint64_t{limbs_[left]} * other.limbs_[right] + carry;
      if (left + right >= size) {
        if (product != 0) {
          too_wide();
        }
        continue;
      }
      const std::uint64_t total = product + result.limbs_[left + right];
      result.limbs_[left + right] = low_half(total);
      carry = high_half(total);
    }
    if (carry != 0) {
      too_wide();
    }
  }
  return result;
}

Whole Whole::times_power_of_ten(int power) const {
  constexpr std::uint64_t billion = 1'000'000'000;
  Whole result = *this;
  for (; power >= 9; power -= 9) {
    result = result.times(Whole(billion));
  }
  std::uint64_t rest = 1;
  for (; power > 0; --power) {
    rest *= 10;
  }
  return rest == 1 ? result : result.times(Whole(rest));
}

std::size_t Whole::bits() const noexcept {
  for (std::size_t index = size; index-- > 0;) {
    if (limbs_[index] != 0) {
      return index * 32 + static_cast<std::size_t>(std::bit_width(limbs_[index]));
    }
  }
  return 0;
}

Whole Whole::doubled() const noexcept {
  Whole result;
  std::uint32_t carry = 0;
  for (std::size_t index = 0; index < size; ++index) {
    result.limbs_[index] = (limbs_[index] << 1U) | carry;
    carry = limbs_[index] >> 31U;
  }
  return result;
}

std::pair<Whole, Whole> Whole::divided_by(const Whole &divisor) const noexcept {
  // Long division, one binary digit at a time.
  Whole quotient;
  Whole rest;
  for (std::size_t bit = bits(); bit-- > 0;) {
    rest = rest.doubled();
    rest.limbs_[0] |= (limbs_[bit / 32] >> (bit % 32)) & 1U;
    if (rest.compare(divisor) >= 0) {
      rest = rest.minus(divisor);
      quotient.limbs_[bit / 32] |= 1U << (bit % 32);
    }
  }
  return {quotient, rest};
}

std::pair<Whole, std::uint32_t> Whole::divided_by(std::uint32_t divisor) const noexcept {
  Whole quotient;
  std::uint64_t rest = 0;
  for (std::size_t index = size; index-- > 0;) {
    rest = (rest << 32U) | limbs_[index];
    quotient.limbs_[index] = low_half(rest / divisor);
    rest %= divisor;
  }
  return {quotient, low_half(rest)};
}

bool is_zero(const abi::Decimal &amount) noexcept {
  return amount.lo == 0 && amount.mid == 0 && amount.hi == 0;
}

bool is_positive(const abi::Decimal &amount) noexcept {
  return !is_negative(amount) && !is_zero(amount);
}

std::optional<abi::Decimal> make_amount(Whole whole, int places, bool negative) {
  if (whole.is_zero()) {
    // Every zero is the same amount, and none has a sign.
    places = std::min(places, abi::max_places);
    negative = false;
  }
  while (places > abi::max_places || (places > 0 && !whole.fits_amount())) {
    const auto [shorter, rest] = whole.divided_by(10U);
    if (rest != 0) {
      return std::nullopt;
    }
    whole = shorter;
    --places;
  }
  if (!whole.fits_amount()) {
    return std::nullopt;
  }
  const std::uint32_t flags =
      (static_cast<std::uint32_t>(places) << 16U) | (negative ? 0x8000'0000U : 0U);
  return abi::Decimal{flags, whole.limb(0), whole.limb(1), whole.limb(2)};
}

Aligned aligned(const abi::Decimal &left, const abi::Decimal &right) {
  const int places = std::max(places_of(left), places_of(right));
  return {Whole(left).times_power_of_ten(places - places_of(left)),
          Whole(right).times_power_of_ten(places - places_of(right)), places};
}

int compare(const abi::Decimal &left, const abi::Decimal &right) {
  const bool below = is_negative(left) && !is_zero(left);
  const bool other_below = is_negative(right) && !is_zero(right);
  if (below != other_below) {
    return below ? -1 : 1;
  }
  const auto both = aligned(left, right);
  const int order = both.left.compare(both.right);
  return below ? -order : order;
}

std::optional<abi::Decimal> sum(const abi::Decimal &left, const abi::Decimal &right) {
  const auto both = aligned(left, right);
  if (is_negative(left) == is_negative(right)) {
    return make_amount(both.left.plus(both.right), both.places, is_negative(left));
  }
  if (both.left.compare(both.right) >= 0) {
    return make_amount(both.left.minus(both.right), both.places, is_negative(left));
  }
  return make_amount(both.right.minus(both.left), both.places, is_negative(right));
}

std::optional<abi::Decimal> difference(const abi::Decimal &left, const abi::Decimal &right) {
  abi::Decimal opposite = right;
  opposite.flags ^= 0x8000'0000U;
  return sum(left, opposite);
}

std::optional<abi::Decimal> product(const abi::Decimal &left, const abi::Decimal &right) {
  return make_amount(Whole(left).times(Whole(right)), places_of(left) + places_of(right),
                     is_negative(left) != is_negative(right));
}

} // namespace neurotrader::detail
