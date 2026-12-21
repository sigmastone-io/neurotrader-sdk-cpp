// SPDX-FileCopyrightText: 2026 Sigmastone OÜ
// SPDX-License-Identifier: MPL-2.0

// The id of a ticker, an asset, an order or an algorithm: a UUID.

#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <string_view>

#include "neurotrader/abi/record.hpp"

namespace neurotrader {

class Id {
public:
  // The all-zero id, which names nothing.
  constexpr Id() noexcept = default;
  constexpr explicit Id(const abi::Id &bytes) noexcept : bytes_(bytes) {}

  // Reads the text form, such as "10000000-0000-4000-8000-000000000001". Throws
  // `std::invalid_argument` for anything else.
  static Id parse(std::string_view text);

  // The same, with an empty answer in place of an exception.
  static std::optional<Id> try_parse(std::string_view text) noexcept;

  // The text form, in lower case.
  std::string to_string() const;

  constexpr const abi::Id &bytes() const noexcept { return bytes_; }
  constexpr bool is_nil() const noexcept { return bytes_ == abi::no_id; }

  // Ids order as their bytes do, which is the order the engine sorts its arrays in.
  friend constexpr bool operator==(const Id &, const Id &) noexcept = default;
  friend constexpr bool operator<(const Id &left, const Id &right) noexcept {
    return left.bytes_ < right.bytes_;
  }

private:
  abi::Id bytes_{};
};

} // namespace neurotrader

template <> struct std::hash<neurotrader::Id> {
  std::size_t operator()(const neurotrader::Id &id) const noexcept {
    // FNV-1a over the 16 bytes.
    std::uint64_t hash = 0xcbf29ce484222325ULL;
    for (const auto byte : id.bytes()) {
      hash = (hash ^ byte) * 0x100000001b3ULL;
    }
    return static_cast<std::size_t>(hash);
  }
};
