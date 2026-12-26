// SPDX-FileCopyrightText: 2026 Sigmastone OÜ
// SPDX-License-Identifier: MPL-2.0

#include "neurotrader/parameters.hpp"

#include <algorithm>
#include <cmath>
#include <set>

#include "neurotrader/errors.hpp"

namespace neurotrader {

namespace {

bool is_whole(double value) noexcept { return std::isfinite(value) && std::trunc(value) == value; }

// Whether a JSON value has the type a schema names. An integer is accepted as a number, and
// not the other way round.
bool has_type(const Json &value, const std::string &type) noexcept {
  if (type == "period") {
    return Period::from_json(value).has_value();
  }
  if (type == "boolean") {
    return value.is_boolean();
  }
  if (type == "integer") {
    return value.is_number_integer();
  }
  if (type == "number") {
    return value.is_number();
  }
  return value.is_string();
}

const char *article_and_type(const std::string &type) noexcept {
  if (type == "period") {
    return "\"day\", \"week\", \"month\" or {\"candles\": N} with N of at least 1";
  }
  if (type == "boolean") {
    return "true or false";
  }
  if (type == "integer") {
    return "a whole number";
  }
  if (type == "number") {
    return "a number";
  }
  return "a text";
}

// A bound as the schema writes it: without a fraction for an integer.
Json bound(const std::string &type, double value) {
  if (type == "integer" && is_whole(value) && std::abs(value) < 9.0e15) {
    return static_cast<std::int64_t>(value);
  }
  return value;
}

// The entry of a period. It is the one Neurotrader's own periodic algorithms publish, so that a
// form shows the same field for both.
Json period_schema(const std::string &title, const std::optional<std::string> &description,
                   const std::optional<Json> &default_value) {
  const char *const choices =
      "One of \"day\", \"week\" or \"month\" for the first candle of each calendar period, or "
      "{\"candles\": N} to act every N candles regardless of the calendar";
  Json candles = {{"type", "integer"},
                  {"minimum", 1},
                  {"title", "Candles"},
                  {"ui:widget", "spinbox"},
                  {"ui:step", 1}};
  Json entry = {{"title", title},
                {"description", description ? *description + ". " + choices : std::string(choices)},
                {"oneOf", Json::array({{{"type", "string"},
                                        {"enum", {"day", "week", "month"}},
                                        {"title", "Calendar period"}},
                                       {{"type", "object"},
                                        {"title", "Every N candles"},
                                        {"properties", {{"candles", std::move(candles)}}},
                                        {"required", {"candles"}},
                                        {"additionalProperties", false}}})}};
  if (default_value) {
    entry["default"] = *default_value;
  }
  return entry;
}

std::string joined(const std::vector<Json> &values) {
  std::string text;
  for (const auto &value : values) {
    if (!text.empty()) {
      text += ", ";
    }
    text += value.dump();
  }
  return text;
}

} // namespace

Json Param::schema() const {
  const bool numeric = type_ == "integer" || type_ == "number";
  if (name_.empty()) {
    throw std::invalid_argument("a parameter needs a name");
  }
  if ((minimum_ || maximum_) && !numeric) {
    throw std::invalid_argument("the parameter " + name_ + " is not a number and has no range");
  }
  if (minimum_ && maximum_ && !(*minimum_ <= *maximum_)) {
    throw std::invalid_argument("the range of the parameter " + name_ + " ends before it begins");
  }
  if (type_ == "period") {
    if (!choices_.empty()) {
      throw std::invalid_argument("the parameter " + name_ + " is a period and takes no choices");
    }
    return period_schema(title_.value_or(name_), description_, default_);
  }
  for (const auto &choice : choices_) {
    if (!has_type(choice, type_)) {
      throw std::invalid_argument("the choice " + choice.dump() + " of the parameter " + name_ +
                                  " is not " + article_and_type(type_));
    }
  }
  if (default_) {
    if (numeric) {
      const double value = default_->get<double>();
      if (!std::isfinite(value) || (minimum_ && value < *minimum_) ||
          (maximum_ && value > *maximum_)) {
        throw std::invalid_argument("the default of the parameter " + name_ +
                                    " is outside its range");
      }
    }
    if (!choices_.empty() &&
        std::find(choices_.begin(), choices_.end(), *default_) == choices_.end()) {
      throw std::invalid_argument("the default of the parameter " + name_ +
                                  " is not one of its choices");
    }
  }

  Json entry = {{"type", type_}};
  if (!choices_.empty()) {
    entry["enum"] = choices_;
  }
  if (title_) {
    entry["title"] = *title_;
  }
  if (description_) {
    entry["description"] = *description_;
  }
  if (minimum_) {
    entry["minimum"] = bound(type_, *minimum_);
  }
  if (maximum_) {
    entry["maximum"] = bound(type_, *maximum_);
  }
  if (default_) {
    entry["default"] = *default_;
  }
  return entry;
}

Json parameter_schema(std::span<const Param> declared) {
  if (declared.empty()) {
    return nullptr;
  }
  Json properties = Json::object();
  Json required = Json::array();
  for (const auto &parameter : declared) {
    if (properties.contains(parameter.name())) {
      throw std::invalid_argument("two parameters are called " + parameter.name());
    }
    properties[parameter.name()] = parameter.schema();
    if (parameter.required()) {
      required.push_back(parameter.name());
    }
  }
  return {{"type", "object"},
          {"properties", std::move(properties)},
          {"additionalProperties", false},
          {"required", std::move(required)}};
}

Parameters Parameters::resolve(std::string_view algorithm, std::span<const Param> declared,
                               const Json &given) {
  const std::string who(algorithm);
  if (!given.is_null() && !given.is_object()) {
    throw Refusal("the parameters of " + who + " must be an object, not " + given.dump());
  }
  const Json schema = parameter_schema(declared);
  if (!given.is_null()) {
    for (const auto &[name, value] : given.items()) {
      if (schema.is_null() || !schema["properties"].contains(name)) {
        std::string known;
        for (const auto &parameter : declared) {
          known += (known.empty() ? "" : ", ") + parameter.name();
        }
        throw Refusal(who + " has no parameter called " + name +
                      (known.empty() ? "; it has none" : "; it has: " + known));
      }
    }
  }

  Parameters resolved;
  for (const auto &parameter : declared) {
    const std::string &name = parameter.name();
    const Json &entry = schema["properties"][name];
    const std::string &type = parameter.type();
    if (given.is_null() || !given.contains(name)) {
      if (!entry.contains("default")) {
        throw Refusal(who + " needs a value for " + name);
      }
      resolved.values_[name] = entry["default"];
      continue;
    }
    Json value = given[name];
    // A client that writes every number as a float sends 20.0 for 20.
    if (type == "integer" && value.is_number_float() && is_whole(value.get<double>()) &&
        std::abs(value.get<double>()) < 9.0e15) {
      value = static_cast<std::int64_t>(value.get<double>());
    }
    if (!has_type(value, type)) {
      throw Refusal(name + " must be " + article_and_type(type) + ", not " + value.dump());
    }
    if (value.is_number()) {
      const double number = value.get<double>();
      const bool below = entry.contains("minimum") && number < entry["minimum"].get<double>();
      const bool above = entry.contains("maximum") && number > entry["maximum"].get<double>();
      if (below) {
        throw Refusal(name + " must be at least " + entry["minimum"].dump() + ", not " +
                      value.dump());
      }
      if (above) {
        throw Refusal(name + " must be at most " + entry["maximum"].dump() + ", not " +
                      value.dump());
      }
    }
    if (entry.contains("enum")) {
      const auto choices = entry["enum"].get<std::vector<Json>>();
      if (std::find(choices.begin(), choices.end(), value) == choices.end()) {
        throw Refusal(name + " must be one of " + joined(choices) + ", not " + value.dump());
      }
    }
    resolved.values_[name] = std::move(value);
  }
  return resolved;
}

const Json &Parameters::find(std::string_view name) const {
  const auto found = values_.find(std::string(name));
  if (found == values_.end()) {
    throw std::logic_error("the definition lists no parameter called " + std::string(name));
  }
  return *found;
}

} // namespace neurotrader
