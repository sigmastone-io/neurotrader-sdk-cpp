// SPDX-FileCopyrightText: 2026 Sigmastone OÜ
// SPDX-License-Identifier: MPL-2.0

// Schedules: when a periodic algorithm acts, and what a pause keeps of it.

#include <chrono>
#include <cstdint>
#include <stdexcept>
#include <vector>

#include <doctest/doctest.h>

#include "neurotrader.hpp"

namespace nt = neurotrader;

namespace {

// Days since the Unix epoch of the dates the tests name.
constexpr std::int64_t december_31_1969 = -1;
constexpr std::int64_t february_1_2024 = 19754;
constexpr std::int64_t february_29_2024 = 19782;
constexpr std::int64_t march_1_2024 = 19783;
constexpr std::int64_t january_1_2026 = 20454; // a Thursday
constexpr std::int64_t january_4_2026 = 20457; // a Sunday
constexpr std::int64_t january_5_2026 = 20458; // a Monday
constexpr std::int64_t january_31_2026 = 20484;
constexpr std::int64_t february_1_2026 = 20485;

nt::Time at(std::int64_t day, std::int64_t hour = 0, std::int64_t minute = 0) {
  return nt::Time(std::chrono::hours(day * 24 + hour) + std::chrono::minutes(minute));
}

// Which of the times a schedule answers as due, as their positions.
std::vector<std::size_t> due(nt::Schedule schedule, const std::vector<nt::Time> &times) {
  std::vector<std::size_t> positions;
  for (std::size_t position = 0; position < times.size(); ++position) {
    if (schedule.is_due(times[position])) {
      positions.push_back(position);
    }
  }
  return positions;
}

} // namespace

TEST_CASE("the first candle of a run is due, whatever the period") {
  for (const auto period :
       {nt::Period::day(), nt::Period::week(), nt::Period::month(), nt::Period::candles(7)}) {
    nt::Schedule schedule(period);
    CHECK(schedule.is_due(at(january_4_2026, 13, 30)));
    CHECK_FALSE(schedule.is_due(at(january_4_2026, 13, 31)));
  }
}

TEST_CASE("a calendar period is read from the time of the candle, on any interval") {
  // Hourly candles across a month's end, and daily ones: the same month begins in both.
  const std::vector<nt::Time> hourly = {at(january_31_2026, 22), at(january_31_2026, 23),
                                        at(february_1_2026, 0), at(february_1_2026, 1)};
  CHECK(due(nt::Schedule(nt::Period::month()), hourly) == std::vector<std::size_t>{0, 2});
  CHECK(due(nt::Schedule(nt::Period::day()), hourly) == std::vector<std::size_t>{0, 2});
  const std::vector<nt::Time> daily = {at(january_1_2026), at(january_4_2026), at(january_5_2026),
                                       at(january_31_2026), at(february_1_2026)};
  CHECK(due(nt::Schedule(nt::Period::month()), daily) == std::vector<std::size_t>{0, 4});
  // A week starts on Monday.
  CHECK(due(nt::Schedule(nt::Period::week()), daily) == std::vector<std::size_t>{0, 2, 3});
  CHECK(due(nt::Schedule(nt::Period::day()), daily) == std::vector<std::size_t>{0, 1, 2, 3, 4});
}

TEST_CASE("a month has the days its year gives it, also before 1970") {
  const std::vector<nt::Time> leap = {at(february_1_2024), at(february_29_2024, 23, 59),
                                      at(march_1_2024)};
  CHECK(due(nt::Schedule(nt::Period::month()), leap) == std::vector<std::size_t>{0, 2});
  const std::vector<nt::Time> early = {at(december_31_1969, 23), at(0)};
  CHECK(due(nt::Schedule(nt::Period::month()), early) == std::vector<std::size_t>{0, 1});
  CHECK(due(nt::Schedule(nt::Period::week()), early) == std::vector<std::size_t>{0});
}

TEST_CASE("data with a hole in it still acts on the first candle of each period") {
  // No candle on the first of February: the next one there is opens the month.
  const std::vector<nt::Time> holed = {at(january_31_2026), at(february_1_2026 + 2),
                                       at(february_1_2026 + 3)};
  CHECK(due(nt::Schedule(nt::Period::month()), holed) == std::vector<std::size_t>{0, 1});
}

TEST_CASE("a period in candles counts candles and nothing else") {
  const std::vector<nt::Time> seven(7, at(january_1_2026));
  CHECK(due(nt::Schedule(nt::Period::candles(3)), seven) == std::vector<std::size_t>{0, 3, 6});
  CHECK(due(nt::Schedule(nt::Period::candles(1)), seven).size() == 7);
  CHECK_THROWS_AS(nt::Period::candles(0), std::invalid_argument);
}

TEST_CASE("a period is written as a user configures it") {
  CHECK(nt::Period::day().to_json() == "day");
  CHECK(nt::Period::week().to_json() == "week");
  CHECK(nt::Period().to_json() == "month");
  CHECK(nt::Period::candles(5).to_json() == nt::Json::parse(R"({"candles": 5})"));
  CHECK(nt::Period::from_json("week") == nt::Period::week());
  CHECK(nt::Period::from_json(nt::Json::parse(R"({"candles": 5.0})")) == nt::Period::candles(5));
  for (const char *wrong : {R"("year")", R"({"candles": 0})", R"({"candles": -1})",
                            R"({"candles": 1.5})", R"({"candles": 2, "days": 1})", "3", "null"}) {
    CAPTURE(wrong);
    CHECK_FALSE(nt::Period::from_json(nt::Json::parse(wrong)).has_value());
  }
}

TEST_CASE("a paused schedule goes on where it was") {
  nt::Schedule monthly(nt::Period::month());
  monthly.is_due(at(january_1_2026, 9));
  // The form every SDK of Neurotrader writes, with the start of the period in milliseconds.
  CHECK(monthly.to_json() == nt::Json::parse(R"({"period": "month", "current": 1767225600000,
                                                 "since": 0, "started": true})"));
  auto resumed = nt::Schedule::from_json(monthly.to_json());
  CHECK(resumed == monthly);
  CHECK_FALSE(resumed.is_due(at(january_31_2026)));
  CHECK(resumed.is_due(at(february_1_2026)));

  nt::Schedule counted(nt::Period::candles(3));
  counted.is_due(at(0));
  counted.is_due(at(0));
  CHECK(counted.to_json() == nt::Json::parse(R"({"period": {"candles": 3}, "current": null,
                                                 "since": 1, "started": true})"));
  auto second = nt::Schedule::from_json(counted.to_json());
  CHECK_FALSE(second.is_due(at(0)));
  CHECK(second.is_due(at(0)));

  // What is left out is as it was before the first candle.
  CHECK(nt::Schedule::from_json(nt::Json::parse(R"({"period": "day"})")) ==
        nt::Schedule(nt::Period::day()));
  for (const char *wrong :
       {R"("month")", R"({"current": 1})", R"({"period": "year"})",
        R"({"period": "day", "current": "soon"})", R"({"period": "day", "since": -1})",
        R"({"period": "day", "started": 1})"}) {
    CAPTURE(wrong);
    CHECK_THROWS_AS(nt::Schedule::from_json(nt::Json::parse(wrong)), nt::Refusal);
  }
}
