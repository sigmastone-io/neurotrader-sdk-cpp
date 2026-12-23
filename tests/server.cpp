// SPDX-FileCopyrightText: 2026 Sigmastone OÜ
// SPDX-License-Identifier: MPL-2.0

// The two servers of the standalone form, reached as the engine reaches them: over HTTP with
// a connection that is kept, and over a WebSocket that offers the subprotocol.

#include "httplib.hpp"

#include <chrono>
#include <span>
#include <stdexcept>
#include <string>
#include <vector>

#include <doctest/doctest.h>

#include "neurotrader.hpp"

namespace nt = neurotrader;

namespace {

const char *const subprotocol = "neurotrader.algorithm";

// Does nothing but say that it was asked.
class Quiet : public nt::Algorithm {
public:
  static nt::Definition definition() {
    return {.id = "30000000-0000-4000-8000-00000000000a",
            .name = "Quiet",
            .parameters = {nt::param("size", 1)}};
  }

  void validate(std::span<const nt::Ticker>) override { log().info("asked"); }
  std::vector<nt::Action> step(const nt::Step &) override { return {}; }
  nt::Json store_state() const override { return kept_; }
  void restore_state(const nt::Json &state) override { kept_ = state; }

private:
  nt::Json kept_;
};

std::string request(int id, const char *method, nt::Json params = nt::Json::object()) {
  params["session"] = "s";
  nt::Json message = nt::Json::object();
  message["jsonrpc"] = "2.0";
  message["id"] = id;
  message["method"] = method;
  message["params"] = std::move(params);
  return message.dump();
}

const nt::Json opening = nt::Json::parse(R"({"protocol": [2], "seed": 7})");
const nt::Json no_tickers = nt::Json::parse(R"({"tickers": []})");

// The port of an address such as "http://127.0.0.1:1234/".
int port_of(const std::string &url) {
  const auto colon = url.rfind(':');
  return std::stoi(url.substr(colon + 1));
}

nt::Server started(nt::Transport transport) {
  auto server = nt::Server::of<Quiet>({.port = 0, .transport = transport});
  server.start();
  return server;
}

} // namespace

TEST_CASE("over HTTP a call is a POST, on a connection that is kept") {
  auto server = started(nt::Transport::http);
  CHECK(server.url().rfind("http://127.0.0.1:", 0) == 0);
  httplib::Client client("127.0.0.1", port_of(server.url()));
  client.set_keep_alive(true);

  const auto opened = client.Post("/", request(1, "initialize", opening), "application/json");
  REQUIRE(opened);
  CHECK(opened->status == 200);
  CHECK(opened->get_header_value("Content-Type") == "application/json");
  CHECK(nt::Json::parse(opened->body)["result"]["name"] == "Quiet");

  // The log travels in the reply, and the path does not matter.
  const auto asked =
      client.Post("/any/path", request(2, "validate", no_tickers), "application/json");
  REQUIRE(asked);
  CHECK(nt::Json::parse(asked->body)["result"]["log"][0]["message"] == "asked");

  const auto notified =
      client.Post("/", R"({"jsonrpc":"2.0","method":"terminate","params":{"session":"s"}})",
                  "application/json");
  REQUIRE(notified);
  CHECK(notified->status == 200);
  CHECK(notified->body.empty());
  CHECK(server.program().sessions() == 0);
}

TEST_CASE("over HTTP a web page and a body that is not JSON are refused") {
  auto server = started(nt::Transport::http);
  httplib::Client client("127.0.0.1", port_of(server.url()));
  const std::string body = request(1, "initialize", opening);

  const auto page = client.Post("/", {{"Origin", "http://example.com"}}, body, "application/json");
  REQUIRE(page);
  CHECK(page->status == 403);
  const auto text = client.Post("/", body, "text/plain");
  REQUIRE(text);
  CHECK(text->status == 415);
  CHECK(server.program().sessions() == 0);
}

TEST_CASE("over a WebSocket a call is a message, and the log comes before its reply") {
  auto server = started(nt::Transport::websocket);
  CHECK(server.url().rfind("ws://127.0.0.1:", 0) == 0);
  httplib::ws::WebSocketClient client(server.url(), {{"Sec-WebSocket-Protocol", subprotocol}});
  client.set_websocket_max_message_length(64u * 1024u * 1024u);
  REQUIRE(static_cast<bool>(client.connect()));
  // The engine refuses a server that does not select it.
  CHECK(client.subprotocol() == subprotocol);

  std::string reply;
  REQUIRE(client.send(request(1, "initialize", opening)));
  REQUIRE(client.read(reply) == httplib::ws::Text);
  CHECK(nt::Json::parse(reply)["result"]["protocol"] == 2);

  REQUIRE(client.send(request(2, "validate", no_tickers)));
  REQUIRE(client.read(reply) == httplib::ws::Text);
  const auto logged = nt::Json::parse(reply);
  CHECK(logged["method"] == "log");
  CHECK_FALSE(logged.contains("id"));
  CHECK(logged["params"]["message"] == "asked");
  REQUIRE(client.read(reply) == httplib::ws::Text);
  const auto answered = nt::Json::parse(reply);
  CHECK(answered["id"] == 2);
  CHECK_FALSE(answered["result"].contains("log"));

  // A state larger than most libraries take by default.
  nt::Json saved = nt::Json::object();
  saved["state"]["state"] = std::string(20u * 1024u * 1024u, 'x');
  REQUIRE(client.send(request(3, "restore_state", saved)));
  REQUIRE(client.read(reply) == httplib::ws::Text);
  CHECK(nt::Json::parse(reply).contains("result"));

  // Silence: no ping arrives, and the connection stays.
  client.set_read_timeout(2);
  CHECK(client.read(reply) == httplib::ws::Timeout);
  CHECK(client.is_open());
  client.set_read_timeout(0);
  REQUIRE(client.send(request(4, "parameters")));
  REQUIRE(client.read(reply) == httplib::ws::Text);
  CHECK(nt::Json::parse(reply)["result"]["parameters"]["size"] == 1);
}

TEST_CASE("over a WebSocket a web page and a binary message are refused") {
  auto server = started(nt::Transport::websocket);
  httplib::ws::WebSocketClient page(
      server.url(), {{"Sec-WebSocket-Protocol", subprotocol}, {"Origin", "http://example.com"}});
  const auto refused = page.connect();
  CHECK_FALSE(static_cast<bool>(refused));
  CHECK(refused.status() == 403);

  httplib::ws::WebSocketClient other(server.url(), {{"Sec-WebSocket-Protocol", "something.else"}});
  REQUIRE(static_cast<bool>(other.connect()));
  CHECK(other.subprotocol().empty());
}

TEST_CASE("a port is one program's, and a stopped server gives it back") {
  auto server = started(nt::Transport::http);
  const int port = port_of(server.url());
  auto second = nt::Server::of<Quiet>({.port = port});
  CHECK_THROWS_AS(second.start(), std::runtime_error);
  CHECK_THROWS_AS(second.url(), std::logic_error);
  CHECK_THROWS_AS(server.start(), std::logic_error);

  server.stop();
  server.stop();
  second.start();
  CHECK(port_of(second.url()) == port);
}

TEST_CASE("a server stops while connections are open and silent") {
  const auto stopped_soon = [](nt::Server &server) {
    const auto before = std::chrono::steady_clock::now();
    server.stop();
    return std::chrono::steady_clock::now() - before < std::chrono::seconds(5);
  };
  {
    auto server = started(nt::Transport::http);
    httplib::Client kept("127.0.0.1", port_of(server.url()));
    kept.set_keep_alive(true);
    REQUIRE(kept.Post("/", request(1, "initialize", opening), "application/json"));
    CHECK(stopped_soon(server));
  }
  {
    auto server = started(nt::Transport::websocket);
    httplib::ws::WebSocketClient waiting(server.url(), {{"Sec-WebSocket-Protocol", subprotocol}});
    REQUIRE(static_cast<bool>(waiting.connect()));
    CHECK(stopped_soon(server));
  }
}

TEST_CASE("a server whose parameters do not fit is not made") {
  CHECK_THROWS_AS(nt::Server::of<Quiet>({}, nt::Json::parse(R"({"size": "large"})")), nt::Refusal);
}
