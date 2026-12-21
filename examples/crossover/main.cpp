// SPDX-FileCopyrightText: 2026 Sigmastone OÜ
// SPDX-License-Identifier: MPL-2.0

// The crossover as a program, which Neurotrader reaches through the algorithm `Remote`:
//
//   crossover_program                    serves over HTTP on port 9000
//   crossover_program websocket 9100     serves over a WebSocket on port 9100

#include <cstdlib>
#include <string_view>

#include "crossover.hpp"

int main(int argc, char **argv) {
  nt::ServerOptions options;
  if (argc > 1 && std::string_view(argv[1]) == "websocket") {
    options.transport = nt::Transport::websocket;
  }
  if (argc > 2) {
    options.port = std::atoi(argv[2]);
  }
  return nt::serve<Crossover>(options);
}
