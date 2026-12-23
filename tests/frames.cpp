// SPDX-FileCopyrightText: 2026 Sigmastone OÜ
// SPDX-License-Identifier: MPL-2.0

// The layouts, held to the frames that the Rust SDK recorded (`tests/frames/`).
//
// Each test goes both ways. It builds the records from the values in the JSON and expects the
// encoder to write the recorded bytes, and it decodes the recorded bytes and expects the
// records that the JSON describes. Records are compared as bytes, so a field at a wrong
// offset, a wrong padding and a lost decimal place all fail.

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <iterator>
#include <limits>
#include <span>
#include <string>
#include <vector>

#include <doctest/doctest.h>

#include "neurotrader/abi/frame.hpp"
#include "neurotrader/abi/record.hpp"
#include "neurotrader/json.hpp"

#include "convert.hpp"

namespace {

using nlohmann::json;
using namespace neurotrader;

std::string frames_path(const std::string &name) {
  return std::string(NEUROTRADER_SDK_FRAMES_DIR) + "/" + name;
}

json load_json(const std::string &name) {
  std::ifstream file(frames_path(name));
  REQUIRE_MESSAGE(file.is_open(), "cannot open " << frames_path(name));
  return json::parse(file);
}

abi::AlignedBuffer load_frame(const std::string &name) {
  std::ifstream file(frames_path(name), std::ios::binary);
  REQUIRE_MESSAGE(file.is_open(), "cannot open " << frames_path(name));
  const std::vector<char> content{std::istreambuf_iterator<char>(file),
                                  std::istreambuf_iterator<char>()};
  abi::AlignedBuffer buffer(content.size());
  std::memcpy(buffer.bytes().data(), content.data(), content.size());
  return buffer;
}

// A number, or one of the three strings that stand for what JSON has no word for.
double number(const json &value) {
  if (value.is_string()) {
    const auto word = value.get<std::string>();
    if (word == "NaN") {
      return std::numeric_limits<double>::quiet_NaN();
    }
    if (word == "Infinity") {
      return std::numeric_limits<double>::infinity();
    }
    REQUIRE(word == "-Infinity");
    return -std::numeric_limits<double>::infinity();
  }
  return value.get<double>();
}

// An exact amount from its text, or none from `null`.
abi::Decimal amount(const json &value) {
  return value.is_null() ? abi::absent : detail::amount_from_text(value.get<std::string>());
}

std::uint8_t hex_digit(char digit) {
  if (digit >= '0' && digit <= '9') {
    return static_cast<std::uint8_t>(digit - '0');
  }
  REQUIRE((digit >= 'a' && digit <= 'f'));
  return static_cast<std::uint8_t>(digit - 'a' + 10);
}

// A UUID from its text, or the all-zero id from `null`.
abi::Id id(const json &value) {
  if (value.is_null()) {
    return abi::no_id;
  }
  const auto text = value.get<std::string>();
  REQUIRE(text.size() == 36);
  abi::Id bytes{};
  std::size_t at = 0;
  for (std::size_t index = 0; index < text.size(); ++index) {
    if (text[index] == '-') {
      continue;
    }
    const auto high = hex_digit(text[index]);
    const auto low = hex_digit(text[++index]);
    bytes[at++] = static_cast<std::uint8_t>(high << 4 | low);
  }
  REQUIRE(at == bytes.size());
  return bytes;
}

abi::Candle candle(const json &value) {
  abi::Candle record{};
  record.ticker = id(value.at("ticker"));
  record.open_time_us = value.at("open_time_us").get<std::int64_t>();
  record.close_time_us = value.at("close_time_us").get<std::int64_t>();
  record.open = amount(value.at("open"));
  record.open_f64 = number(value.at("open_f64"));
  record.high = amount(value.at("high"));
  record.high_f64 = number(value.at("high_f64"));
  record.low = amount(value.at("low"));
  record.low_f64 = number(value.at("low_f64"));
  record.close = amount(value.at("close"));
  record.close_f64 = number(value.at("close_f64"));
  record.volume = number(value.at("volume"));
  record.quote_asset_volume = number(value.at("quote_asset_volume"));
  record.taker_buy_base_asset_volume = number(value.at("taker_buy_base_asset_volume"));
  record.taker_buy_quote_asset_volume = number(value.at("taker_buy_quote_asset_volume"));
  record.number_of_trades = value.at("number_of_trades").get<std::uint64_t>();
  return record;
}

abi::Holding holding(const json &value) {
  abi::Holding record{};
  record.asset = id(value.at("asset"));
  record.free = amount(value.at("free"));
  record.frozen = amount(value.at("frozen"));
  return record;
}

abi::OrderView order(const json &value) {
  abi::OrderView record{};
  record.id = id(value.at("id"));
  record.parent = id(value.at("parent"));
  record.oco_group = id(value.at("oco_group"));
  record.ticker = id(value.at("ticker"));
  record.quantity = amount(value.at("quantity"));
  record.trigger_price = amount(value.at("trigger_price"));
  record.limit_price = amount(value.at("limit_price"));
  record.filled_quantity = amount(value.at("filled_quantity"));
  record.filled_notional = amount(value.at("filled_notional"));
  record.fees = amount(value.at("fees"));
  record.created_us = value.at("created_us").get<std::int64_t>();
  record.updated_us = value.at("updated_us").get<std::int64_t>();
  record.tif_expiry_us = value.at("tif_expiry_us").get<std::int64_t>();
  record.side = value.at("side").get<std::uint8_t>();
  record.order_type = value.at("order_type").get<std::uint8_t>();
  record.status = value.at("status").get<std::uint8_t>();
  record.time_in_force = value.at("time_in_force").get<std::uint8_t>();
  record.leverage = number(value.at("leverage"));
  return record;
}

abi::Account account(const json &value) {
  abi::Account record{};
  record.assets = amount(value.at("assets"));
  record.liabilities = amount(value.at("liabilities"));
  record.equity = amount(value.at("equity"));
  record.margin_level = number(value.at("margin_level"));
  record.margin_call_level = number(value.at("margin_call_level"));
  record.normal_level = number(value.at("normal_level"));
  record.liquidation_level = number(value.at("liquidation_level"));
  const auto &levels = value.at("leverage_levels");
  REQUIRE(levels.size() <= abi::max_leverage_levels);
  for (std::size_t index = 0; index < levels.size(); ++index) {
    record.leverage_levels[index] = number(levels[index]);
  }
  record.level_count = static_cast<std::uint32_t>(levels.size());
  record.margin_call = value.at("margin_call").get<std::uint8_t>();
  record.margin_account = value.at("margin_account").get<std::uint8_t>();
  record.liquidated = value.at("liquidated").get<std::uint8_t>();
  record.has_settlement = value.at("has_settlement").get<std::uint8_t>();
  record.settled_cash = amount(value.at("settled_cash"));
  record.unsettled_cash = amount(value.at("unsettled_cash"));
  return record;
}

abi::Liability liability(const json &value) {
  abi::Liability record{};
  record.asset = id(value.at("asset"));
  record.borrowed = amount(value.at("borrowed"));
  record.interest = amount(value.at("interest"));
  return record;
}

abi::Action action(const json &value) {
  abi::Action record{};
  record.order_id = id(value.at("order_id"));
  record.oco_group = id(value.at("oco_group"));
  record.ticker = id(value.at("ticker"));
  record.quantity = amount(value.at("quantity"));
  record.trigger_price = amount(value.at("trigger_price"));
  record.limit_price = amount(value.at("limit_price"));
  record.tif_expiry_us = value.at("tif_expiry_us").get<std::int64_t>();
  record.kind = value.at("kind").get<std::uint8_t>();
  record.side = value.at("side").get<std::uint8_t>();
  record.order_type = value.at("order_type").get<std::uint8_t>();
  record.time_in_force = value.at("time_in_force").get<std::uint8_t>();
  record.leverage = number(value.at("leverage"));
  return record;
}

abi::Fill fill(const json &value) {
  abi::Fill record{};
  record.order = id(value.at("order"));
  record.parent = id(value.at("parent"));
  record.ticker = id(value.at("ticker"));
  record.fee_asset = id(value.at("fee_asset"));
  record.price = amount(value.at("price"));
  record.quantity = amount(value.at("quantity"));
  record.fee = amount(value.at("fee"));
  record.time_us = value.at("time_us").get<std::int64_t>();
  record.side = value.at("side").get<std::uint8_t>();
  return record;
}

template <class Record, class Build> std::vector<Record> all(const json &values, Build build) {
  std::vector<Record> records;
  for (const auto &value : values) {
    records.push_back(build(value));
  }
  return records;
}

std::vector<double> numbers(const json &values) { return all<double>(values, number); }

template <class T> bool same_bytes(std::span<const T> left, std::span<const T> right) {
  return left.size() == right.size() &&
         (left.empty() || std::memcmp(left.data(), right.data(), left.size_bytes()) == 0);
}

template <class T> bool same_bytes(std::span<const T> left, const std::vector<T> &right) {
  return same_bytes(left, std::span<const T>(right));
}

bool same_bytes(std::span<const std::byte> left, std::span<const std::byte> right) {
  return same_bytes<std::byte>(left, right);
}

// What a recorded request says, as the records it is made of.
struct Described {
  std::vector<abi::Candle> candles;
  std::vector<abi::Holding> holdings;
  std::vector<abi::OrderView> orders;
  abi::Account account;
  std::vector<abi::Liability> liabilities;
  std::vector<double> indicators;

  explicit Described(const json &value)
      : candles(all<abi::Candle>(value.at("candles"), candle)),
        holdings(all<abi::Holding>(value.at("holdings"), holding)),
        orders(all<abi::OrderView>(value.at("orders"), order)),
        account(::account(value.at("account"))),
        liabilities(all<abi::Liability>(value.at("liabilities"), liability)),
        indicators(numbers(value.at("indicators"))) {}

  abi::AlignedBuffer encode() const {
    const auto length =
        abi::request_len(candles.size(), holdings.size(), orders.size(), liabilities.size());
    abi::AlignedBuffer buffer(length + indicators.size() * sizeof(double));
    const auto written =
        abi::encode_request(candles, holdings, orders, account, liabilities, buffer.bytes());
    CHECK(written == length);
    CHECK(abi::append_indicators(written, indicators, buffer.bytes()) == buffer.size());
    return buffer;
  }
};

void check_request(const std::string &name) {
  const Described described(load_json(name + ".json"));
  const auto recorded = load_frame(name + ".bin");

  CHECK(same_bytes(described.encode().bytes(), recorded.bytes()));

  const auto request = abi::decode_request(recorded.bytes());
  CHECK(same_bytes(request.candles, described.candles));
  CHECK(same_bytes(request.holdings, described.holdings));
  CHECK(same_bytes(request.orders, described.orders));
  REQUIRE(request.account != nullptr);
  CHECK(std::memcmp(request.account, &described.account, sizeof(abi::Account)) == 0);
  CHECK(same_bytes(request.liabilities, described.liabilities));
  CHECK(same_bytes(request.indicators, described.indicators));
}

} // namespace

TEST_CASE("a request with every array is the recorded frame") {
  check_request("step_request");

  // Three values a reader is likely to get wrong, named, so that a failure above has a
  // second and plainer witness.
  const auto recorded = load_frame("step_request.bin");
  const auto request = abi::decode_request(recorded.bytes());
  REQUIRE(request.candles.size() == 2);
  CHECK(request.candles[1].number_of_trades == 7);
  REQUIRE(request.orders.size() == 1);
  CHECK(request.orders[0].time_in_force == abi::tag::tif_gtd);
  REQUIRE(request.indicators.size() == 3);
  CHECK(std::isnan(request.indicators[1]));
}

TEST_CASE("a request with nothing in it is the recorded frame") {
  check_request("step_request_empty");

  const auto recorded = load_frame("step_request_empty.bin");
  const auto request = abi::decode_request(recorded.bytes());
  CHECK(request.candles.empty());
  CHECK(request.indicators.empty());
  REQUIRE(request.account != nullptr);
  CHECK(request.account->margin_account == 0);
  CHECK(std::isinf(request.account->margin_level));
}

TEST_CASE("a reply is the recorded frame") {
  const auto described = load_json("step_reply.json");
  const auto actions = all<abi::Action>(described.at("actions"), action);
  const auto recorded = load_frame("step_reply.bin");

  abi::AlignedBuffer buffer(abi::reply_len(actions.size(), 0));
  CHECK(abi::encode_reply(actions, {}, buffer.bytes()) == buffer.size());
  CHECK(same_bytes(buffer.bytes(), recorded.bytes()));

  const auto reply = abi::decode_reply(recorded.bytes());
  CHECK(same_bytes(reply.actions, actions));
  CHECK(reply.indicators.empty());
}

TEST_CASE("a reply carries its indicator values after its actions") {
  const std::vector<abi::Action> actions(2);
  const std::vector<double> indicators{1.5, std::numeric_limits<double>::quiet_NaN(), -2.25};

  abi::AlignedBuffer buffer(abi::reply_len(actions.size(), indicators.size()));
  CHECK(abi::encode_reply(actions, indicators, buffer.bytes()) == buffer.size());

  const auto reply = abi::decode_reply(buffer.bytes());
  CHECK(reply.actions.size() == 2);
  CHECK(same_bytes(reply.indicators, indicators));
}

TEST_CASE("a report of fills is the recorded frame") {
  const auto described = load_json("fills.json");
  const auto fills = all<abi::Fill>(described.at("fills"), fill);
  const auto recorded = load_frame("fills.bin");

  abi::AlignedBuffer buffer(abi::fills_len(fills.size()));
  CHECK(abi::encode_fills(fills, buffer.bytes()) == buffer.size());
  CHECK(same_bytes(buffer.bytes(), recorded.bytes()));

  CHECK(same_bytes(abi::decode_fills(recorded.bytes()), fills));
}

TEST_CASE("the recorded amounts read as the decimals they are") {
  const auto recorded = load_frame("step_request.bin");
  const auto request = abi::decode_request(recorded.bytes());
  const auto candle = detail::candle_of(request.candles[0]);
  CHECK(to_string(candle.open) == "100.50");
  CHECK(candle.open == Decimal("100.5"));
  CHECK(candle.open_f64 == 100.5);
  CHECK(to_string(detail::holding_of(request.holdings[0]).free) == "1000.50000000");
  CHECK(to_string(detail::holding_of(request.holdings[1]).free) == "1234567890.123456789012345678");
}

TEST_CASE("a buffer that cannot be read is refused") {
  using Kind = abi::FrameError::Kind;
  const auto recorded = load_frame("step_request.bin");
  const auto bytes = recorded.bytes();

  const auto refusal = [](std::span<const std::byte> input) {
    try {
      abi::decode_request(input);
    } catch (const abi::FrameError &error) {
      return error;
    }
    FAIL("the buffer was accepted");
    return abi::FrameError(Kind::misaligned, 0, 0);
  };

  SUBCASE("misaligned") { CHECK(refusal(bytes.subspan(1)).kind() == Kind::misaligned); }

  SUBCASE("shorter than a header") {
    const auto error = refusal(bytes.first(8));
    CHECK(error.kind() == Kind::length_mismatch);
    CHECK(error.expected() == sizeof(abi::StepRequestHeader));
    CHECK(error.actual() == 8);
  }

  SUBCASE("shorter than its arrays") {
    const auto error = refusal(bytes.first(sizeof(abi::StepRequestHeader) + sizeof(abi::Candle)));
    CHECK(error.kind() == Kind::length_mismatch);
    CHECK(error.expected() == abi::request_len(2, 2, 1, 1));
  }

  SUBCASE("ends with its arrays, before the account") {
    const auto arrays = abi::request_len(2, 2, 1, 0) - sizeof(abi::Account);
    const auto error = refusal(bytes.first(arrays));
    CHECK(error.kind() == Kind::length_mismatch);
    CHECK(error.expected() == abi::request_len(2, 2, 1, 1));
  }

  SUBCASE("ends inside its liabilities") {
    const auto error = refusal(bytes.first(abi::request_len(2, 2, 1, 0) + 8));
    CHECK(error.kind() == Kind::length_mismatch);
    CHECK(error.expected() == abi::request_len(2, 2, 1, 1));
  }

  SUBCASE("ends inside an indicator value") {
    // The words of the buffer are whole, so four more bytes than the frame are there to read.
    abi::AlignedBuffer longer(abi::request_len(0, 0, 0, 0) + 4);
    const abi::Account spot{};
    abi::encode_request({}, {}, {}, spot, {}, longer.bytes());
    const auto error = refusal(longer.bytes());
    CHECK(error.kind() == Kind::length_mismatch);
    CHECK(error.expected() == abi::request_len(0, 0, 0, 0) + 8);
  }

  SUBCASE("a reply and a report of fills are held to their headers too") {
    const auto reply = load_frame("step_reply.bin");
    CHECK_THROWS_AS(abi::decode_reply(reply.bytes().first(reply.size() - 8)), abi::FrameError);
    const auto fills = load_frame("fills.bin");
    CHECK_THROWS_AS(abi::decode_fills(fills.bytes().first(fills.size() - 8)), abi::FrameError);
  }

  SUBCASE("an encoder refuses a buffer that is too small") {
    abi::AlignedBuffer small(abi::reply_len(1, 0) - 8);
    const std::vector<abi::Action> actions(1);
    CHECK_THROWS_AS(abi::encode_reply(actions, {}, small.bytes()), abi::FrameError);
  }
}
