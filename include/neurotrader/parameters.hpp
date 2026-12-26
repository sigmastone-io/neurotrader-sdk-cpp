// SPDX-FileCopyrightText: 2026 Sigmastone OÜ
// SPDX-License-Identifier: MPL-2.0

// The parameters of an algorithm: what the catalog says about each, and the values of one
// instance.
//
// An algorithm lists its parameters in its definition and reads their values in its
// constructor:
//
//   static nt::Definition definition() {
//     return {.id = "...", .name = "Crossover",
//             .parameters = {nt::param("fast", 9).range(2, 200).describe("The fast average"),
//                            nt::param("slow", 21).range(2, 400)}};
//   }
//
//   explicit Crossover(const nt::Parameters &parameters)
//       : fast_(parameters.get<int>("fast")), slow_(parameters.get<int>("slow")) {}
//
// The SDK checks what a user configured before the constructor runs: a parameter that is not
// listed, a value of another type, and a value outside its range or its choices are refused
// with a message for the user. A parameter that was left out has its default.

#pragma once

#include <concepts>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

#include "neurotrader/json.hpp"
#include "neurotrader/schedule.hpp"

namespace neurotrader {

namespace detail {

template <class T>
concept ParameterValue = std::same_as<T, bool> || std::integral<T> || std::floating_point<T> ||
                         std::same_as<T, Period> || std::convertible_to<T, std::string_view>;

// The JSON Schema type of a C++ type. A period has none of its own, and is called "period".
template <ParameterValue T> constexpr const char *schema_type() noexcept {
  if constexpr (std::same_as<T, Period>) {
    return "period";
  } else if constexpr (std::same_as<T, bool>) {
    return "boolean";
  } else if constexpr (std::integral<T>) {
    return "integer";
  } else if constexpr (std::floating_point<T>) {
    return "number";
  } else {
    return "string";
  }
}

template <ParameterValue T> Json to_json_value(const T &value) {
  if constexpr (std::same_as<T, Period>) {
    return value.to_json();
  } else if constexpr (std::same_as<T, bool> || std::integral<T> || std::floating_point<T>) {
    return Json(value);
  } else {
    return Json(std::string(std::string_view(value)));
  }
}

} // namespace detail

// What the catalog says about one parameter. `param` makes one, and the member functions add
// to it.
class Param {
public:
  // The range of values that are sensible to try. The engine offers a parameter sweep over
  // it, and refuses a value outside it. Only a number can have one.
  Param &range(double minimum, double maximum) & {
    minimum_ = minimum;
    maximum_ = maximum;
    return *this;
  }
  Param &&range(double minimum, double maximum) && { return std::move(range(minimum, maximum)); }

  // The values a user may choose from. Each must have the type of the parameter. A period has
  // its own choices and takes none.
  Param &choices(std::vector<Json> values) & {
    choices_ = std::move(values);
    return *this;
  }
  Param &&choices(std::vector<Json> values) && { return std::move(choices(std::move(values))); }

  // A sentence for the user.
  Param &describe(std::string text) & {
    description_ = std::move(text);
    return *this;
  }
  Param &&describe(std::string text) && { return std::move(describe(std::move(text))); }

  // What a form calls the parameter, where that is not its name.
  Param &title(std::string text) & {
    title_ = std::move(text);
    return *this;
  }
  Param &&title(std::string text) && { return std::move(title(std::move(text))); }

  const std::string &name() const noexcept { return name_; }
  // "boolean", "integer", "number", "string" or "period".
  const std::string &type() const noexcept { return type_; }
  bool required() const noexcept { return !default_.has_value(); }

  // The entry of the parameter in a JSON Schema. Throws `std::invalid_argument` if the
  // description contradicts itself: a range on something that is not a number, a choice of
  // another type, a default outside the range or the choices.
  Json schema() const;

private:
  template <detail::ParameterValue T> friend Param param(std::string name, T default_value);
  template <detail::ParameterValue T> friend Param param(std::string name);

  Param(std::string name, const char *type, std::optional<Json> default_value)
      : name_(std::move(name)), type_(type), default_(std::move(default_value)) {}

  std::string name_;
  std::string type_;
  std::optional<Json> default_;
  std::optional<double> minimum_;
  std::optional<double> maximum_;
  std::vector<Json> choices_;
  std::optional<std::string> description_;
  std::optional<std::string> title_;
};

// A parameter with a default. Its type is that of the default: `param("period", 20)` is an
// integer, `param("width", 2.0)` a number, `param("long_only", true)` a boolean and
// `param("mode", "fast")` a string. `param("every", nt::Period::month())` is a period, which a user
// sets to a day, a week, a month or a number of candles, and which a `Schedule` is made of.
template <detail::ParameterValue T> Param param(std::string name, T default_value) {
  return Param(std::move(name), detail::schema_type<T>(), detail::to_json_value(default_value));
}

// A parameter without a default, which a user has to set: `param<int>("period")`.
template <detail::ParameterValue T> Param param(std::string name) {
  return Param(std::move(name), detail::schema_type<T>(), std::nullopt);
}

// The values of the parameters of one instance.
class Parameters {
public:
  // No parameters.
  Parameters() = default;

  // The value of one parameter. Throws `std::logic_error` for a name that the definition does
  // not list, and for a type the value does not have: both are mistakes in the algorithm, not
  // in what a user configured.
  template <detail::ParameterValue T> T get(std::string_view name) const {
    const Json &value = find(name);
    if constexpr (std::same_as<T, Period>) {
      if (const auto period = Period::from_json(value)) {
        return *period;
      }
    } else if constexpr (std::same_as<T, bool>) {
      if (value.is_boolean()) {
        return value.template get<bool>();
      }
    } else if constexpr (std::integral<T>) {
      if (value.is_number_integer()) {
        return value.template get<T>();
      }
    } else if constexpr (std::floating_point<T>) {
      if (value.is_number()) {
        return value.template get<T>();
      }
    } else {
      if (value.is_string()) {
        return T(value.template get_ref<const std::string &>());
      }
    }
    throw std::logic_error("the parameter " + std::string(name) +
                           " is not of the type it is read as");
  }

  // Every value, as a JSON object.
  const Json &json() const noexcept { return values_; }

  // The values for a list of parameters, from what a user configured. `given` is a JSON
  // object, or null where nothing was configured. Throws `Refusal`, with `algorithm` as the
  // name the user reads, for what does not fit.
  static Parameters resolve(std::string_view algorithm, std::span<const Param> declared,
                            const Json &given);

private:
  const Json &find(std::string_view name) const;

  Json values_ = Json::object();
};

// The parameters as a JSON Schema, or null for none.
Json parameter_schema(std::span<const Param> declared);

} // namespace neurotrader
