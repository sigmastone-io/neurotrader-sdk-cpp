// SPDX-FileCopyrightText: 2026 Sigmastone OÜ
// SPDX-License-Identifier: MPL-2.0

#include "neurotrader/schedule.hpp"

#include <chrono>
#include <stdexcept>
#include <string>

#include "neurotrader/errors.hpp"

namespace neurotrader {

namespace {

constexpr std::int64_t day_ms = 24LL * 60 * 60 * 1000;
constexpr std::int64_t week_ms = 7 * day_ms;
// The Unix epoch was a Thursday, so the first Monday is four days after it.
constexpr std::int64_t monday_offset_ms = 4 * day_ms;

// The multiple of `width` that is not above `value`, also before the epoch.
constexpr std::int64_t floor_to(std::int64_t value, std::int64_t width) noexcept {
  const std::int64_t remainder = value % width;
  return value - (remainder < 0 ? remainder + width : remainder);
}

// The first day of the calendar month that holds `day`, both counted in days since the epoch.
// The arithmetic is that of the proleptic Gregorian calendar, in eras of 400 years.
constexpr std::int64_t first_of_month(std::int64_t day) noexcept {
  const std::int64_t shifted = day + 719468;
  const std::int64_t era = (shifted >= 0 ? shifted : shifted - 146096) / 146097;
  const std::int64_t day_of_era = shifted - era * 146097;
  const std::int64_t year_of_era =
      (day_of_era - day_of_era / 1460 + day_of_era / 36524 - day_of_era / 146096) / 365;
  const std::int64_t day_of_year =
      day_of_era - (365 * year_of_era + year_of_era / 4 - year_of_era / 100);
  // March is month 0 here, so that the leap day is the last day of the year.
  const std::int64_t month = (5 * day_of_year + 2) / 153;
  const std::int64_t day_of_month = day_of_year - (153 * month + 2) / 5;
  return day - day_of_month;
}

std::int64_t start_of(Period::Kind kind, std::int64_t millis) noexcept {
  switch (kind) {
  case Period::Kind::day:
    return floor_to(millis, day_ms);
  case Period::Kind::week:
    return floor_to(millis - monday_offset_ms, week_ms) + monday_offset_ms;
  default:
    return first_of_month(floor_to(millis, day_ms) / day_ms) * day_ms;
  }
}

// A whole number that is not negative, from a JSON number of either form.
std::optional<std::uint64_t> count_of(const Json &value) noexcept {
  if (value.is_number_unsigned()) {
    return value.get<std::uint64_t>();
  }
  if (value.is_number_integer()) {
    const auto number = value.get<std::int64_t>();
    if (number < 0) {
      return std::nullopt;
    }
    return static_cast<std::uint64_t>(number);
  }
  if (value.is_number_float()) {
    // A client that writes every number as a float sends 5.0 for 5.
    const double number = value.get<double>();
    if (number >= 0.0 && number < 9.0e15 &&
        static_cast<double>(static_cast<std::uint64_t>(number)) == number) {
      return static_cast<std::uint64_t>(number);
    }
  }
  return std::nullopt;
}

} // namespace

Period Period::candles(std::uint64_t count) {
  if (count == 0) {
    throw std::invalid_argument("a period in candles is at least one candle");
  }
  return Period(Kind::candles, count);
}

Json Period::to_json() const {
  switch (kind_) {
  case Kind::candles:
    return {{"candles", count_}};
  case Kind::day:
    return "day";
  case Kind::week:
    return "week";
  default:
    return "month";
  }
}

std::optional<Period> Period::from_json(const Json &value) noexcept {
  if (value.is_string()) {
    const auto &word = value.get_ref<const std::string &>();
    if (word == "day") {
      return day();
    }
    if (word == "week") {
      return week();
    }
    if (word == "month") {
      return month();
    }
    return std::nullopt;
  }
  if (value.is_object() && value.size() == 1) {
    const auto found = value.find("candles");
    if (found != value.end()) {
      const auto count = count_of(*found);
      if (count && *count > 0) {
        return Period(Kind::candles, *count);
      }
    }
  }
  return std::nullopt;
}

bool Schedule::is_due(Time at) noexcept {
  if (period_.kind() == Period::Kind::candles) {
    if (!started_) {
      started_ = true;
      since_ = 0;
      return true;
    }
    since_ += 1;
    if (since_ >= period_.count()) {
      since_ = 0;
      return true;
    }
    return false;
  }
  const auto millis = std::chrono::floor<std::chrono::milliseconds>(at).time_since_epoch().count();
  const std::int64_t start = start_of(period_.kind(), millis);
  started_ = true;
  if (current_ == start) {
    return false;
  }
  current_ = start;
  return true;
}

Json Schedule::to_json() const {
  Json state = Json::object();
  state["period"] = period_.to_json();
  state["current"] = current_ ? Json(*current_) : Json();
  state["since"] = since_;
  state["started"] = started_;
  return state;
}

Schedule Schedule::from_json(const Json &state) {
  const auto refuse = [&state]() -> Refusal {
    return Refusal("this is not the saved position of a schedule: " + state.dump());
  };
  if (!state.is_object() || !state.contains("period")) {
    throw refuse();
  }
  const auto period = Period::from_json(state["period"]);
  if (!period) {
    throw refuse();
  }
  Schedule schedule(*period);
  // What is left out is as it was before the first candle.
  if (const auto found = state.find("current"); found != state.end() && !found->is_null()) {
    if (!found->is_number_integer()) {
      throw refuse();
    }
    schedule.current_ = found->get<std::int64_t>();
  }
  if (const auto found = state.find("since"); found != state.end()) {
    const auto since = count_of(*found);
    if (!since) {
      throw refuse();
    }
    schedule.since_ = *since;
  }
  if (const auto found = state.find("started"); found != state.end()) {
    if (!found->is_boolean()) {
      throw refuse();
    }
    schedule.started_ = found->get<bool>();
  }
  return schedule;
}

} // namespace neurotrader
