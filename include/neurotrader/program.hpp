// SPDX-FileCopyrightText: 2026 Sigmastone OÜ
// SPDX-License-Identifier: MPL-2.0

// The standalone form, without a network: the program's side of the engine's remote
// protocol, version 2.
//
// A message comes in as text and a reply goes out as text. Whatever carries them, HTTP or a
// WebSocket, does no more than that. Every session is one algorithm instance in one run, and
// the engine gives it its id.

#pragma once

#include <cstddef>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "neurotrader/algorithm.hpp"
#include "neurotrader/plugin.hpp"

namespace neurotrader {

// The version of the remote protocol that this SDK speaks.
inline constexpr int protocol_version = 2;

// The codes of the errors a reply can carry: those of JSON-RPC, and three of the protocol.
namespace rpc {
inline constexpr int parse_error = -32700;
inline constexpr int invalid_request = -32600;
inline constexpr int method_not_found = -32601;
inline constexpr int invalid_params = -32602;
inline constexpr int internal_error = -32603;
// The algorithm declined. Its sentence is the message.
inline constexpr int refused = -32000;
inline constexpr int unknown_session = -32001;
inline constexpr int unsupported_version = -32002;
} // namespace rpc

// What one message led to.
struct Answer {
  // The reply, or nothing for a notification, which is never answered.
  std::optional<std::string> reply;
  // The lines the algorithm logged during the call, each `{"level", "target", "message"}`.
  std::vector<Json> log;
};

// Every session of one program.
//
// A session stays until the engine ends it. The program does not expire one, because a live
// run on daily candles is silent for a day.
//
// `answer` may be called from several threads. Two calls for one session wait for each other.
class Program {
public:
  // `parameters` is a JSON object of the values that differ from the defaults, or null.
  //
  // One instance is made here and thrown away, so that a mistake shows now and not when a
  // run starts. Throws `Refusal` for parameters that do not fit, and `std::invalid_argument`
  // for a definition that is not one.
  explicit Program(plugin::Entry entry, Json parameters = nullptr);
  ~Program();
  Program(const Program &) = delete;
  Program &operator=(const Program &) = delete;

  template <plugin::Exportable A> static Program of(Json parameters = nullptr) {
    return Program(plugin::entry<A>(), std::move(parameters));
  }

  // The name of the algorithm, as a user reads it.
  const std::string &name() const noexcept;

  // How many sessions are open.
  std::size_t sessions() const;

  // Handles one message. Over HTTP the log has no other way to travel than in the reply, and
  // `log_in_reply` puts it there.
  Answer answer(std::string_view message, bool log_in_reply);

private:
  struct State;
  std::unique_ptr<State> state_;
};

} // namespace neurotrader
