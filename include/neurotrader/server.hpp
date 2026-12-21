// SPDX-FileCopyrightText: 2026 Sigmastone OÜ
// SPDX-License-Identifier: MPL-2.0

// The standalone form: a program of the author's that the engine reaches over HTTP or over a
// WebSocket.
//
//   int main() { return neurotrader::serve<Crossover>(); }
//
// The program prints an address. In Neurotrader, the algorithm `Remote` is given that
// address, and every run that uses it is a session with this program.
//
// The protocol has no authentication. The server therefore listens on the loopback address
// unless told otherwise, and it refuses what a browser sends, so that a web page the user has
// open cannot drive the algorithm. A browser names the page in the `Origin` header of every
// `POST` and of every WebSocket, and the engine sends none.

#pragma once

#include <memory>
#include <string>
#include <utility>

#include "neurotrader/plugin.hpp"
#include "neurotrader/program.hpp"

namespace neurotrader {

// How the engine reaches the program. A WebSocket is faster for a backtest, because a step
// is one message on a connection that stays open.
enum class Transport { http, websocket };

struct ServerOptions {
  // A host other than the loopback address lets every machine that can reach it use the
  // algorithm.
  std::string host = "127.0.0.1";
  // 0 takes any free port.
  int port = 9000;
  Transport transport = Transport::http;
};

// Serves an algorithm in the background, from `start` to `stop` or to its end.
//
// `serve` is the short form for a program that does nothing else.
class Server {
public:
  // `parameters` is a JSON object of the values that differ from the defaults, or null.
  // Throws as `Program` does, for parameters that do not fit and a definition that is not one.
  explicit Server(plugin::Entry entry, ServerOptions options = {}, Json parameters = nullptr);
  ~Server();
  Server(Server &&) noexcept;
  Server &operator=(Server &&) noexcept;

  template <plugin::Exportable A>
  static Server of(ServerOptions options = {}, Json parameters = nullptr) {
    return Server(plugin::entry<A>(), std::move(options), std::move(parameters));
  }

  // Takes the port and begins to answer. Throws `std::runtime_error` if the port cannot be
  // taken, and `std::logic_error` if the server is already started.
  void start();

  // Ends every connection and gives the port back. Does nothing if the server is not started.
  void stop() noexcept;

  // The address to give to `Remote`. Throws `std::logic_error` before `start`.
  std::string url() const;

  // The name of the algorithm, as a user reads it.
  const std::string &name() const noexcept;

  // The sessions behind the server.
  Program &program() noexcept;

private:
  struct State;
  std::unique_ptr<State> state_;
};

// Serves an algorithm to the engine until Ctrl+C, and prints the address to give to `Remote`.
// Returns what `main` returns: 0 after Ctrl+C, and 1, with a line on the standard error, if
// the server could not be started.
int serve(plugin::Entry entry, ServerOptions options = {}, Json parameters = nullptr);

template <plugin::Exportable A> int serve(ServerOptions options = {}, Json parameters = nullptr) {
  return serve(plugin::entry<A>(), std::move(options), std::move(parameters));
}

} // namespace neurotrader
