// SPDX-FileCopyrightText: 2026 Sigmastone OÜ
// SPDX-License-Identifier: MPL-2.0

// What the SDK needs of the decimal type it uses, held on every compiler it supports.
//
// The type is `boost::decimal::decimal128_t`, which the SDK carries unchanged. Its authors test
// it with GCC, Clang and Visual C++, not with Apple's Clang.

#include <array>
#include <charconv>
#include <cmath>
#include <cstdint>
#include <limits>
#include <random>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>
#include <type_traits>

#include <doctest/doctest.h>

#include <boost/decimal.hpp>

#include "neurotrader/decimal.hpp"

#include "convert.hpp"
#include "exact.hpp"

namespace {

using boost::decimal::decimal128_t;
using boost::int128::uint128_t;

struct Parts {
  std::uint64_t high;
  std::uint64_t low;
  int exponent;
  bool negative;

  uint128_t whole() const { return {high, low}; }
};

// The whole number and the exponent as they are stored, from the binary form of IEEE 754.
Parts parts(const decimal128_t value) {
  const auto bits = boost::decimal::to_bid(value);
  constexpr int bias = 6176;
  constexpr auto whole_mask = std::uint64_t{0x0001'FFFF'FFFF'FFFF};
  return {bits.high & whole_mask, bits.low, static_cast<int>((bits.high >> 49U) & 0x3FFFU) - bias,
          (bits.high >> 63U) != 0};
}

} // namespace

TEST_CASE("a decimal is a whole number and an exponent, and gives both back") {
  static_assert(std::is_trivially_copyable_v<decimal128_t>);
  static_assert(sizeof(decimal128_t) == 16);

  const auto price = parts(decimal128_t{5'060'000U, -2});
  CHECK(price.whole() == uint128_t{5'060'000U});
  CHECK(price.exponent == -2);
  CHECK_FALSE(price.negative);

  const auto zero = parts(decimal128_t{0U, -8});
  CHECK(zero.whole() == uint128_t{0U});
  CHECK(zero.exponent == -8);

  // The largest amount of a record: 96 bits, 28 places.
  const uint128_t largest{0xFFFF'FFFFU, 0xFFFF'FFFF'FFFF'FFFFU};
  const auto wide = parts(decimal128_t{largest, -28, boost::decimal::construction_sign::negative});
  CHECK(wide.whole() == largest);
  CHECK(wide.exponent == -28);
  CHECK(wide.negative);
}

TEST_CASE("a multiplication that fits is exact") {
  const decimal128_t quantity{29U, -5};
  const decimal128_t price{5'060'000U, -2};
  CHECK(quantity * price == decimal128_t{14'674U, -3});
  CHECK(decimal128_t{1U, -1} + decimal128_t{2U, -1} == decimal128_t{3U, -1});
}

TEST_CASE("the standard library writes and reads the shortest text of a double") {
  std::array<char, 32> text{};
  const auto written =
      std::to_chars(text.data(), text.data() + text.size(), 0.1, std::chars_format::scientific);
  REQUIRE(written.ec == std::errc{});
  CHECK(std::string_view(text.data(), written.ptr) == "1e-01");

  constexpr std::string_view source = "50599.99999999999";
  double value = 0.0;
  const auto read = std::from_chars(source.data(), source.data() + source.size(), value);
  CHECK(read.ec == std::errc{});
  CHECK(value == 50599.99999999999);
}

namespace nt = neurotrader;
using nt::Decimal;

TEST_CASE("a double gives the shortest decimal that reads back as it") {
  CHECK(nt::to_string(nt::from_f64(0.1)) == "0.1");
  CHECK(nt::to_string(nt::from_f64(-0.00029)) == "-0.00029");
  CHECK(nt::to_string(nt::from_f64(50599.99999999999)) == "50599.99999999999");
  CHECK(nt::to_string(nt::from_f64(0.1 + 0.2)) == "0.30000000000000004");
  CHECK(nt::to_string(nt::from_f64(50600.0)) == "50600");
  CHECK(nt::to_string(nt::from_f64(1e22)) == "10000000000000000000000");
  CHECK(nt::to_string(nt::from_f64(1e-28)) == "0.0000000000000000000000000001");
  CHECK(nt::to_string(nt::from_f64(-0.0)) == "0");
  for (const double value :
       {1e-29, 1e29, 1.5e-28, std::numeric_limits<double>::infinity(),
        std::numeric_limits<double>::quiet_NaN(), std::numeric_limits<double>::max(),
        std::numeric_limits<double>::denorm_min()}) {
    CHECK_THROWS_AS(nt::from_f64(value), std::invalid_argument);
  }
}

TEST_CASE("a decimal gives the nearest double") {
  CHECK(nt::to_f64(Decimal("0.1")) == 0.1);
  CHECK(nt::to_f64(Decimal("-50600.00")) == -50600.0);
  CHECK(nt::to_f64(Decimal("1234567890.123456789012345678")) == 1234567890.123456789012345678);
  CHECK(nt::to_f64(Decimal("79228162514264337593543950335")) == 79228162514264337593543950335.0);
  CHECK(nt::to_f64(Decimal(1) / Decimal(3)) == 1.0 / 3.0);
  CHECK(nt::to_f64(Decimal(0)) == 0.0);
}

TEST_CASE("a decimal of up to 15 digits comes back from its double unchanged") {
  std::mt19937_64 random(20261223);
  for (int round = 0; round < 20000; ++round) {
    const int digits = 1 + static_cast<int>(random() % 15);
    std::uint64_t limit = 1;
    for (int digit = 0; digit < digits; ++digit) {
      limit *= 10;
    }
    const auto whole = static_cast<std::int64_t>(random() % limit);
    const int places = static_cast<int>(random() % 13);
    const Decimal value(random() % 2 == 0 ? whole : -whole, -places);
    REQUIRE(nt::from_f64(nt::to_f64(value)) == value);
  }
  // And a double comes back from its decimal.
  for (int round = 0; round < 20000; ++round) {
    const double value = std::ldexp(static_cast<double>(random() >> 11U), -45);
    REQUIRE(nt::to_f64(nt::from_f64(value)) == value);
  }
}

TEST_CASE("the text of an amount keeps the places a venue wrote") {
  const auto again = [](const char *text) {
    return nt::detail::text_of(nt::detail::amount_from_text(text));
  };
  for (const char *text : {"50600.00", "50600", "0", "0.00", "-0.00029", "0.00000001",
                           "7.9228162514264337593543950335", "79228162514264337593543950335"}) {
    CHECK(again(text) == text);
  }
  CHECK(again("007.50") == "7.50");
  CHECK(again("-0.0") == "0.0");
  // Zeros at the end go only where the whole number or the places would not fit.
  CHECK(again("1.00000000000000000000000000000") == "1.0000000000000000000000000000");
  CHECK(again("50600.0000000000000000000000000000") == "50600.000000000000000000000000");
  for (const char *text :
       {"", "-", ".5", "5.", "1e2", "+1", " 1", "1 ", "1.2.3", "--1", "NaN", "1,5",
        "79228162514264337593543950336", "0.00000000000000000000000000001"}) {
    CHECK_THROWS_AS(nt::detail::amount_from_text(text), std::invalid_argument);
  }
}

TEST_CASE("the record form of an amount is the one of the boundary") {
  const auto record = nt::detail::amount_of("it", Decimal("-7.9228162514264337593543950335"));
  CHECK(record == nt::abi::Decimal{0x801C'0000U, 0xFFFF'FFFFU, 0xFFFF'FFFFU, 0xFFFF'FFFFU});
  CHECK(nt::detail::amount_of("it", Decimal("50600.00")) ==
        nt::abi::Decimal{0x0002'0000U, 5'060'000U, 0, 0});
  CHECK(nt::detail::amount_of("it", Decimal(506, 2)) == nt::abi::Decimal{0, 50'600U, 0, 0});
  CHECK(nt::detail::amount_of("it", -Decimal(0, -2)) == nt::abi::Decimal{0x0002'0000U, 0, 0, 0});
  CHECK_THROWS_AS(nt::detail::amount_of("it", std::numeric_limits<Decimal>::infinity()),
                  std::invalid_argument);
}

TEST_CASE("the operators of the type agree with whole numbers where they are exact") {
  std::mt19937_64 random(43);
  const auto amount = [&] {
    // Up to 48 bits and 12 places, so that a sum has at most 28 digits.
    const auto whole = static_cast<std::int64_t>(random() >> (16U + random() % 45U));
    return Decimal(random() % 3 == 0 ? -whole : whole, -static_cast<int>(random() % 13));
  };
  for (int round = 0; round < 20000; ++round) {
    const Decimal left = amount();
    const Decimal right = round % 4 == 0 ? left + Decimal(1, -12) : amount();
    const auto order = nt::detail::compare(nt::detail::amount_of("left", left),
                                           nt::detail::amount_of("right", right));
    REQUIRE((left < right) == (order < 0));
    REQUIRE((left == right) == (order == 0));
    REQUIRE((left >= right) == (order >= 0));
    REQUIRE(left + right == nt::detail::add(left, right));
    REQUIRE(left - right == nt::detail::subtract(left, right));
  }
}
