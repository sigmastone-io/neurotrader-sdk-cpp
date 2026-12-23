// SPDX-FileCopyrightText: 2026 Sigmastone OÜ
// SPDX-License-Identifier: MPL-2.0

// What the SDK needs of the decimal type it uses, held on every compiler it supports.
//
// The type is `boost::decimal::decimal128_t`, which the SDK carries unchanged. Its authors test
// it with GCC, Clang and Visual C++, not with Apple's Clang.

#include <array>
#include <charconv>
#include <cstdint>
#include <string_view>
#include <system_error>
#include <type_traits>

#include <doctest/doctest.h>

#include <boost/decimal.hpp>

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
