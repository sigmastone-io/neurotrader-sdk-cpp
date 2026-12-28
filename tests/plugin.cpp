// SPDX-FileCopyrightText: 2026 Sigmastone OÜ
// SPDX-License-Identifier: MPL-2.0

// The plugin boundary, through the six functions the engine calls.
//
// This program exports them as a plugin does, for the two algorithms below, and plays the
// engine: it sends what the engine sends, in the engine's encodings, and reads what comes
// back.

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <limits>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <doctest/doctest.h>

#include "neurotrader.hpp"

#include "convert.hpp"

namespace nt = neurotrader;
namespace abi = neurotrader::abi;
using nt::plugin::Method;
using nt::plugin::Status;

namespace {

const char *const btceur_id = "10000000-0000-4000-8000-000000000001";
const char *const btc_id = "20000000-0000-4000-8000-000000000001";
const char *const eur_id = "20000000-0000-4000-8000-000000000002";
const char *const probe_id = "30000000-0000-4000-8000-000000000001";
const char *const plain_id = "30000000-0000-4000-8000-000000000002";
const char *const filtered_id = "30000000-0000-4000-8000-000000000003";
const char *const eth_id = "20000000-0000-4000-8000-000000000003";

// Does what its `mode` says, so that each path through the boundary can be taken.
class Probe : public nt::Algorithm {
public:
  static nt::Definition definition() {
    return {
        .id = probe_id,
        .name = "Probe",
        .description = "Takes every path through the boundary.",
        .categories = {nt::Category::test, nt::Category::simple_baseline},
        .parameters = {nt::param("quantity", 1.0).range(0.1, 10.0),
                       nt::param("mode", "buy").choices({"buy", "throw", "stray", "many"})},
    };
  }

  explicit Probe(const nt::Parameters &parameters)
      : quantity_(nt::from_f64(parameters.get<double>("quantity"))),
        mode_(parameters.get<std::string>("mode")) {}

  void validate(std::span<const nt::Ticker> tickers) override {
    if (tickers.size() != 1) {
      throw nt::Refusal("Probe trades one ticker, not " + std::to_string(tickers.size()));
    }
  }

  std::vector<nt::Indicator> indicators() const override { return {nt::sma("fast", 3)}; }

  void setup(std::span<const nt::Ticker> tickers) override { ticker_ = tickers.front(); }

  std::vector<nt::Action> step(const nt::Step &step) override {
    ++steps_;
    last_draw_ = random()();
    if (mode_ == "throw") {
      throw std::runtime_error("boom at step " + std::to_string(step.number()));
    }
    if (mode_ == "stray") {
      nt::Ticker other = ticker_;
      other.id = nt::Id::parse(btc_id);
      return {nt::buy(other, nt::Decimal(1))};
    }
    if (mode_ == "many") {
      return std::vector<nt::Action>(40, nt::buy(ticker_, quantity_));
    }
    std::vector<nt::Action> actions;
    for (const auto &order : step.open_orders()) {
      actions.push_back(nt::cancel(order));
    }
    const auto fast = step.indicator("fast");
    const auto candle = step.candle(ticker_);
    if (fast && candle && candle->close_f64 > *fast) {
      // Everything the step was told goes into the order, where the test can read it.
      const nt::Decimal told = nt::Decimal(step.fills().size()) +
                               step.holding(ticker_.quote).free * nt::Decimal(1, -3) +
                               step.account().equity;
      actions.push_back(
          nt::buy(ticker_, quantity_ + told,
                  nt::limit(rules(ticker_).price(candle->close, nt::Rounding::down))));
    }
    return actions;
  }

  nt::Json store_state() const override { return {{"steps", steps_}, {"draw", last_draw_}}; }

  void restore_state(const nt::Json &state) override {
    steps_ = state.at("steps").get<int>();
    last_draw_ = state.at("draw").get<std::uint64_t>();
  }

private:
  nt::Decimal quantity_;
  std::string mode_;
  nt::Ticker ticker_;
  int steps_ = 0;
  std::uint64_t last_draw_ = 0;
};

// The least an algorithm can be: no parameters, no indicators, no state.
class Plain : public nt::Algorithm {
public:
  static nt::Definition definition() { return {.id = plain_id, .name = "Plain"}; }

  std::vector<nt::Action> step(const nt::Step &) override { return {}; }
};

// Takes two instruments, and remembers the order it was given them in.
class Filtered : public nt::Algorithm {
public:
  static nt::Definition definition() {
    return {.id = filtered_id,
            .name = "Filtered",
            .slots = {nt::slot("filter", nt::Role::signal).base(nt::asset(eth_id, "ETH", "Ether")),
                      nt::slot("traded").quote(nt::AssetClass::fiat)}};
  }

  void validate(std::span<const nt::Ticker> tickers) override { remember(tickers); }
  void setup(std::span<const nt::Ticker> tickers) override { remember(tickers); }
  std::vector<nt::Action> step(const nt::Step &) override { return {}; }
  nt::Json store_state() const override { return order_; }

private:
  void remember(std::span<const nt::Ticker> tickers) {
    order_.clear();
    for (const auto &ticker : tickers) {
      order_ += ticker.symbol + " ";
    }
  }

  std::string order_;
};

} // namespace

NEUROTRADER_EXPORT_ALGORITHMS(Probe, Plain, Filtered);

namespace {

struct Answer {
  std::int32_t status;
  std::string payload;
};

std::int32_t code(Status status) { return static_cast<std::int32_t>(status); }

Answer call(std::uint64_t handle, std::uint32_t method, std::span<const std::byte> input = {},
            std::size_t capacity = 1 << 16) {
  std::vector<std::uint8_t> out(capacity);
  std::size_t length = 0;
  const auto status =
      nt_instance_call(handle, method, reinterpret_cast<const std::uint8_t *>(input.data()),
                       input.size(), out.data(), out.size(), &length);
  if (length > capacity) {
    return {status, std::string(length, '?')};
  }
  return {status, std::string(reinterpret_cast<const char *>(out.data()), length)};
}

Answer call(std::uint64_t handle, Method method, std::string_view input = {}) {
  return call(handle, static_cast<std::uint32_t>(method), std::as_bytes(std::span(input)));
}

std::uint64_t make(const char *id, std::string_view parameters = {}, std::uint64_t seed = 7) {
  std::uint64_t handle = 0;
  const auto bytes = nt::Id::parse(id).bytes();
  const auto status =
      nt_instance_new(bytes.data(), reinterpret_cast<const std::uint8_t *>(parameters.data()),
                      parameters.size(), seed, &handle);
  REQUIRE(status == code(Status::ok));
  REQUIRE(handle != 0);
  return handle;
}

std::string tickers_json() {
  return nt::Json::array({{{"id", btceur_id},
                           {"symbol", "BTCEUR"},
                           {"base", btc_id},
                           {"quote", eur_id},
                           {"market", "binance"},
                           {"base_class", "crypto"},
                           {"quote_class", "fiat"}}})
      .dump();
}

std::string setup_json() {
  return nt::Json{
      {"tickers", nt::Json::parse(tickers_json())},
      {"rules", {{btceur_id, {{"price_tick", "0.05"}, {"notional_applies_to_market", false}}}}},
      {"series", {{{"column", "fast"}, {"name", "fast"}, {"ticker", nullptr}}}}}
      .dump();
}

// A step as the engine sends it: one candle, one holding, one open order, the account, and
// the value of the one declared series.
abi::AlignedBuffer step_request(double close, double fast, std::size_t indicators = 1) {
  abi::Candle candle{};
  candle.ticker = nt::Id::parse(btceur_id).bytes();
  candle.close = nt::detail::amount_of("close", nt::from_f64(close));
  candle.close_f64 = close;
  abi::Holding holding{};
  holding.asset = nt::Id::parse(eur_id).bytes();
  holding.free = {2U << 16U, 50000, 0, 0};
  abi::OrderView order{};
  order.id = nt::Id::parse("40000000-0000-4000-8000-000000000009").bytes();
  order.ticker = candle.ticker;
  order.trigger_price = order.limit_price = abi::absent;
  abi::Account account{};
  account.equity = {0, 2, 0, 0};
  account.margin_level = std::numeric_limits<double>::infinity();

  const std::vector<double> values(indicators, fast);
  abi::AlignedBuffer buffer(abi::request_len(1, 1, 1, 0) + values.size() * sizeof(double));
  const auto written =
      abi::encode_request({&candle, 1}, {&holding, 1}, {&order, 1}, account, {}, buffer.bytes());
  abi::append_indicators(written, values, buffer.bytes());
  return buffer;
}

Answer step(std::uint64_t handle, const abi::AlignedBuffer &request,
            std::size_t capacity = 1 << 16) {
  return call(handle, static_cast<std::uint32_t>(Method::step), request.bytes(), capacity);
}

std::vector<abi::Action> actions_of(const std::string &payload) {
  abi::AlignedBuffer buffer(payload.size());
  std::memcpy(buffer.bytes().data(), payload.data(), payload.size());
  const auto reply = abi::decode_reply(buffer.bytes());
  CHECK(reply.indicators.empty());
  return {reply.actions.begin(), reply.actions.end()};
}

std::uint64_t ready(std::string_view parameters = {}) {
  const auto handle = make(probe_id, parameters);
  REQUIRE(call(handle, Method::validate, tickers_json()).status == code(Status::ok));
  REQUIRE(call(handle, Method::setup, setup_json()).status == code(Status::ok));
  return handle;
}

// The lines the library logged, through the function a plugin is given.
std::vector<std::string> &logged() {
  static std::vector<std::string> lines;
  return lines;
}

void log_sink(std::uint32_t level, const std::uint8_t *target, std::size_t target_len,
              const std::uint8_t *message, std::size_t message_len) {
  logged().push_back(std::to_string(level) + " " +
                     std::string(reinterpret_cast<const char *>(target), target_len) + " " +
                     std::string(reinterpret_cast<const char *>(message), message_len));
}

} // namespace

TEST_CASE("the library says which boundary it speaks") { CHECK(nt_abi_version() == 3); }

TEST_CASE("the manifest lists the algorithms, and reports its length to a buffer too small") {
  std::size_t length = 0;
  std::array<std::uint8_t, 8> small{};
  CHECK(nt_manifest(small.data(), small.size(), &length) == code(Status::buffer_too_small));
  REQUIRE(length > small.size());
  CHECK(small == std::array<std::uint8_t, 8>{});

  std::vector<std::uint8_t> out(length);
  REQUIRE(nt_manifest(out.data(), out.size(), &length) == code(Status::ok));
  const auto manifest = nt::Json::parse(out.begin(), out.end());
  CHECK(manifest["name"] == "sdk-tests");
  CHECK(manifest["abi_version"] == 3);
  CHECK(manifest["sdk_version"] == NEUROTRADER_SDK_VERSION);
  REQUIRE(manifest["algorithms"].size() == 3);

  const auto &probe = manifest["algorithms"][0];
  CHECK(probe["id"] == probe_id);
  CHECK(probe["name"] == "Probe");
  CHECK(probe["category"] == nt::Json::array({"test", "simple_baseline"}));
  CHECK(probe["host_indicators"] == true);
  CHECK(probe["parameter_schema"]["properties"]["quantity"]["default"] == 1.0);
  CHECK(probe["indicators"]["indicators"][0]["name"] == "fast");

  const auto &plain = manifest["algorithms"][1];
  CHECK(plain["parameter_schema"].is_null());
  CHECK(plain["description"] == "");
  CHECK_FALSE(plain.contains("indicators"));
  CHECK_FALSE(plain.contains("slots"));
  CHECK(manifest["algorithms"][2]["slots"][0]["base"]["asset"]["symbol"] == "ETH");
  CHECK(manifest["algorithms"][2]["slots"][1]["quote"]["class"] == "fiat");

  CHECK(nt_manifest(out.data(), out.size(), nullptr) == code(Status::invalid_input));
}

TEST_CASE("an instance is made of a listed algorithm alone") {
  std::uint64_t handle = 99;
  const auto unknown = nt::Id::parse("30000000-0000-4000-8000-0000000000ff").bytes();
  CHECK(nt_instance_new(unknown.data(), nullptr, 0, 1, &handle) == code(Status::unknown_algorithm));
  CHECK(handle == 0);
  CHECK(nt_instance_new(nullptr, nullptr, 0, 1, &handle) == code(Status::invalid_input));
  CHECK(nt_instance_new(unknown.data(), nullptr, 0, 1, nullptr) == code(Status::invalid_input));
}

TEST_CASE("a handle that was freed, or never given out, is refused") {
  const auto handle = make(plain_id);
  CHECK(call(handle, Method::validate, "[]").status == code(Status::ok));
  CHECK(nt_instance_free(handle) == code(Status::ok));
  CHECK(nt_instance_free(handle) == code(Status::invalid_handle));
  CHECK(call(handle, Method::validate, "[]").status == code(Status::invalid_handle));
  CHECK(call(0, Method::validate, "[]").status == code(Status::invalid_handle));
  CHECK(call(123456789, Method::validate, "[]").status == code(Status::invalid_handle));
}

TEST_CASE("an algorithm answers its own methods and no others") {
  const auto handle = make(plain_id);
  CHECK(call(handle, 0).status == code(Status::unknown_method));
  CHECK(call(handle, 9).status == code(Status::unknown_method));
  CHECK(call(handle, 12).status == code(Status::unknown_method));
  std::size_t length = 0;
  CHECK(nt_instance_call(handle, 1, nullptr, 0, nullptr, 0, nullptr) ==
        code(Status::invalid_input));
  CHECK(nt_instance_call(handle, 4, nullptr, 0, nullptr, 0, &length) == code(Status::ok));
  CHECK(length == 0);
  CHECK(call(handle, Method::indicators).payload.empty());
  CHECK(call(handle, Method::store_state).payload.empty());
  CHECK(nt_instance_free(handle) == code(Status::ok));
}

TEST_CASE("the rare calls speak JSON") {
  const auto handle = make(probe_id, R"({"quantity": 2})");
  const auto parameters = call(handle, Method::parameters);
  REQUIRE(parameters.status == code(Status::ok));
  CHECK(nt::Json::parse(parameters.payload) == nt::Json{{"quantity", 2}, {"mode", "buy"}});

  const auto indicators = call(handle, Method::indicators);
  REQUIRE(indicators.status == code(Status::ok));
  CHECK(nt::Json::parse(indicators.payload)["indicators"][0]["kind"] == "sma");

  const auto refused = call(handle, Method::validate, "[]");
  CHECK(refused.status == code(Status::refused));
  CHECK(refused.payload == "Probe trades one ticker, not 0");

  CHECK(call(handle, Method::validate, tickers_json()).status == code(Status::ok));
  CHECK(call(handle, Method::validate, "{not json").status == code(Status::invalid_input));
  CHECK(call(handle, Method::validate, R"([{"id": "btc"}])").status == code(Status::invalid_input));
  CHECK(call(handle, Method::setup, "[]").status == code(Status::invalid_input));
  CHECK(nt_instance_free(handle) == code(Status::ok));
}

TEST_CASE("a parameter that does not fit is refused at the first call, in words") {
  const auto handle = make(probe_id, R"({"quantity": 50})");
  const auto answer = call(handle, Method::validate, tickers_json());
  CHECK(answer.status == code(Status::refused));
  CHECK(answer.payload == "quantity must be at most 10.0, not 50");
  CHECK(nt_instance_free(handle) == code(Status::ok));

  const auto unreadable = make(probe_id, "{");
  CHECK(call(unreadable, Method::parameters).status == code(Status::invalid_input));
  CHECK(nt_instance_free(unreadable) == code(Status::ok));
}

TEST_CASE("a step reads the records and answers with actions") {
  const auto handle = ready();

  // Warming up: the series is NaN, and the algorithm sees no value. It cancels its order.
  auto answer = step(handle, step_request(100.0, std::numeric_limits<double>::quiet_NaN()));
  REQUIRE(answer.status == code(Status::ok));
  auto actions = actions_of(answer.payload);
  REQUIRE(actions.size() == 1);
  CHECK(actions[0].kind == abi::tag::action_cancel);
  CHECK(nt::Id(actions[0].order_id).to_string() == "40000000-0000-4000-8000-000000000009");

  // Two fills arrive between the steps, in two calls, and the next step is told of both.
  abi::Fill fill{};
  fill.order = actions[0].order_id;
  abi::AlignedBuffer fills(abi::fills_len(1));
  abi::encode_fills({&fill, 1}, fills.bytes());
  const auto fills_method = static_cast<std::uint32_t>(Method::fills);
  CHECK(call(handle, fills_method, fills.bytes()).status == code(Status::ok));
  CHECK(call(handle, fills_method, fills.bytes()).status == code(Status::ok));

  answer = step(handle, step_request(100.07, 90.0));
  REQUIRE(answer.status == code(Status::ok));
  actions = actions_of(answer.payload);
  REQUIRE(actions.size() == 2);
  CHECK(actions[1].kind == abi::tag::action_submit);
  CHECK(actions[1].order_type == abi::tag::type_limit);
  // The close of 100.07 on the tick of 0.05 that `setup` brought.
  CHECK(actions[1].limit_price == abi::Decimal{2U << 16U, 10005, 0, 0});
  CHECK(nt::Id(actions[1].ticker).to_string() == btceur_id);
  // quantity 1, two fills, 500 free of the quote asset, equity 2.
  CHECK(nt::detail::decimal_of(actions[1].quantity) == nt::Decimal("5.5"));

  // The fills were that step's alone.
  actions = actions_of(step(handle, step_request(100.0, 90.0)).payload);
  CHECK(nt::detail::decimal_of(actions[1].quantity) == nt::Decimal("3.5"));
  CHECK(nt_instance_free(handle) == code(Status::ok));
}

TEST_CASE("a reply that did not fit is kept, and the step is not run again") {
  const auto handle = ready(R"({"mode": "many"})");
  const auto request = step_request(100.0, 90.0);
  const auto small = step(handle, request, 64);
  CHECK(small.status == code(Status::buffer_too_small));
  CHECK(small.payload.size() == abi::reply_len(40, 0));
  const auto full = step(handle, request);
  REQUIRE(full.status == code(Status::ok));
  CHECK(actions_of(full.payload).size() == 40);

  const auto state = nt::Json::parse(call(handle, Method::store_state).payload);
  CHECK(state["state"]["steps"] == 1);
  CHECK(nt_instance_free(handle) == code(Status::ok));
}

TEST_CASE("a step that does not match what setup listed is refused as input") {
  const auto handle = ready();
  CHECK(step(handle, step_request(100.0, 90.0, 2)).status == code(Status::invalid_input));
  CHECK(step(handle, step_request(100.0, 90.0, 0)).status == code(Status::invalid_input));
  const std::array<std::uint64_t, 1> short_frame{};
  CHECK(call(handle, 3, std::as_bytes(std::span(short_frame))).status ==
        code(Status::invalid_input));
  CHECK(nt_instance_free(handle) == code(Status::ok));
}

TEST_CASE("a record that holds no amount is refused as input, before the algorithm runs") {
  const auto handle = ready();
  auto request = step_request(100.0, 90.0);
  const auto close = sizeof(abi::StepRequestHeader) + offsetof(abi::Candle, close);
  const auto refused = [&](abi::Decimal amount) {
    std::memcpy(request.bytes().data() + close, &amount, sizeof(amount));
    return step(handle, request);
  };
  // No price, a place too many, and a bit that means nothing.
  for (const auto &amount :
       {abi::absent, abi::Decimal{29U << 16U, 1, 0, 0}, abi::Decimal{1, 1, 0, 0}}) {
    const auto answer = refused(amount);
    CHECK(answer.status == code(Status::invalid_input));
    CHECK(answer.payload == "the close of a candle of a record is not an amount");
  }
  CHECK(refused({28U << 16U, 0xFFFF'FFFFU, 0xFFFF'FFFFU, 0xFFFF'FFFFU}).status == code(Status::ok));

  // A limit order without its limit price.
  request = step_request(100.0, 90.0);
  const auto type = sizeof(abi::StepRequestHeader) + sizeof(abi::Candle) + sizeof(abi::Holding) +
                    offsetof(abi::OrderView, order_type);
  request.bytes()[type] = std::byte{abi::tag::type_limit};
  CHECK(step(handle, request).status == code(Status::invalid_input));

  CHECK(call(handle, Method::setup, R"({"tickers": [], "rules": {"x": {}}})").status ==
        code(Status::invalid_input));
  CHECK(call(handle, Method::setup,
             std::string(R"({"tickers": [], "rules": {")") + btceur_id +
                 R"(": {"price_tick": 0.01}}})")
            .status == code(Status::invalid_input));
  CHECK(nt_instance_free(handle) == code(Status::ok));
}

TEST_CASE("a pause keeps the author's state and the position of the generator") {
  const auto first = ready();
  REQUIRE(step(first, step_request(100.0, 90.0)).status == code(Status::ok));
  const auto saved = call(first, Method::store_state);
  REQUIRE(saved.status == code(Status::ok));
  const auto state = nt::Json::parse(saved.payload);
  CHECK(state["state"]["steps"] == 1);
  CHECK(state["state"]["draw"] == nt::Random(7)());
  CHECK(state["random"].is_number_unsigned());

  // Another instance, with another seed, continues where the first one stood.
  const auto second = make(probe_id, {}, 1234);
  REQUIRE(call(second, Method::setup, setup_json()).status == code(Status::ok));
  REQUIRE(call(second, Method::restore_state, saved.payload).status == code(Status::ok));
  REQUIRE(step(first, step_request(100.0, 90.0)).status == code(Status::ok));
  REQUIRE(step(second, step_request(100.0, 90.0)).status == code(Status::ok));
  const auto after_first = nt::Json::parse(call(first, Method::store_state).payload);
  const auto after_second = nt::Json::parse(call(second, Method::store_state).payload);
  CHECK(after_first == after_second);
  CHECK(after_second["state"]["steps"] == 2);

  CHECK(call(second, Method::restore_state).status == code(Status::ok));
  const auto foreign = call(second, Method::restore_state, R"({"other": 1})");
  CHECK(foreign.status == code(Status::refused));
  CHECK(call(second, Method::restore_state, R"({"random": "x"})").status == code(Status::refused));
  CHECK(nt_instance_free(first) == code(Status::ok));
  CHECK(nt_instance_free(second) == code(Status::ok));
}

TEST_CASE("the log goes to the function the engine installs, and an exception is a status") {
  CHECK(nt_set_log_sink(nullptr) == code(Status::invalid_input));
  CHECK(nt_set_log_sink(&log_sink) == code(Status::ok));
  CHECK(nt_set_log_sink(&log_sink) == code(Status::internal));

  const auto thrower = ready(R"({"mode": "throw"})");
  logged().clear();
  auto answer = step(thrower, step_request(100.0, 90.0));
  CHECK(answer.status == code(Status::raised));
  CHECK(answer.payload == "boom at step 1");
  // The same failure at the next step is logged again only if its words differ.
  answer = step(thrower, step_request(100.0, 90.0));
  CHECK(answer.payload == "boom at step 2");
  REQUIRE(logged().size() == 2);
  CHECK(logged()[0] == "1 ALGORITHM Probe: boom at step 1");

  // A message is cut to the buffer and not asked for again, since that would repeat the step.
  answer = step(thrower, step_request(100.0, 90.0), 4);
  CHECK(answer.status == code(Status::raised));
  CHECK(answer.payload == "boom");
  CHECK(nt_instance_free(thrower) == code(Status::ok));

  const auto stray = ready(R"({"mode": "stray"})");
  answer = step(stray, step_request(100.0, 90.0));
  CHECK(answer.status == code(Status::raised));
  CHECK(answer.payload == std::string("step() returned an order on ") + btc_id +
                              ", which is not a ticker of this run");
  CHECK(nt_instance_free(stray) == code(Status::ok));
}

TEST_CASE("an algorithm with slots gets its tickers in slot order, or the run is refused") {
  auto tickers = nt::Json::parse(tickers_json());
  auto etheur = tickers[0];
  etheur["id"] = "10000000-0000-4000-8000-000000000002";
  etheur["symbol"] = "ETHEUR";
  etheur["base"] = eth_id;
  tickers.push_back(etheur);

  const auto handle = make(filtered_id);
  REQUIRE(call(handle, Method::validate, tickers.dump()).status == code(Status::ok));
  CHECK(nt::Json::parse(call(handle, Method::store_state).payload)["state"] == "ETHEUR BTCEUR ");
  const auto setup = nt::Json{{"tickers", tickers}, {"series", nt::Json::array()}};
  REQUIRE(call(handle, Method::setup, setup.dump()).status == code(Status::ok));
  CHECK(nt::Json::parse(call(handle, Method::store_state).payload)["state"] == "ETHEUR BTCEUR ");

  const auto refused = call(handle, Method::validate, nt::Json::array({etheur}).dump());
  CHECK(refused.status == code(Status::refused));
  CHECK(refused.payload == "Filtered has no instrument left for its traded role, which takes an "
                           "instrument priced in a fiat currency: ETHEUR is needed by another "
                           "role.");
  CHECK(nt_instance_free(handle) == code(Status::ok));
}
