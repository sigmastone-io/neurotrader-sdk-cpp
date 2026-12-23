// SPDX-FileCopyrightText: 2026 Sigmastone OÜ
// SPDX-License-Identifier: MPL-2.0

#include "neurotrader/decimal.hpp"

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <cstdint>
#include <limits>
#include <system_error>

#include <boost/decimal/bid_conversion.hpp>

#include "convert.hpp"
#include "exact.hpp"

namespace neurotrader {

namespace detail {

namespace {

// A finite decimal as it is stored: a whole number and a power of ten.
struct Stored {
  Whole whole;
  int exponent;
  bool negative;
};

// Empty for an infinity and for what is not a number.
std::optional<Stored> stored(const Decimal &value) noexcept {
  // The binary form of IEEE 754: the sign, 14 bits of exponent and 113 of the whole number. The
  // two highest bits of the exponent are both set in what is not finite, and in a second form
  // that no value of 34 digits needs.
  constexpr int bias = 6176;
  const auto bits = boost::decimal::to_bid(value);
  if (((bits.high >> 61U) & 3U) == 3U) {
    return std::nullopt;
  }
  return Stored{Whole(bits.high & 0x0001'FFFF'FFFF'FFFFU, bits.low),
                static_cast<int>((bits.high >> 49U) & 0x3FFFU) - bias, (bits.high >> 63U) != 0};
}

std::optional<abi::Decimal> try_amount(const Decimal &value) {
  const auto parts = stored(value);
  if (!parts) {
    return std::nullopt;
  }
  Whole whole = parts->whole;
  int exponent = whole.is_zero() ? std::min(parts->exponent, 0) : parts->exponent;
  for (; exponent > 0; --exponent) {
    if (!whole.fits_amount()) {
      return std::nullopt;
    }
    whole = whole.times(Whole(10));
  }
  return make_amount(whole, -exponent, parts->negative);
}

// The digits of a whole number, without a sign.
std::string digits_of(Whole whole) {
  std::string digits;
  do {
    const auto [shorter, last] = whole.divided_by(10U);
    digits += static_cast<char>('0' + last);
    whole = shorter;
  } while (!whole.is_zero());
  std::reverse(digits.begin(), digits.end());
  return digits;
}

std::string plain(const Stored &parts) {
  std::string text = digits_of(parts.whole);
  int places = -parts.exponent;
  if (parts.whole.is_zero()) {
    places = std::clamp(places, 0, abi::max_places);
  }
  // The result of a calculation can carry zeros that say nothing, up to 34 digits.
  while (places > abi::max_places && text.size() > 1 && text.back() == '0') {
    text.pop_back();
    --places;
  }
  if (places < 0) {
    text.append(static_cast<std::size_t>(-places), '0');
  } else if (places > 0) {
    const auto after = static_cast<std::size_t>(places);
    if (text.size() <= after) {
      text.insert(0, after + 1 - text.size(), '0');
    }
    text.insert(text.size() - after, 1, '.');
  }
  return parts.negative && !parts.whole.is_zero() ? "-" + text : text;
}

Decimal fitting(const std::optional<abi::Decimal> &made) {
  if (!made) {
    throw std::overflow_error("the result does not fit in an amount");
  }
  return decimal_of(*made);
}

} // namespace

abi::Decimal amount_of(std::string_view name, const Decimal &value) {
  const auto made = try_amount(value);
  if (!made) {
    throw std::invalid_argument(
        std::string(name) + " does not fit in an amount, which has at most 28 decimal places and " +
        "28 digits: " + to_string(value) +
        ". The rules of the instrument round it, as in rules.floor_quantity(...)");
  }
  return *made;
}

Decimal decimal_of(const abi::Decimal &amount) noexcept {
  const boost::int128::uint128_t whole{amount.hi, (std::uint64_t{amount.mid} << 32U) | amount.lo};
  return Decimal(whole, -places_of(amount),
                 is_negative(amount) && !is_zero(amount)
                     ? boost::decimal::construction_sign::negative
                     : boost::decimal::construction_sign::positive);
}

Decimal decimal_of(const abi::Decimal &amount, const char *field) {
  if ((amount.flags & 0x7F00'FFFFU) != 0 || places_of(amount) > abi::max_places) {
    throw RecordError(std::string("the ") + field + " of a record is not an amount");
  }
  return decimal_of(amount);
}

std::optional<abi::Decimal> amount_from_f64(double value) {
  if (!std::isfinite(value)) {
    return std::nullopt;
  }
  // The scientific form is one digit, the others after a point, and the exponent. It has the
  // fewest digits that read back as the value.
  std::array<char, 32> text{};
  const auto written =
      std::to_chars(text.data(), text.data() + text.size(), value, std::chars_format::scientific);
  std::uint64_t whole = 0;
  int places = 0;
  bool after_point = false;
  const char *at = text.data();
  for (; at != written.ptr && *at != 'e'; ++at) {
    if (*at == '.') {
      after_point = true;
    } else if (*at != '-') {
      whole = whole * 10 + static_cast<std::uint64_t>(*at - '0');
      places += after_point ? 1 : 0;
    }
  }
  if (whole == 0) {
    return abi::Decimal{};
  }
  // Past the letter, and past a plus, which `from_chars` does not read.
  at += at[1] == '+' ? 2 : 1;
  int exponent = 0;
  std::from_chars(at, written.ptr, exponent);
  places -= exponent;
  Whole scaled(whole);
  if (places < 0) {
    if (places < -abi::max_places) {
      return std::nullopt;
    }
    scaled = scaled.times_power_of_ten(-places);
    places = 0;
  }
  return make_amount(scaled, places, value < 0.0);
}

abi::Decimal amount_from_text(std::string_view text) {
  const auto refuse = [&]() -> std::invalid_argument {
    return std::invalid_argument("not an amount: \"" + std::string(text.substr(0, 80)) + "\"");
  };
  const bool negative = !text.empty() && text.front() == '-';
  const std::string_view digits = text.substr(negative ? 1 : 0);
  const auto point = digits.find('.');
  // A digit on both sides of a point, and a text that no calculation here is too narrow for.
  if (digits.empty() || digits.size() > 90 || point == 0 || point == digits.size() - 1) {
    throw refuse();
  }
  Whole whole;
  int places = 0;
  for (std::size_t at = 0; at < digits.size(); ++at) {
    if (at == point) {
      continue;
    }
    if (digits[at] < '0' || digits[at] > '9') {
      throw refuse();
    }
    whole = whole.times(Whole(10)).plus(Whole(static_cast<std::uint64_t>(digits[at] - '0')));
    places += at > point ? 1 : 0;
  }
  const auto made = make_amount(whole, places, negative);
  if (!made) {
    throw refuse();
  }
  return *made;
}

std::string text_of(const abi::Decimal &amount) {
  return plain({Whole(amount), -places_of(amount), is_negative(amount)});
}

Decimal add(const Decimal &left, const Decimal &right) {
  return fitting(sum(amount_of("an amount", left), amount_of("an amount", right)));
}

Decimal subtract(const Decimal &left, const Decimal &right) {
  return fitting(difference(amount_of("an amount", left), amount_of("an amount", right)));
}

Decimal multiply(const Decimal &left, const Decimal &right) {
  return fitting(product(amount_of("an amount", left), amount_of("an amount", right)));
}

} // namespace detail

Decimal from_f64(double value) {
  const auto amount = detail::amount_from_f64(value);
  if (!amount) {
    std::array<char, 32> text{};
    const auto written = std::to_chars(text.data(), text.data() + text.size(), value);
    throw std::invalid_argument(std::string(text.data(), written.ptr) +
                                " has no decimal form that fits in an amount");
  }
  return detail::decimal_of(*amount);
}

double to_f64(const Decimal &value) {
  const auto parts = detail::stored(value);
  if (!parts) {
    return static_cast<double>(value);
  }
  // Read from text, because that is rounded once, to the nearest.
  const std::string text = (parts->negative ? "-" : "") + detail::digits_of(parts->whole) + "e" +
                           std::to_string(parts->exponent);
  double nearest = 0.0;
  const auto read = std::from_chars(text.data(), text.data() + text.size(), nearest);
  if (read.ec == std::errc::result_out_of_range) {
    const double beyond = parts->exponent > 0 ? std::numeric_limits<double>::infinity() : 0.0;
    return parts->negative ? -beyond : beyond;
  }
  return nearest;
}

std::string to_string(const Decimal &value) {
  if (const auto parts = detail::stored(value)) {
    return detail::plain(*parts);
  }
  if (isnan(value)) {
    return "nan";
  }
  return value < Decimal(0) ? "-inf" : "inf";
}

} // namespace neurotrader
