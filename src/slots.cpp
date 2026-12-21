// SPDX-FileCopyrightText: 2026 Sigmastone OÜ
// SPDX-License-Identifier: MPL-2.0

#include "neurotrader/slots.hpp"

#include <algorithm>
#include <set>
#include <stdexcept>

#include "neurotrader/errors.hpp"

namespace neurotrader {

namespace {

const char *word(AssetClass asset_class) noexcept {
  switch (asset_class) {
  case AssetClass::fiat:
    return "fiat";
  case AssetClass::crypto:
    return "crypto";
  case AssetClass::stock:
    return "stock";
  case AssetClass::etf:
    return "etf";
  case AssetClass::fund:
    return "fund";
  }
  return "fund";
}

const char *noun(AssetClass asset_class) noexcept {
  switch (asset_class) {
  case AssetClass::fiat:
    return "a fiat currency";
  case AssetClass::crypto:
    return "a crypto asset";
  case AssetClass::stock:
    return "a share";
  case AssetClass::etf:
    return "an exchange-traded fund";
  case AssetClass::fund:
    return "a fund";
  }
  return "a fund";
}

std::string phrase(const Requirement &requirement) {
  if (const auto &asset = requirement.asset()) {
    return asset->name + " (" + asset->symbol + ")";
  }
  if (const auto &asset_class = requirement.asset_class()) {
    return noun(*asset_class);
  }
  return {};
}

std::optional<std::string> side_misfit(const Requirement &required, const Id &asset,
                                       const std::optional<AssetClass> &found, const char *another,
                                       const char *prefix) {
  if (const auto &wanted = required.asset()) {
    if (wanted->id != asset) {
      return std::string(another);
    }
  } else if (const auto &wanted_class = required.asset_class()) {
    if (!found) {
      return std::string("is of an asset whose class is not known");
    }
    if (*found != *wanted_class) {
      return std::string(prefix) + " " + noun(*found);
    }
  }
  return std::nullopt;
}

std::string number(std::size_t count) {
  static constexpr const char *words[] = {"no",  "one",   "two",   "three", "four", "five",
                                          "six", "seven", "eight", "nine",  "ten"};
  return count < std::size(words) ? words[count] : std::to_string(count);
}

std::string counted(std::size_t count, const std::string &what) {
  return number(count) + " " + (count == 1 ? what : what + "s");
}

std::string listed(const std::vector<std::string> &items) {
  if (items.size() == 1) {
    return items.front();
  }
  std::string text;
  for (std::size_t at = 0; at + 1 < items.size(); ++at) {
    text += (at == 0 ? "" : ", ") + items[at];
  }
  return text + " and " + items.back();
}

bool search(std::span<const Slot> slots, std::span<const Ticker> tickers,
            std::vector<std::size_t> &taken) {
  if (taken.size() == slots.size()) {
    return true;
  }
  for (std::size_t at = 0; at < tickers.size(); ++at) {
    if (std::find(taken.begin(), taken.end(), at) == taken.end() &&
        !slots[taken.size()].misfit(tickers[at])) {
      taken.push_back(at);
      if (search(slots, tickers, taken)) {
        return true;
      }
      taken.pop_back();
    }
  }
  return false;
}

// The positions of the tickers in slot order: for each slot the earliest that leaves the
// others fillable.
std::optional<std::vector<std::size_t>> matching(std::span<const Slot> slots,
                                                 std::span<const Ticker> tickers) {
  std::vector<std::size_t> taken;
  if (search(slots, tickers, taken)) {
    return taken;
  }
  return std::nullopt;
}

} // namespace

NamedAsset asset(std::string_view id, std::string symbol, std::string name) {
  return {Id::parse(id), std::move(symbol), std::move(name)};
}

Json Requirement::to_json() const {
  if (asset_) {
    return {{"requires", "asset"},
            {"asset",
             {{"id", asset_->id.to_string()}, {"symbol", asset_->symbol}, {"name", asset_->name}}}};
  }
  if (class_) {
    return {{"requires", "class"}, {"class", word(*class_)}};
  }
  return {{"requires", "any"}};
}

Slot slot(std::string key, Role role) {
  if (key.find_first_not_of(" \t\r\n") == std::string::npos) {
    throw std::invalid_argument("a slot needs a key");
  }
  return Slot(std::move(key), role);
}

std::string Slot::takes() const {
  const std::string base = phrase(base_);
  const std::string quote = phrase(quote_);
  if (!base.empty() && !quote.empty()) {
    return base + " priced in " + quote;
  }
  if (!base.empty()) {
    return base;
  }
  return quote.empty() ? "any instrument" : "an instrument priced in " + quote;
}

std::optional<std::string> Slot::misfit(const Ticker &ticker) const {
  if (auto reason = side_misfit(base_, ticker.base, ticker.base_class, "is another asset", "is")) {
    return reason;
  }
  return side_misfit(quote_, ticker.quote, ticker.quote_class, "is priced in another currency",
                     "is priced in");
}

Json Slot::to_json() const {
  return {{"key", key_},
          {"role", role_ == Role::signal ? "signal" : "traded"},
          {"label", label()},
          {"base", base_.to_json()},
          {"quote", quote_.to_json()}};
}

void check_slots(std::string_view algorithm, std::span<const Slot> slots) {
  const std::string name(algorithm);
  if (slots.size() > max_slots) {
    throw std::invalid_argument(name + " declares " + std::to_string(slots.size()) +
                                " instrument slots; at most " + std::to_string(max_slots) +
                                " are allowed");
  }
  std::set<std::string_view> keys;
  for (const auto &slot : slots) {
    if (!keys.insert(slot.key()).second) {
      throw std::invalid_argument(name + " declares the instrument slot " + slot.key() + " twice");
    }
  }
}

std::vector<Ticker> assign_slots(std::string_view algorithm, std::span<const Slot> slots,
                                 std::span<const Ticker> tickers) {
  const std::string name(algorithm);
  for (std::size_t first = 0; first < tickers.size(); ++first) {
    for (std::size_t second = first + 1; second < tickers.size(); ++second) {
      // The user meant one of them, and which is not for the algorithm to guess.
      if (tickers[first].base == tickers[second].base &&
          tickers[first].quote == tickers[second].quote) {
        throw Refusal(name + " was given " + tickers[first].symbol + " and " +
                      tickers[second].symbol + ", which are the same instrument; give it one.");
      }
    }
  }

  const auto order = matching(slots, tickers);
  if (order && tickers.size() == slots.size()) {
    std::vector<Ticker> arranged;
    arranged.reserve(order->size());
    for (const auto at : *order) {
      arranged.push_back(tickers[at]);
    }
    return arranged;
  }

  const auto fits_none = std::find_if(tickers.begin(), tickers.end(), [&](const Ticker &ticker) {
    return std::all_of(slots.begin(), slots.end(),
                       [&](const Slot &slot) { return slot.misfit(ticker).has_value(); });
  });
  if (order) {
    const std::string given = name + " has " + counted(slots.size(), "role") + " and was given " +
                              counted(tickers.size(), "instrument");
    if (fits_none != tickers.end()) {
      throw Refusal(given + "; " + fits_none->symbol + " fills none of them.");
    }
    throw Refusal(given + "; give it " + number(slots.size()) + ".");
  }

  // The first slot that cannot be filled together with the slots before it.
  std::size_t failing = 0;
  while (matching(slots.first(failing + 1), tickers)) {
    ++failing;
  }
  const Slot &slot = slots[failing];
  std::vector<std::string> candidates;
  for (const auto &ticker : tickers) {
    if (!slot.misfit(ticker)) {
      candidates.push_back(ticker.symbol);
    }
  }
  if (!candidates.empty()) {
    throw Refusal(name + " has no instrument left for its " + slot.label() + " role, which takes " +
                  slot.takes() + ": " + listed(candidates) +
                  (candidates.size() == 1 ? " is" : " are") + " needed by another role.");
  }
  const Ticker *offered = fits_none != tickers.end()       ? &*fits_none
                          : tickers.size() >= slots.size() ? &tickers[failing]
                                                           : nullptr;
  if (offered == nullptr) {
    throw Refusal(name + " was given no instrument for its " + slot.label() +
                  " role, which takes " + slot.takes() + ".");
  }
  throw Refusal(name + " takes " + slot.takes() + " as its " + slot.label() + " instrument; " +
                offered->symbol + " " + *slot.misfit(*offered) + ".");
}

} // namespace neurotrader
