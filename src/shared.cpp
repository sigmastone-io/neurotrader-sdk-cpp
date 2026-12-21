// SPDX-FileCopyrightText: 2026 Sigmastone OÜ
// SPDX-License-Identifier: MPL-2.0

#include "shared.hpp"

#include <optional>
#include <string>

namespace neurotrader::detail {

namespace {

std::optional<AssetClass> asset_class(const Json &wire, const char *field) {
  const auto found = wire.find(field);
  if (found == wire.end() || !found->is_string()) {
    return std::nullopt;
  }
  const auto &word = found->get_ref<const std::string &>();
  if (word == "fiat") {
    return AssetClass::fiat;
  }
  if (word == "crypto") {
    return AssetClass::crypto;
  }
  if (word == "stock") {
    return AssetClass::stock;
  }
  if (word == "etf") {
    return AssetClass::etf;
  }
  if (word == "fund") {
    return AssetClass::fund;
  }
  // A class that a later engine adds is one this SDK cannot name.
  return std::nullopt;
}

} // namespace

std::vector<Ticker> tickers_from_json(const Json &wire) {
  if (!wire.is_array()) {
    throw std::invalid_argument("tickers must be a list");
  }
  std::vector<Ticker> tickers;
  for (const auto &entry : wire) {
    Ticker ticker;
    ticker.id = Id::parse(entry.at("id").get<std::string>());
    ticker.symbol = entry.at("symbol").get<std::string>();
    ticker.base = Id::parse(entry.at("base").get<std::string>());
    ticker.quote = Id::parse(entry.at("quote").get<std::string>());
    const auto &market = entry.at("market");
    ticker.market = market.is_string() ? market.get<std::string>() : market.dump();
    ticker.base_class = asset_class(entry, "base_class");
    ticker.quote_class = asset_class(entry, "quote_class");
    tickers.push_back(std::move(ticker));
  }
  return tickers;
}

std::vector<Ticker> arranged(const Definition &definition, std::vector<Ticker> tickers) {
  if (definition.slots.empty()) {
    return tickers;
  }
  return assign_slots(definition.name, definition.slots, tickers);
}

Json capture_state(Algorithm &algorithm) {
  Json state = Json::object();
  Json own = algorithm.store_state();
  if (!own.is_null()) {
    state["state"] = std::move(own);
  }
  if (const auto position = algorithm.random_state()) {
    state["random"] = *position;
  }
  return state;
}

void restore_state(Algorithm &algorithm, const Json &state) {
  if (state.is_null()) {
    return;
  }
  const bool ours = state.is_object() && !state.empty() &&
                    state.size() == state.count("state") + state.count("random");
  if (!ours) {
    throw Refusal("the saved state was not written by this SDK");
  }
  if (const auto position = state.find("random"); position != state.end()) {
    if (!position->is_number_unsigned()) {
      throw Refusal("the saved position of the random generator cannot be read");
    }
    algorithm.random().set_state(position->get<std::uint64_t>());
  }
  if (const auto own = state.find("state"); own != state.end()) {
    algorithm.restore_state(*own);
  }
}

} // namespace neurotrader::detail
