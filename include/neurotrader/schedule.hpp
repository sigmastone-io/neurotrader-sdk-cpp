// SPDX-FileCopyrightText: 2026 Sigmastone OÜ
// SPDX-License-Identifier: MPL-2.0

// When a periodic algorithm acts.
//
// "Every thirty candles" is not what a monthly contribution means: it is a month on daily data
// and half an hour on minute data, and it lines up with the calendar on neither. A calendar
// rule is therefore stated as a calendar, and its boundary is read from the time of the candle
// and not from a count. Data with a hole in it, such as a market that was closed, then still
// acts on the first candle of each period.
//
// An algorithm takes a `Period` as a parameter and keeps a `Schedule`:
//
//   .parameters = {nt::param("every", nt::Period::month()).describe("When to buy")}
//
//   explicit Saver(const nt::Parameters &parameters)
//       : schedule_(parameters.get<nt::Period>("every")) {}
//
//   std::vector<nt::Action> step(const nt::Step &step) override {
//     const auto candle = step.candle(ticker_);
//     if (!candle || !schedule_.is_due(candle->open_time)) {
//       return {};
//     }
//     ...
//   }
//
// The position of a schedule belongs in `store_state`. A resumed run that forgot it would buy
// twice in one month, or skip one.
//
// The periods, their meaning and the saved form are those of the Rust SDK and of Neurotrader's
// own algorithms.

#pragma once

#include <cstdint>
#include <optional>

#include "neurotrader/json.hpp"
#include "neurotrader/market.hpp"

namespace neurotrader {

// How often a periodic algorithm acts.
//
// The three calendar periods are the first candle of a new day, of a new week, which starts on
// Monday, and of a new calendar month, all in UTC. They mean the same on every candle interval.
//
// A period in candles is a count and nothing else. An algorithm is not told the interval of its
// run, so a number of candles is no length of time.
class Period {
public:
  enum class Kind { candles, day, week, month };

  // The first candle of every calendar month, which is what a periodic contribution usually
  // means.
  constexpr Period() noexcept = default;

  // Every `count`th candle, with the first one due. One is every candle. Throws
  // `std::invalid_argument` for zero.
  static Period candles(std::uint64_t count);
  // The first candle of every day.
  static constexpr Period day() noexcept { return Period(Kind::day, 0); }
  // The first candle of every week. A week starts on Monday.
  static constexpr Period week() noexcept { return Period(Kind::week, 0); }
  // The first candle of every calendar month.
  static constexpr Period month() noexcept { return Period(Kind::month, 0); }

  constexpr Kind kind() const noexcept { return kind_; }
  // The number of candles of a period in candles, and zero for a calendar period.
  constexpr std::uint64_t count() const noexcept { return count_; }

  // What a user configures: "day", "week", "month" or {"candles": 5}.
  Json to_json() const;
  // Reads what `to_json` writes, or nothing for any other value.
  static std::optional<Period> from_json(const Json &value) noexcept;

  friend constexpr bool operator==(const Period &, const Period &) noexcept = default;

private:
  constexpr Period(Kind kind, std::uint64_t count) noexcept : kind_(kind), count_(count) {}

  Kind kind_ = Kind::month;
  std::uint64_t count_ = 0;
};

// A period, and how far an instance has come in it.
class Schedule {
public:
  explicit constexpr Schedule(Period period = Period::month()) noexcept : period_(period) {}

  constexpr Period period() const noexcept { return period_; }

  // Whether `at` is in a period that the schedule has not acted on yet. `at` is the open time
  // of the candle.
  //
  // Call it once for every candle. The call moves the schedule on, whatever it answers. The
  // first candle of a run is always due: a monthly contribution begins in the month in which
  // the run begins.
  bool is_due(Time at) noexcept;

  // The schedule with its position, for `store_state`.
  Json to_json() const;
  // Reads what `to_json` wrote, for `restore_state`. Throws `Refusal` for any other value.
  static Schedule from_json(const Json &state);

  friend constexpr bool operator==(const Schedule &, const Schedule &) noexcept = default;

private:
  Period period_;
  // The start of the period of the last due candle, in milliseconds since the Unix epoch, for
  // a calendar period. Empty before the first candle.
  std::optional<std::int64_t> current_;
  // How many candles came after the last due one, for a period in candles.
  std::uint64_t since_ = 0;
  // Whether any candle came at all.
  bool started_ = false;
};

} // namespace neurotrader
