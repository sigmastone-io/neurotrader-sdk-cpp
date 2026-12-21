// SPDX-FileCopyrightText: 2026 Sigmastone OÜ
// SPDX-License-Identifier: MPL-2.0

// Instrument slots: which instruments an algorithm takes, and how the tickers it is given
// reach them.
//
// An algorithm that reads more than one instrument has to know which ticker is which. It says
// so once, in `Definition::slots`, and then gets its tickers in that order in `validate` and
// `setup`, or the run is refused with a sentence that says why. The rule and the sentences
// are those of the Rust SDK, so that every algorithm refuses in the same words.

#pragma once

#include <cstddef>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "neurotrader/id.hpp"
#include "neurotrader/json.hpp"
#include "neurotrader/market.hpp"

namespace neurotrader {

inline constexpr std::size_t max_slots = 8;

// `signal` is read for a condition and never traded. `traded` is read and has orders placed
// on it.
enum class Role { signal, traded };

// One asset by its id. The symbol and the name are what a refusal calls it, and are not
// compared.
struct NamedAsset {
  Id id;
  std::string symbol;
  std::string name;
};

// One asset, from the text of its id. Throws `std::invalid_argument` if that is not a UUID.
NamedAsset asset(std::string_view id, std::string symbol, std::string name);

// What one side of an instrument has to be: anything, of a class, or one asset.
class Requirement {
public:
  // Anything.
  Requirement() = default;
  // Of a class, such as `AssetClass::crypto`.
  Requirement(AssetClass asset_class) : class_(asset_class) {} // NOLINT: meant to convert
  // One asset.
  Requirement(NamedAsset asset) : asset_(std::move(asset)) {} // NOLINT: meant to convert

  const std::optional<AssetClass> &asset_class() const noexcept { return class_; }
  const std::optional<NamedAsset> &asset() const noexcept { return asset_; }

  Json to_json() const;

private:
  std::optional<AssetClass> class_ = std::nullopt;
  std::optional<NamedAsset> asset_ = std::nullopt;
};

// One instrument an algorithm takes. `slot` makes one, and the member functions add to it:
//
//   nt::slot("filter", nt::Role::signal).base(nt::AssetClass::crypto)
//   nt::slot("traded").quote(nt::asset("...", "EUR", "Euro")).label("hedged")
class Slot {
public:
  // What the base asset of the instrument has to be.
  Slot &base(Requirement requirement) & {
    base_ = std::move(requirement);
    return *this;
  }
  Slot &&base(Requirement requirement) && { return std::move(base(std::move(requirement))); }

  // What the quote asset of the instrument has to be.
  Slot &quote(Requirement requirement) & {
    quote_ = std::move(requirement);
    return *this;
  }
  Slot &&quote(Requirement requirement) && { return std::move(quote(std::move(requirement))); }

  // What a refusal calls the slot, as in "its hedged instrument". Its key, if this is not set.
  Slot &label(std::string text) & {
    label_ = std::move(text);
    return *this;
  }
  Slot &&label(std::string text) && { return std::move(label(std::move(text))); }

  const std::string &key() const noexcept { return key_; }
  Role role() const noexcept { return role_; }
  const std::string &label() const noexcept { return label_.empty() ? key_ : label_; }

  // What the slot takes, in words: "a crypto asset priced in Euro (EUR)".
  std::string takes() const;

  // Why the ticker cannot fill this slot, or nothing if it can.
  std::optional<std::string> misfit(const Ticker &ticker) const;

  Json to_json() const;

private:
  friend Slot slot(std::string key, Role role);

  Slot(std::string key, Role role) : key_(std::move(key)), role_(role) {}

  std::string key_;
  Role role_;
  std::string label_;
  Requirement base_;
  Requirement quote_;
};

// A slot. Throws `std::invalid_argument` for an empty key.
Slot slot(std::string key, Role role = Role::traded);

// Throws `std::invalid_argument` if the declaration is not one: more than `max_slots`, or a
// key twice. That is a mistake of the author's and not of the user's.
void check_slots(std::string_view algorithm, std::span<const Slot> slots);

// The tickers in the order of the slots, or a `Refusal` that begins with the algorithm's
// name.
//
// Every slot gets one ticker and every ticker one slot. Where that is possible in several
// ways, the order in which the tickers were given decides: the first slot takes the earliest
// ticker that leaves the other slots fillable, then the second slot, and so on.
std::vector<Ticker> assign_slots(std::string_view algorithm, std::span<const Slot> slots,
                                 std::span<const Ticker> tickers);

} // namespace neurotrader
