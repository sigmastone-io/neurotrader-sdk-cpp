# Neurotrader SDK for C++

This repository holds the C++ library for writing Neurotrader algorithms. Neurotrader is a
desktop application that tests trading algorithms on historical market data and runs them on a
live market. An algorithm written with the library runs in two forms from one source: as a
plugin, a dynamic library that Neurotrader loads, and as a standalone program that Neurotrader
reaches over the network. The library is for authors of algorithms. To start an algorithm of your
own, copy
[neurotrader-plugin-skeleton-cpp](https://github.com/sigmastone-io/neurotrader-plugin-skeleton-cpp),
which is a complete plugin project, and use this page as the reference.

An algorithm is a class. Its parameters and indicators are declared in it, one line makes the
library that Neurotrader loads, and one line makes the program that it reaches. The SDK is
released together with Neurotrader, and both are in beta. The section [Versions](#versions) says
which release of the SDK goes with which release of Neurotrader.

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
                       nt::param("spend", 100.0).range(10.0, 1000.0).describe("Cash of one order")},
    };
  }

  explicit Dip(const nt::Parameters &parameters)
      : period_(parameters.get<int>("period")), spend_(nt::from_f64(parameters.get<double>("spend"))) {}

  std::vector<nt::Indicator> indicators() const override { return {nt::sma("average", period_)}; }

  void setup(std::span<const nt::Ticker> tickers) override { ticker_ = tickers.front(); }

  std::vector<nt::Action> step(const nt::Step &step) override {
    const auto candle = step.candle(ticker_);
    const auto average = step.indicator("average");
    if (candle && average && candle->close_f64 < *average && step.open_orders().empty()) {
      if (const auto quantity = rules(ticker_).affordable(spend_, candle->close)) {
        return {nt::buy(ticker_, *quantity)};
      }
    }
    return {};
  }

private:
  int period_;
  nt::Decimal spend_;
  nt::Ticker ticker_;
};

NEUROTRADER_EXPORT_ALGORITHMS(Dip);
```

Four things in it are worth a sentence each.

Neurotrader computes the indicators. The algorithm declares them in `indicators()` and reads
their values from the step, so an average is the same number here as in every other
algorithm. A value is empty while its indicator is still warming up.

The price is compared with the average as a double, and the order is sized with the exact price.
The next section says why there are two.

The parameters are listed in the definition, each with its default and the range of values
that are sensible to try. Neurotrader shows them in a form and offers a sweep over a range.
The SDK checks what a user configured before the constructor runs, so the constructor reads
values that fit.

An algorithm declines by throwing `neurotrader::Refusal`, and the user reads its message. Any
other exception counts as a defect in the algorithm: Neurotrader reports it and ends the run.
No exception leaves the library.

`examples/crossover` is a complete algorithm that also keeps state across a pause, built in
both forms.

## Prices and quantities

A price, a quantity, a balance and a fee are exact decimals, of the type `neurotrader::Decimal`.
Binary floating point cannot hold most decimal fractions: divided by a step of 0.00001, a double
of 0.00029 gives 28 whole steps and not 29. A volume, an indicator, a leverage and a margin level
are statistics, and stay `double`.

`Decimal` is `boost::decimal::decimal128_t` of the library Boost.Decimal, which the SDK carries.
It has the usual operators, and is made of a whole number, of a whole number and an exponent, or of
text: `nt::Decimal(5)`, `nt::Decimal(1, -2)`, `nt::Decimal("0.01")`. Whole numbers mix with it, as in
`amount * 2`. A double does not: a sum or a comparison of the two does not compile. Two functions
convert between them, with the same results in every SDK of Neurotrader:

- `nt::from_f64(value)` gives the shortest decimal that reads back as the same double. A parameter
  of 0.1 becomes one tenth.
- `nt::to_f64(value)` gives the nearest double.

The library has conversions of its own, such as `nt::Decimal(0.1)`. They follow its rules and not
those of the SDK, so use the two functions.

A candle has each price in both types. `close` is for a decision, such as whether a stop was
reached, and `close_f64` is for a comparison with an indicator.

A venue takes an order only if its price is on a tick, its quantity is on a step, and it is large
enough. `rules(ticker)` answers these rules from `setup` on, as `nt::InstrumentRules`, and has the
operations that size an order by them:

| Operation | Answer |
|---|---|
| `affordable(cash, price)` | The largest quantity that the cash pays for, or empty if the venue takes no order this small |
| `sellable(balance, price)` | What one order can sell of a balance, or empty in the same case |
| `floor_quantity(quantity)` | The largest multiple of the step that is not above the quantity |
| `price(value, rounding)` | The value on the tick, in the direction given: `nt::Rounding::down`, `up` or `nearest` |
| `tick_at(price)`, `is_on_tick(price)` | The tick that applies at a price, and whether the price is on it |
| `notional(quantity, price)` | The exact product |

`price` also takes a double, because the price of an order often comes from an indicator:

```cpp
nt::sell(ticker_, held, nt::stop_loss(rules(ticker_).price(*average * 0.95, nt::Rounding::down)))
```

A rule that the venue did not publish is empty. An operation that needs it throws
`nt::RulesError`, whose `reason()` says what is missing.

Three properties of `Decimal` are worth knowing:

- The operators keep 34 digits and round what is longer, such as a third. An amount of an order has
  at most 28 decimal places and 28 digits. The SDK never rounds one: it throws
  `std::invalid_argument` for an amount that does not fit, and the operations above give amounts
  that do.
- `std::cout << amount` prints six digits, as for a double. `nt::to_string(amount)` gives them all.
- The header of the SDK includes the type alone. Include `<boost/decimal.hpp>` for the mathematical
  functions of the library.

In a test of an algorithm, `set_rules` gives an instrument the rules that the engine would give it:

```cpp
algorithm.set_rules({{ticker.id, {.price_tick = nt::Decimal("0.01"),
                                  .quantity_step = nt::Decimal("0.00001")}}});
```

## Schedules

Some algorithms act at intervals of the calendar and not at every candle: they buy once a month,
or rebalance once a week. A count of candles cannot say this. Thirty candles are a month on daily
data and half an hour on minute data, and they never line up with the first of a month. The SDK
therefore has a period, which is a setting of the algorithm, and a schedule, which the algorithm
asks at every candle.

A `nt::Period` is the first candle of every day, of every week or of every calendar month, in UTC,
or every so many candles: `nt::Period::day()`, `week()`, `month()` and `candles(5)`. A week starts
on Monday. A period is a parameter like any other, and Neurotrader shows the field for it that its
own periodic algorithms have:

```cpp
.parameters = {nt::param("every", nt::Period::month()).describe("When to buy")}
```

A `nt::Schedule` is made of the period, and `is_due` answers whether a candle is the first one of
a period that the algorithm has not acted on yet:

```cpp
explicit Saver(const nt::Parameters &parameters) : schedule_(parameters.get<nt::Period>("every")) {}

std::vector<nt::Action> step(const nt::Step &step) override {
  const auto candle = step.candle(ticker_);
  if (!candle || !schedule_.is_due(candle->open_time)) {
    return {};
  }
  // This candle opens a new month.
}
```

Call `is_due` once for every candle, because the call moves the schedule on. The first candle of a
run is always due, so a monthly rule begins in the month in which the run begins. The boundary is
read from the time of the candle, so a monthly rule means the same on daily and on hourly data, and
data with a missing day still acts on the first candle that the period has.

The position of a schedule is part of what a paused run has to remember. Without it, a resumed run
would buy a second time in the same month. `to_json` gives the schedule with its position for
`store_state`, and `nt::Schedule::from_json` reads it back in `restore_state`.

## Order groups

An algorithm often protects a position with two orders, of which only one may trade: a take profit
above the price and a stop loss below it. Orders that carry the same group are such alternatives.
When the broker executes one of them, it withdraws the others.

```cpp
const nt::Id group = random().id();
return {nt::sell(ticker_, held, nt::take_profit(target), {.oco_group = group}),
        nt::sell(ticker_, held, nt::stop_loss(floor), {.oco_group = group})};
```

`random().id()` makes the id of a new group. It comes from the generator that Neurotrader seeds, so
a run that is repeated makes the same ids. Use that generator for every random decision of an
algorithm, for the same reason: `random().chance(0.5)`, `below(10)` and `uniform()` give the same
values whenever a run is repeated with its recorded seed.

## A plugin

A plugin is a dynamic library. In CMake, the project fetches the SDK, and one function makes
the library:

```cmake
cmake_minimum_required(VERSION 3.22)
project(my_strategies LANGUAGES CXX)

include(FetchContent)
FetchContent_Declare(
  neurotrader_sdk
  URL https://github.com/sigmastone-io/neurotrader-sdk-cpp/releases/download/v0.1.0-beta.6/neurotrader-sdk-cpp-0.1.0-beta.6.tar.gz
  URL_HASH SHA256=<the checksum that the release states>)
FetchContent_MakeAvailable(neurotrader_sdk)

neurotrader_add_plugin(my_strategies dip.cpp)
```

The library is named after the plugin and is at the top of the build folder, whatever CMake
generates for: `build/my_strategies.dll` on Windows, `build/my_strategies.so` on Linux and
`build/my_strategies.dylib` on macOS. That is where the engine looks for the plugin of a
project that is linked to it.

Every release carries a source archive and its checksum, and the notes of the release give
these lines with both filled in. The releases are listed at
<https://github.com/sigmastone-io/neurotrader-sdk-cpp/releases>. The SDK is compiled together
with the plugin, by the same compiler and with the same settings, so there is no binary of the
SDK to match.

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

## Versions

A release of the SDK has the version of the release of Neurotrader that it is made for: the SDK
0.1.0-beta.6 is for Neurotrader 0.1.0-beta.6. If the SDK is released again before the next release
of Neurotrader, the version gets one more number, as in 0.1.0-beta.6.1.

**Build a plugin with the SDK that is made for the Neurotrader that runs it.** A plugin carries the
version of the SDK that it was built with, and Neurotrader reads that version when it loads the
plugin. It refuses a plugin whose SDK was made for another release of Neurotrader and names both
versions. Neurotrader 0.1.0-beta.6 therefore loads a plugin that was built with the SDK 0.1.0-beta.6
or 0.1.0-beta.6.1, and no other. When you move to another release of Neurotrader, change the release
of the SDK in your project, build the plugin again and add the new file to Neurotrader.

Two more numbers decide whether an algorithm and Neurotrader can work together.

The first is the version of the plugin interface, which covers the six functions that a plugin
exports and the layout of the records that cross them. This release writes version 3, and
`neurotrader::plugin::abi_version` holds the number. Neurotrader reads it before anything else and
loads a plugin only if the number is its own.

The second is the version of the remote protocol, which a standalone program speaks. This release
speaks version 2, and `neurotrader::protocol_version` holds the number. Neurotrader offers the
versions that it speaks when it opens a session, and a program refuses a session that offers
none of its own, with a message that names both.

Until version 1.0, a release may change what an algorithm is written against. The notes of each
release say what changed.

## Requirements

- A C++20 compiler: Visual Studio 2022 or later, g++ 11 or later, clang 14 or later, or Apple
  clang. Its library has to read and write a `double` with `std::from_chars` and `std::to_chars`.
  The SDK is tested with Apple clang 21.
- CMake 3.22 or later.

## Build and test

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
```

The tests need doctest. CMake downloads its one header into the build folder and checks it
against a checksum.

On Windows, Visual Studio does not put its CMake on the path. Run the commands in a
"Developer PowerShell for VS", or open the folder in Visual Studio. CMake there writes a build
for several configurations, and `--config Release` and `-C Release` choose one of them. Where
CMake writes a build for one configuration, as it does with Make and Ninja, the two options
change nothing.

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
| `include/neurotrader/` | The class, the step, orders, amounts, rules, indicators, parameters, schedules and the two forms |
| `include/neurotrader/abi/` | The records and frames of the plugin boundary |
| `include/neurotrader/third_party/` | Code of other projects that the SDK carries with it |
| `src/` | The sources of the library |
| `examples/` | Example algorithms |
| `tests/` | The tests |
| `tests/frames/` | Frames recorded by the Rust SDK, which the tests compare against |
| `tests/consumer/` | A small project that uses the SDK from outside, which CI builds |
| `src/third_party/` | Code of another project that only the sources use |
| `cmake/` | `neurotrader_add_plugin`, `neurotrader_add_program`, the install rules and the formatting targets |

## Related repositories

The SDK is one of three SDKs for Neurotrader algorithms.
[neurotrader-sdk](https://github.com/sigmastone-io/neurotrader-sdk) is the SDK for Rust, and it
defines the binary records that all three read and write. The files in `tests/frames/` are copies
of its recorded payloads.
[neurotrader-sdk-python](https://github.com/sigmastone-io/neurotrader-sdk-python) is the SDK for
Python.
[neurotrader-plugin-skeleton-cpp](https://github.com/sigmastone-io/neurotrader-plugin-skeleton-cpp)
is a complete plugin project that is built with this SDK, with an example algorithm and its tests.

## Documentation and help

The documentation of Neurotrader is at <https://docs.neurotrader.sigmastone.io>. It has no page
about algorithms in C++ yet, so this page and the README of the skeleton are the documentation of
the SDK. Two pages of the site are useful all the same.
[Plugin upload](https://docs.neurotrader.sigmastone.io/guides/plugin-upload/) describes the
**Algorithms** page of the application, where a plugin is added, built and removed, and
[Remote algorithms](https://docs.neurotrader.sigmastone.io/developer/remote-algorithms/) describes
the protocol that the standalone form speaks.

If you find a defect in the SDK or a gap in this documentation, open an issue at
<https://github.com/sigmastone-io/neurotrader-sdk-cpp/issues>. A question about the application
itself goes to support@sigmastone.io. Do not report a security problem in an issue, because an
issue is public. [SECURITY.md](SECURITY.md) describes how to report one in private.

## Contributing

[CONTRIBUTING.md](CONTRIBUTING.md) says how to propose a change, which rules a change follows and
what belongs in the SDK. At present we take proposals as issues, and we do not yet merge pull
requests from outside Sigmastone. Everyone who takes part is expected to follow the
[code of conduct](CODE_OF_CONDUCT.md).

## Licence

The SDK is licensed under the Mozilla Public License 2.0. See `LICENSE`. It carries the
library JSON for Modern C++ by Niels Lohmann, which is under the MIT licence
(`include/neurotrader/third_party/`), the library Boost.Decimal by Matt Borland and Christopher
Kormanyos, which is under the Boost Software License 1.0 (in the same folder), and the library
cpp-httplib by Yuji Hirose, which is under
the MIT licence as well (`src/third_party/`).
