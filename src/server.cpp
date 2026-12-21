// SPDX-FileCopyrightText: 2026 Sigmastone OÜ
// SPDX-License-Identifier: MPL-2.0

#include "neurotrader/server.hpp"

#include "httplib.hpp"

#include <chrono>
#include <csignal>
#include <cstdio>
#include <exception>
#include <limits>
#include <stdexcept>
#include <thread>
#include <vector>

namespace neurotrader {

namespace {

const char *const subprotocol = "neurotrader.algorithm";

// Far above any step. It bounds what one request can make the program hold.
constexpr std::size_t max_message = 64u * 1024u * 1024u;

// A connection holds a thread for as long as it is open: every WebSocket, and every HTTP
// connection that the engine keeps between two steps. So this is how many runs can use one
// program at once. The threads beyond the first few are made when they are needed.
constexpr std::size_t resident_threads = 8;
constexpr std::size_t most_threads = 512;

// The engine keeps its HTTP connection between two steps, and a live run on daily candles is
// silent for a day.
constexpr time_t keep_alive_seconds = 2 * 24 * 3600;

void listening_socket(socket_t socket) {
  const int on = 1;
#if defined(_WIN32)
  // SO_REUSEADDR on Windows would let a second program take the same port, and the engine
  // would reach either of them.
  setsockopt(socket, SOL_SOCKET, SO_EXCLUSIVEADDRUSE, reinterpret_cast<const char *>(&on),
             sizeof(on));
#else
  // Lets the port be taken again right after the program ended, and by no second program
  // while this one runs.
  setsockopt(socket, SOL_SOCKET, SO_REUSEADDR, &on, sizeof(on));
#endif
}

void refuse_browsers(httplib::Server &server) {
  // Before routing, so that a WebSocket is refused before the protocol switches.
  server.set_pre_routing_handler([](const httplib::Request &request, httplib::Response &response) {
    if (!request.has_header("Origin")) {
      return httplib::Server::HandlerResponse::Unhandled;
    }
    response.status = 403;
    response.set_content("Requests from a web page are not accepted", "text/plain");
    return httplib::Server::HandlerResponse::Handled;
  });
}

void serve_http(httplib::Server &server, Program &program) {
  server.set_payload_max_length(max_message);
  server.set_keep_alive_max_count((std::numeric_limits<std::size_t>::max)());
  server.set_keep_alive_timeout(keep_alive_seconds);
  // The reply to a step is small, and must not wait for more to send.
  server.set_tcp_nodelay(true);
  server.Post(".*", [&program](const httplib::Request &request, httplib::Response &response) {
    if (request.get_header_value("Content-Type").rfind("application/json", 0) != 0) {
      response.status = 415;
      response.set_content("This program speaks JSON; set the encoding of Remote to json",
                           "text/plain");
      return;
    }
    // The log has no other way to travel than in the reply.
    const Answer answer = program.answer(request.body, true);
    response.set_content(answer.reply.value_or(std::string()), "application/json");
  });
}

void serve_websocket(httplib::Server &server, Program &program) {
  // Engines up to 1.0.0-beta.4 read their side only while they wait for a reply. Between two
  // steps of a live run they do not answer a ping.
  server.set_websocket_ping_interval(0);
  server.set_websocket_max_message_length(max_message);
  server.WebSocket(
      ".*",
      [&program](const httplib::Request &, httplib::ws::WebSocket &socket) {
        // Without this the library ends a connection that was silent for five minutes.
        socket.set_read_timeout(0);
        std::string message;
        for (;;) {
          const auto kind = socket.read(message);
          if (kind == httplib::ws::Fail) {
            return;
          }
          if (kind == httplib::ws::Binary) {
            socket.close(httplib::ws::CloseStatus::UnsupportedData,
                         "this program speaks JSON; set the encoding of Remote to json");
            return;
          }
          const Answer answer = program.answer(message, false);
          for (const auto &entry : answer.log) {
            Json notification = Json::object();
            notification["jsonrpc"] = "2.0";
            notification["method"] = "log";
            notification["params"] = entry;
            socket.send(notification.dump(-1, ' ', false, Json::error_handler_t::replace));
          }
          if (answer.reply) {
            socket.send(*answer.reply);
          }
        }
      },
      [](const std::vector<std::string> &offered) -> std::string {
        for (std::string name : offered) {
          name.erase(0, name.find_first_not_of(" \t"));
          name.erase(name.find_last_not_of(" \t") + 1);
          if (name == subprotocol) {
            return name;
          }
        }
        return {};
      });
}

bool is_loopback(const std::string &host) {
  return host == "localhost" || host == "::1" || host.rfind("127.", 0) == 0;
}

volatile std::sig_atomic_t interrupted = 0;

extern "C" void on_interrupt(int) { interrupted = 1; }

} // namespace

struct Server::State {
  State(plugin::Entry entry, ServerOptions options, Json parameters)
      : program(std::move(entry), std::move(parameters)), options(std::move(options)) {}

  Program program;
  ServerOptions options;
  std::unique_ptr<httplib::Server> server;
  std::thread thread;
  int port = 0;
};

Server::Server(plugin::Entry entry, ServerOptions options, Json parameters)
    : state_(std::make_unique<State>(std::move(entry), std::move(options), std::move(parameters))) {
}

Server::~Server() { stop(); }

Server::Server(Server &&) noexcept = default;

Server &Server::operator=(Server &&other) noexcept {
  if (this != &other) {
    stop();
    state_ = std::move(other.state_);
  }
  return *this;
}

void Server::start() {
  State &state = *state_;
  if (state.server) {
    throw std::logic_error("the server is already started");
  }
  auto server = std::make_unique<httplib::Server>();
  server->new_task_queue = [] { return new httplib::ThreadPool(resident_threads, most_threads); };
  server->set_socket_options(listening_socket);
  refuse_browsers(*server);
  if (state.options.transport == Transport::http) {
    serve_http(*server, state.program);
  } else {
    serve_websocket(*server, state.program);
  }

  const std::string &host = state.options.host;
  int port = state.options.port;
  if (port == 0) {
    port = server->bind_to_any_port(host);
  } else if (!server->bind_to_port(host, port)) {
    port = -1;
  }
  if (port <= 0) {
    throw std::runtime_error(state.options.port == 0
                                 ? "no port on " + host + " could be taken"
                                 : "port " + std::to_string(state.options.port) + " on " + host +
                                       " could not be taken; another program may be using it");
  }
  state.port = port;
  state.server = std::move(server);
  state.thread = std::thread([listening = state.server.get()] { listening->listen_after_bind(); });
  state.server->wait_until_ready();
}

void Server::stop() noexcept {
  if (!state_ || !state_->server) {
    return;
  }
  state_->server->stop();
  if (state_->thread.joinable()) {
    state_->thread.join();
  }
  state_->server.reset();
}

std::string Server::url() const {
  if (!state_->server) {
    throw std::logic_error("the server has not been started");
  }
  const std::string &host = state_->options.host;
  return std::string(state_->options.transport == Transport::http ? "http" : "ws") + "://" +
         (host.find(':') != std::string::npos ? "[" + host + "]" : host) + ":" +
         std::to_string(state_->port) + "/";
}

const std::string &Server::name() const noexcept { return state_->program.name(); }

Program &Server::program() noexcept { return state_->program; }

int serve(plugin::Entry entry, ServerOptions options, Json parameters) {
  try {
    const bool open_to_others = !is_loopback(options.host);
    Server server(std::move(entry), std::move(options), std::move(parameters));
    server.start();
    std::printf("Serving %s at %s\n", server.name().c_str(), server.url().c_str());
    std::fflush(stdout);
    if (open_to_others) {
      std::fprintf(stderr,
                   "Other machines can reach this address, and nothing checks who they are.\n");
    }
    std::printf("Add the algorithm Remote to a simulation and give it this address. "
                "Ctrl+C stops.\n");
    std::fflush(stdout);

    interrupted = 0;
    const auto before = std::signal(SIGINT, on_interrupt);
    while (interrupted == 0) {
      std::this_thread::sleep_for(std::chrono::milliseconds(100));
    }
    std::signal(SIGINT, before);
    server.stop();
    return 0;
  } catch (const std::exception &error) {
    std::fprintf(stderr, "%s\n", error.what());
    return 1;
  }
}

} // namespace neurotrader
