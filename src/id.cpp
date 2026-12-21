// SPDX-FileCopyrightText: 2026 Sigmastone OÜ
// SPDX-License-Identifier: MPL-2.0

#include "neurotrader/id.hpp"

#include <stdexcept>

namespace neurotrader {

namespace {

constexpr std::size_t text_length = 36;

constexpr bool is_hyphen_at(std::size_t position) noexcept {
  return position == 8 || position == 13 || position == 18 || position == 23;
}

constexpr int hex_value(char digit) noexcept {
  if (digit >= '0' && digit <= '9') {
    return digit - '0';
  }
  if (digit >= 'a' && digit <= 'f') {
    return digit - 'a' + 10;
  }
  if (digit >= 'A' && digit <= 'F') {
    return digit - 'A' + 10;
  }
  return -1;
}

} // namespace

std::optional<Id> Id::try_parse(std::string_view text) noexcept {
  if (text.size() != text_length) {
    return std::nullopt;
  }
  abi::Id bytes{};
  std::size_t nibble = 0;
  for (std::size_t position = 0; position < text_length; ++position) {
    if (is_hyphen_at(position)) {
      if (text[position] != '-') {
        return std::nullopt;
      }
      continue;
    }
    const int value = hex_value(text[position]);
    if (value < 0) {
      return std::nullopt;
    }
    auto &byte = bytes[nibble / 2];
    byte = static_cast<std::uint8_t>(nibble % 2 == 0 ? value << 4 : byte | value);
    ++nibble;
  }
  return Id(bytes);
}

Id Id::parse(std::string_view text) {
  if (const auto id = try_parse(text)) {
    return *id;
  }
  throw std::invalid_argument("not a UUID: \"" + std::string(text) + "\"");
}

std::string Id::to_string() const {
  static constexpr char digits[] = "0123456789abcdef";
  std::string text;
  text.reserve(text_length);
  for (std::size_t index = 0; index < bytes_.size(); ++index) {
    if (index == 4 || index == 6 || index == 8 || index == 10) {
      text.push_back('-');
    }
    text.push_back(digits[bytes_[index] >> 4]);
    text.push_back(digits[bytes_[index] & 0x0f]);
  }
  return text;
}

} // namespace neurotrader
