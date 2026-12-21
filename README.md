# Neurotrader SDK for C++

The C++ library for writing Neurotrader algorithms. An algorithm written with it runs in two
forms from one source: as a plugin, a dynamic library that Neurotrader loads, and as a
standalone program that Neurotrader reaches over the network.

The SDK is under construction and has no release yet. The plugin form works: an algorithm
is a class, its parameters and indicators are declared in it, and one line makes the library
that Neurotrader loads. The standalone form is not written yet.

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

`examples/crossover` is a complete algorithm that also keeps state across a pause.

## A plugin

A plugin is a dynamic library. In CMake, the SDK is a subdirectory of the plugin's project,
and one function makes the library:

```cmake
cmake_minimum_required(VERSION 3.22)
project(my_strategies LANGUAGES CXX)

add_subdirectory(neurotrader-sdk-cpp)

neurotrader_add_plugin(my_strategies dip.cpp)
```

`neurotrader_add_plugin` names the plugin after its target, links the C++ runtime into the
library, and shows nothing of it but the six functions that Neurotrader calls. The library
therefore loads on a machine that has no compiler installed. The function also forbids the
compiler to fuse a multiplication and an addition into one instruction, which would give a
backtest other numbers on one processor than on another.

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
| `include/neurotrader/` | The class, the step, orders, indicators, parameters and the plugin form |
| `include/neurotrader/abi/` | The records and frames of the plugin boundary |
| `include/neurotrader/third_party/` | Code of other projects that the SDK carries with it |
| `src/` | The sources of the library |
| `examples/` | Example algorithms |
| `tests/` | The tests |
| `tests/frames/` | Frames recorded by the Rust SDK, which the tests compare against |
| `cmake/` | `neurotrader_add_plugin` and the formatting targets |

## Licence

The SDK is licensed under the Mozilla Public License 2.0. See `LICENSE`. It carries the
library JSON for Modern C++ by Niels Lohmann, which is under the MIT licence
(`include/neurotrader/third_party/`).
