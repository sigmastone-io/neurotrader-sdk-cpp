// SPDX-FileCopyrightText: 2026 Sigmastone OÜ
// SPDX-License-Identifier: MPL-2.0

// The standalone form without a network: the messages of the engine's remote protocol, as
// the engine writes them, and the replies it reads.

#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

#include <doctest/doctest.h>

#include "neurotrader.hpp"

namespace nt = neurotrader;

namespace {

const char *const ticker_id = "10000000-0000-4000-8000-000000000001";
const char *const base_id = "20000000-0000-4000-8000-000000000001";
const char *const quote_id = "20000000-0000-4000-8000-000000000002";

// Cancels what is open, buys above the average, and remembers what it was shown.
class Echo : public nt::Algorithm {
public:
  static nt::Definition definition() {
    return {.id = "30000000-0000-4000-8000-000000000009",
            .name = "Echo",
            .description = "Repeats what it is given.",
            .parameters = {nt::param("size", 1.5)}};
  }

  explicit Echo(const nt::Parameters &parameters)
      : size_(nt::from_f64(parameters.get<double>("size"))) {}

  std::vector<nt::Indicator> indicators() const override { return {nt::sma("average", 3)}; }

  void validate(std::span<const nt::Ticker> tickers) override {
    if (tickers.empty()) {
      throw nt::Refusal("Echo needs an instrument.");
    }
  }

  void setup(std::span<const nt::Ticker> tickers) override { ticker_ = tickers.front(); }

  std::vector<nt::Action> step(const nt::Step &step) override {
    log().info("step " + std::to_string(step.number()));
    if (ticker_.symbol.empty()) {
      throw std::runtime_error("a step came before setup");
    }
    std::vector<nt::Action> actions;
    for (const auto &order : step.open_orders()) {
      actions.push_back(nt::cancel(order.id));
    }
    const auto candle = step.candle(ticker_.id);
    const auto average = step.indicator("average");
    if (candle && average && candle->close_f64 > *average) {
      actions.push_back(
          nt::buy(ticker_, size_, nt::limit(candle->close),
                  {.time_in_force = nt::good_till_date(candle->close_time), .leverage = 2.0}));
    }
    const auto &account = step.account();
    seen_ = nt::Json::object();
    seen_["free"] = nt::to_string(step.holding(ticker_.quote).free);
    seen_["fills"] = step.fills().size();
    seen_["equity"] = nt::to_string(account.equity);
    seen_["unsettled"] =
        account.settlement ? nt::to_string(account.settlement->unsettled) : std::string("none");
    seen_["step"] = nt::to_string(rules(ticker_).quantity_step.value_or(nt::Decimal(0)));
    seen_["levels"] = account.terms ? account.terms->leverage_levels.size() : 0;
    seen_["owed"] = nt::to_string(account.borrowing(ticker_.quote).borrowed);
    seen_["warming"] = !average.has_value();
    seen_["draw"] = random().below(1000);
    if (!step.open_orders().empty()) {
      const auto &order = step.open_orders().front();
      seen_["stop"] = nt::to_string(order.order_type.trigger_price.value_or(nt::Decimal(0)));
      seen_["expires"] = order.time_in_force.until.time_since_epoch().count();
    }
    return actions;
  }

  nt::Json store_state() const override { return seen_; }
  void restore_state(const nt::Json &state) override { seen_ = state; }

private:
  nt::Decimal size_;
  nt::Ticker ticker_;
  nt::Json seen_;
};

// Protects a position with two orders, of which the broker is to execute one.
class Bracket : public nt::Algorithm {
public:
  static nt::Definition definition() {
    return {.id = "30000000-0000-4000-8000-00000000000a", .name = "Bracket"};
  }

  void setup(std::span<const nt::Ticker> tickers) override { ticker_ = tickers.front(); }

  std::vector<nt::Action> step(const nt::Step &) override {
    const nt::Id group = random().id();
    return {
        nt::sell(ticker_, nt::Decimal(1), nt::take_profit(nt::Decimal(120)), {.oco_group = group}),
        nt::sell(ticker_, nt::Decimal(1), nt::stop_loss(nt::Decimal(90)), {.oco_group = group})};
  }

private:
  nt::Ticker ticker_;
};

nt::Json tickers() {
  nt::Json ticker = nt::Json::object();
  ticker["id"] = ticker_id;
  ticker["symbol"] = "BTCEUR";
  ticker["base"] = base_id;
  ticker["quote"] = quote_id;
  ticker["market"] = "binance";
  ticker["base_class"] = "crypto";
  ticker["quote_class"] = "fiat";
  return nt::Json::array({ticker});
}

nt::Json object(const char *text = "{}") { return nt::Json::parse(text); }

struct Reply {
  nt::Json body;
  std::vector<nt::Json> log;
};

Reply call(nt::Program &program, const char *method, nt::Json params, bool log_in_reply = true) {
  params["session"] = "s";
  nt::Json request = nt::Json::object();
  request["jsonrpc"] = "2.0";
  request["id"] = 7;
  request["method"] = method;
  request["params"] = std::move(params);
  auto answer = program.answer(request.dump(), log_in_reply);
  REQUIRE(answer.reply.has_value());
  Reply reply{nt::Json::parse(*answer.reply), std::move(answer.log)};
  CHECK(reply.body["jsonrpc"] == "2.0");
  CHECK(reply.body["id"] == 7);
  return reply;
}

nt::Json with_tickers(nt::Json list) {
  nt::Json params = nt::Json::object();
  params["tickers"] = std::move(list);
  return params;
}

nt::Json setup_params() {
  auto params = with_tickers(tickers());
  params["rules"][ticker_id] = {{"quantity_step", "0.00001"}, {"notional_applies_to_market", true}};
  return params;
}

nt::Json state_of(nt::Program &program) {
  return call(program, "store_state", object()).body["result"]["state"];
}

void open(nt::Program &program) {
  REQUIRE(call(program, "initialize", object(R"({"protocol": [2], "seed": 42})"))
              .body.contains("result"));
  REQUIRE(call(program, "setup", setup_params()).body.contains("result"));
}

nt::Json step_params(int seq) {
  nt::Json params = nt::Json::parse(R"({
    "candles": {"10000000-0000-4000-8000-000000000001": {
      "open_time": "2024-01-01T00:00:00Z", "close_time": "2024-01-01T00:59:59.999999Z",
      "open": "100.0", "high": "106.0", "low": "99.0", "close": "105.0", "volume": 12.0,
      "quote_asset_volume": 1230.0, "number_of_trades": 40,
      "taker_buy_base_asset_volume": 6.0, "taker_buy_quote_asset_volume": 615.0}},
    "holdings": {"20000000-0000-4000-8000-000000000002": {"free": "1000.0", "frozen": "50.0"},
                 "20000000-0000-4000-8000-000000000001": {"free": "0.5", "frozen": "0.0"}},
    "open_orders": [{
      "id": "40000000-0000-4000-8000-000000000001", "parent_id": null, "oco_group": null,
      "ticker": "10000000-0000-4000-8000-000000000001", "side": "sell",
      "order_type": {"type": "stop_limit", "stop_price": "90.0", "limit_price": "89.0"},
      "quantity": "0.5", "status": "open",
      "time_in_force": {"type": "good_till_date", "until": "2024-01-02T00:00:00+01:00"},
      "created_at": "2024-01-01T00:00:00Z", "updated_at": "2024-01-01T00:00:00Z",
      "filled": {"quantity": "0.0", "notional": "0.0", "fees": "0.0"}, "leverage": 1.0}],
    "fills": [{
      "order_id": "40000000-0000-4000-8000-000000000002", "parent_id": null,
      "ticker": "10000000-0000-4000-8000-000000000001", "side": "buy", "price": "100.0",
      "quantity": "0.5", "fee": "0.05", "fee_asset": "20000000-0000-4000-8000-000000000002",
      "timestamp": "2024-01-01T00:30:00Z"}],
    "account": {"assets": "1100.0", "liabilities": "100.0", "equity": "1000.0", "margin_level": null,
                "margin_call": false, "liquidated": false,
                "borrowings": {"20000000-0000-4000-8000-000000000002":
                               {"borrowed": "100.0", "interest": "0.5"}},
                "terms": {"leverage_levels": [1.0, 2.0, 3.0], "margin_call_level": 1.3,
                          "normal_level": 1.5, "liquidation_level": 1.1},
                "settlement": {"settled": "900.00", "unsettled": "100.00"}},
    "indicators": {"average": 101.0}
  })");
  params["seq"] = seq;
  return params;
}

int code(const Reply &reply) { return reply.body["error"]["code"].get<int>(); }

} // namespace

TEST_CASE("a session opens with the name, the description and the indicators") {
  auto program = nt::Program::of<Echo>();
  CHECK(program.name() == "Echo");
  const auto opened = call(program, "initialize", object(R"({"protocol": [1, 2], "seed": 42})"));
  const auto &result = opened.body["result"];
  CHECK(result["protocol"] == 2);
  CHECK(result["name"] == "Echo");
  CHECK(result["description"] == "Repeats what it is given.");
  const std::vector<nt::Indicator> declared = {nt::sma("average", 3)};
  CHECK(result["indicators"] == *nt::declaration(declared));
  CHECK(program.sessions() == 1);

  CHECK(code(call(program, "initialize", object(R"({"protocol": [2], "seed": 42})"))) ==
        nt::rpc::invalid_params);
  CHECK(call(program, "terminate", object()).body["result"] == object());
  CHECK(program.sessions() == 0);
  CHECK(code(call(program, "validate", with_tickers(tickers()))) == nt::rpc::unknown_session);
}

TEST_CASE("a session is refused for a version or a seed it cannot take") {
  auto program = nt::Program::of<Echo>();
  const auto version = call(program, "initialize", object(R"({"protocol": [1], "seed": 1})"));
  CHECK(code(version) == nt::rpc::unsupported_version);
  CHECK(version.body["error"]["message"] ==
        "this program speaks protocol version 2, and was offered [1]");
  CHECK(code(call(program, "initialize", object(R"({"protocol": [2], "seed": "x"})"))) ==
        nt::rpc::invalid_params);
  CHECK(program.sessions() == 0);
}

TEST_CASE("a step is read from the engine's JSON and answered in it") {
  auto program = nt::Program::of<Echo>();
  open(program);
  const auto stepped = call(program, "step", step_params(1));
  REQUIRE(stepped.body.contains("result"));
  CHECK(stepped.body["result"]["actions"] == nt::Json::parse(R"([
    {"type": "cancel_order", "order_id": "40000000-0000-4000-8000-000000000001"},
    {"type": "submit_order", "order": {
      "ticker": "10000000-0000-4000-8000-000000000001", "side": "buy",
      "order_type": {"type": "limit", "price": "105.0"}, "quantity": "1.5",
      "time_in_force": {"type": "good_till_date", "until": "2024-01-01T00:59:59.999999Z"},
      "leverage": 2.0}}
  ])"));
  CHECK(stepped.body["result"]["log"] ==
        nt::Json::parse(R"([{"level": "info", "target": "Echo", "message": "step 1"}])"));

  const auto state = state_of(program);
  const auto &seen = state["state"];
  CHECK(seen["free"] == "1000.0");
  CHECK(seen["fills"] == 1);
  CHECK(seen["equity"] == "1000.0");
  CHECK(seen["levels"] == 3);
  CHECK(seen["unsettled"] == "100.00");
  CHECK(seen["step"] == "0.00001");
  CHECK(seen["owed"] == "100.0");
  CHECK(seen["warming"] == false);
  CHECK(seen["stop"] == "90.0");
  // 2024-01-01T23:00:00Z
  CHECK(seen["expires"] == 1704150000000000);
  CHECK(state["random"].is_number_unsigned());

  const auto again = call(program, "step", step_params(1));
  CHECK(code(again) == nt::rpc::invalid_params);
  CHECK(again.body["error"]["message"] == "step 1 was already answered");
}

TEST_CASE("a warming indicator is null, and a step may carry almost nothing") {
  auto program = nt::Program::of<Echo>(object(R"({"size": 2.0})"));
  open(program);
  CHECK(call(program, "parameters", object()).body["result"]["parameters"]["size"] == 2.0);
  const auto stepped = call(program, "step", object(R"({
    "seq": 1, "candles": {}, "holdings": {}, "open_orders": [], "indicators": {"average": null},
    "account": {"assets": "0", "liabilities": "0", "equity": "0", "margin_level": null,
                "margin_call": false, "liquidated": false, "borrowings": {}, "terms": null,
                "settlement": null}
  })"),
                            false);
  CHECK(stepped.body["result"] == object(R"({"actions": []})"));
  CHECK(stepped.log.size() == 1);
  const auto seen = state_of(program);
  CHECK(seen["state"]["warming"] == true);
  CHECK(seen["state"]["fills"] == 0);

  CHECK(code(call(program, "step", object(R"({"seq": 2, "candles": {"x": 1}})"))) ==
        nt::rpc::invalid_params);
  // What could not be read was not a step, so its number is still free.
  auto next = step_params(2);
  // An amount is text, in plain notation.
  for (const auto &wrong : {nt::Json(105.0), nt::Json("1e2"), nt::Json(".5"), nt::Json("5."),
                            nt::Json(""), nt::Json("+5"), nt::Json(nullptr)}) {
    next["candles"][ticker_id]["close"] = wrong;
    CHECK(code(call(program, "step", next)) == nt::rpc::invalid_params);
  }
  next = step_params(2);
  next.erase("account");
  CHECK(code(call(program, "step", next)) == nt::rpc::invalid_params);
  CHECK(call(program, "step", step_params(2)).body.contains("result"));

  const auto without = call(program, "setup", with_tickers(tickers()));
  CHECK(code(without) == nt::rpc::invalid_params);
  CHECK(without.body["error"]["message"] == "rules must be an object");
}

TEST_CASE("a state is restored into another session, with the place of the generator") {
  auto program = nt::Program::of<Echo>();
  open(program);
  call(program, "step", step_params(1));
  const auto state = state_of(program);
  call(program, "step", step_params(2));
  const auto after = state_of(program);
  CHECK(after != state);
  call(program, "terminate", object());

  open(program);
  CHECK(state_of(program).is_null());
  nt::Json saved = nt::Json::object();
  saved["state"] = state;
  REQUIRE(call(program, "restore_state", saved).body.contains("result"));
  call(program, "step", step_params(1));
  CHECK(state_of(program) == after);
  CHECK(code(call(program, "restore_state", object(R"({"state": {"other": 1}})"))) ==
        nt::rpc::refused);
}

TEST_CASE("a refusal, a mistake and an unknown method each have their code") {
  auto program = nt::Program::of<Echo>();
  call(program, "initialize", object(R"({"protocol": [2], "seed": 1})"));
  const auto refused = call(program, "validate", with_tickers(nt::Json::array()));
  CHECK(code(refused) == nt::rpc::refused);
  CHECK(refused.body["error"]["message"] == "Echo needs an instrument.");
  CHECK(code(call(program, "validate", with_tickers(1))) == nt::rpc::invalid_params);
  CHECK(code(call(program, "dance", object())) == nt::rpc::method_not_found);

  const auto raised = call(program, "step", step_params(1));
  CHECK(code(raised) == nt::rpc::internal_error);
  CHECK(raised.body["error"]["message"] == "a step came before setup");
  CHECK(raised.body["error"]["data"]["log"][0]["message"] == "step 1");
}

TEST_CASE("what is not a request is answered, and a notification is not") {
  auto program = nt::Program::of<Echo>();
  const auto error_of = [&](const char *message) {
    return nt::Json::parse(*program.answer(message, true).reply)["error"];
  };
  CHECK(error_of("{")["code"] == nt::rpc::parse_error);
  CHECK(nt::Json::parse(*program.answer("{", true).reply)["id"].is_null());
  CHECK(error_of("[1]")["code"] == nt::rpc::invalid_request);
  CHECK(error_of(R"({"id":1,"method":"step","params":[1]})")["code"] == nt::rpc::invalid_request);
  CHECK(error_of(R"({"id":1,"method":"step"})")["message"] == "session is missing");

  const auto notified = program.answer(
      R"({"jsonrpc":"2.0","method":"initialize","params":{"session":"n","protocol":[2],"seed":1}})",
      true);
  CHECK_FALSE(notified.reply.has_value());
  CHECK(program.sessions() == 1);
}

TEST_CASE("a program whose parameters do not fit is not made") {
  CHECK_THROWS_AS(nt::Program::of<Echo>(object(R"({"size": "large"})")), nt::Refusal);
  CHECK_THROWS_AS(nt::Program::of<Echo>(object(R"({"length": 3})")), nt::Refusal);
}

TEST_CASE("orders of one group carry its id to the engine, and a new group has a new id") {
  auto program = nt::Program::of<Bracket>();
  call(program, "initialize", object(R"({"protocol": [2], "seed": 1})"));
  call(program, "setup", setup_params());
  const auto actions = call(program, "step", step_params(1)).body["result"]["actions"];
  REQUIRE(actions.size() == 2);
  CHECK(actions[0]["order"]["order_type"]["type"] == "take_profit");
  CHECK(actions[1]["order"]["order_type"]["type"] == "stop_loss");
  const auto group = actions[0]["order"]["oco_group"].get<std::string>();
  CHECK(group.size() == 36);
  CHECK(group != "00000000-0000-0000-0000-000000000000");
  CHECK(actions[1]["order"]["oco_group"] == group);

  const auto later = call(program, "step", step_params(2)).body["result"]["actions"];
  REQUIRE(later.size() == 2);
  CHECK(later[0]["order"]["oco_group"] != group);
  CHECK(later[1]["order"]["oco_group"] == later[0]["order"]["oco_group"]);
}
