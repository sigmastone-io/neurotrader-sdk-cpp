# Neurotrader SDK for C++

The C++ library for writing Neurotrader algorithms. An algorithm written with it runs in two
forms from one source: as a plugin, a dynamic library that Neurotrader loads, and as a
standalone program that Neurotrader reaches over the network.

The SDK is under construction and has no release yet. Both forms work: an algorithm is a
class, its parameters and indicators are declared in it, one line makes the library that
Neurotrader loads, and one line makes the program that it reaches.

## An algorithm

An algorithm derives from `neurotrader::Algorithm` and writes `step`, which Neurotrader calls
at every time boundary of a run. `step` reads the candle, the balances, the open orders and
the indicators, and returns the orders to place.

```cpp
#include <neurotrader.hpp>

namespace nt = neurotrader;

class Dip : public nt::Algorithm {
public:
  static nt::Definition definition() {
    return {
        .id = "00000000-0000-4000-8000-000000000000", // a UUID of your own, which never changes
        .name = "Dip",
        .description = "Buys when the price falls below its average.",
        .categories = {nt::Category::technical_analysis},
        .parameters = {nt::param("period", 20).range(2, 200).describe("Candles in the average"),
                       nt::param("quantity", 0.01).range(0.001, 1.0)},
    };
  }

  explicit Dip(const nt::Parameters &parameters)
      : period_(parameters.get<int>("period")), quantity_(parameters.get<double>("quantity")) {}

  std::vector<nt::Indicator> indicators() const override { return {nt::sma("average", period_)}; }

  void setup(std::span<const nt::Ticker> tickers) override { ticker_ = tickers.front(); }

  std::vector<nt::Action> step(const nt::Step &step) override {
    const auto candle = step.candle(ticker_);
    const auto average = step.indicator("average");
    if (candle && average && candle->close < *average && step.open_orders().empty()) {
      return {nt::buy(ticker_, quantity_)};
    }
    return {};
  }

private:
  int period_;
  double quantity_;
  nt::Ticker ticker_;
};

NEUROTRADER_EXPORT_ALGORITHMS(Dip);
```

Three things in it are worth a sentence each.

Neurotrader computes the indicators. The algorithm declares them in `indicators()` and reads
their values from the step, so an average is the same number here as in every other
algorithm. A value is empty while its indicator is still warming up.

The parameters are listed in the definition, each with its default and the range of values
that are sensible to try. Neurotrader shows them in a form and offers a sweep over a range.
The SDK checks what a user configured before the constructor runs, so the constructor reads
values that fit.

An algorithm declines by throwing `neurotrader::Refusal`, and the user reads its message. Any
other exception counts as a defect in the algorithm: Neurotrader reports it and ends the run.
No exception leaves the library.

`examples/crossover` is a complete algorithm that also keeps state across a pause, built in
both forms.

## A plugin

A plugin is a dynamic library. In CMake, the project fetches the SDK, and one function makes
the library:

```cmake
cmake_minimum_required(VERSION 3.22)
project(my_strategies LANGUAGES CXX)

include(FetchContent)
FetchContent_Declare(
  neurotrader_sdk
  URL https://github.com/sigmastone-io/neurotrader-sdk-cpp/releases/download/v0.1.0/neurotrader-sdk-cpp-0.1.0.tar.gz
  URL_HASH SHA256=<the checksum that the release states>)
FetchContent_MakeAvailable(neurotrader_sdk)

neurotrader_add_plugin(my_strategies dip.cpp)
```

The library is named after the plugin and is at the top of the build folder, whatever CMake
generates for: `build/my_strategies.dll` on Windows, `build/my_strategies.so` on Linux and
`build/my_strategies.dylib` on macOS. That is where the engine looks for the plugin of a
project that is linked to it.

Every release carries a source archive and its checksum, and the notes of the release give
these lines with both filled in. The SDK is compiled together with the plugin, by the same
compiler and with the same settings, so there is no binary of the SDK to match. Until the
first release, clone the repository beside the project and use
`add_subdirectory(neurotrader-sdk-cpp)` in place of the four lines that fetch.

`neurotrader_add_plugin` names the plugin after its target, links the C++ runtime into the
library, and shows nothing of it but the six functions that Neurotrader calls. The library
therefore loads on a machine that has no compiler installed. The function also forbids the
compiler to fuse a multiplication and an addition into one instruction, which would give a
backtest other numbers on one processor than on another.

## A program

The same class also runs as a program of its own, which is convenient while an algorithm is
being written: it starts in a debugger, and a change needs no upload. The program serves the
algorithm, and Neurotrader reaches it through its algorithm `Remote`.

```cpp
#include "dip.hpp"

int main() { return neurotrader::serve<Dip>(); }
```

```cmake
neurotrader_add_program(dip_program main.cpp)
```

The program prints an address, `http://127.0.0.1:9000/` unless told otherwise. In Neurotrader,
add the algorithm `Remote` to a simulation and give it that address. Every run that uses it is
a session of its own with the program, which serves until Ctrl+C.

`serve` takes the port, the host and the transport, and the values of the parameters that
differ from their defaults:

```cpp
return nt::serve<Dip>({.port = 9100, .transport = nt::Transport::websocket},
                      {{"period", 50}});
```

A WebSocket is faster for a backtest, because a step is one message on a connection that
stays open.

Nothing in the protocol checks who is calling. The program therefore listens on the loopback
address, where only programs on the same machine reach it, and it refuses requests that come
from a web page. A host other than the loopback address opens the algorithm to every machine
that can reach it.

## Requirements

- A C++20 compiler: Visual Studio 2022 or later, g++ 11 or later, or Apple clang.
- CMake 3.22 or later.

## Build and test

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build --output-on-failure
```

The tests need doctest. CMake downloads its one header into the build folder and checks it
against a checksum.

On Windows, Visual Studio does not put its CMake on the path. Run the commands in a
"Developer PowerShell for VS", or open the folder in Visual Studio.

## Install

A project of an author's does not need an installed SDK: it fetches the sources, as above.
The install rules are for whoever packages the SDK for a system.

```bash
cmake --install build --prefix /usr/local
```

A project then finds the SDK with `find_package(neurotrader_sdk CONFIG REQUIRED)`, and has
`neurotrader::sdk`, `neurotrader_add_plugin` and `neurotrader_add_program` as it has them after
fetching. What is installed is the library as that build compiled it, so the project has to
use the same compiler, and on Windows the same configuration, Release or Debug.

## Code style

The sources are formatted with clang-format 22, in the LLVM style with lines of up to 100
columns (`.clang-format`). The output of clang-format differs between major versions, so use
version 22. Where CMake finds clang-format, it offers two targets:

```bash
cmake --build build --target format        # rewrite the sources
cmake --build build --target format-check  # fail if a source is not formatted
```

Functions, variables and namespaces are written in `snake_case`, and types in `PascalCase`.

## Layout

| Path | Contents |
|---|---|
| `include/neurotrader.hpp` | Everything an algorithm needs, in one header |
| `include/neurotrader/` | The class, the step, orders, indicators, parameters and the two forms |
| `include/neurotrader/abi/` | The records and frames of the plugin boundary |
| `include/neurotrader/third_party/` | Code of other projects that the SDK carries with it |
| `src/` | The sources of the library |
| `examples/` | Example algorithms |
| `tests/` | The tests |
| `tests/frames/` | Frames recorded by the Rust SDK, which the tests compare against |
| `tests/consumer/` | A small project that uses the SDK from outside, which CI builds |
| `src/third_party/` | Code of another project that only the sources use |
| `cmake/` | `neurotrader_add_plugin`, `neurotrader_add_program`, the install rules and the formatting targets |

## Licence

The SDK is licensed under the Mozilla Public License 2.0. See `LICENSE`. It carries the
library JSON for Modern C++ by Niels Lohmann, which is under the MIT licence
(`include/neurotrader/third_party/`), and the library cpp-httplib by Yuji Hirose, which is under
the MIT licence as well (`src/third_party/`).
