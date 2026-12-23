// SPDX-FileCopyrightText: 2026 Sigmastone OÜ
// SPDX-License-Identifier: MPL-2.0

// What the plugin form and the standalone form do in the same way.

#pragma once

#include <unordered_map>
#include <vector>

#include "neurotrader/algorithm.hpp"

namespace neurotrader::detail {

// The tickers of a `validate` or a `setup`, from the JSON the engine sends. Throws
// `Json::exception` or `std::invalid_argument` for what cannot be read.
std::vector<Ticker> tickers_from_json(const Json &wire);

// An amount, which JSON carries as text. Throws `std::invalid_argument` for anything else.
Decimal decimal_from_json(const Json &value);

// The rules of every instrument by the id of its ticker, from the JSON of a `setup`. Throws as
// `tickers_from_json` does.
std::unordered_map<Id, InstrumentRules> rules_from_json(const Json &wire);

// The tickers as the author's member functions get them: in the order of the definition's
// slots, where it has any. Throws `Refusal` for a set that does not fit.
std::vector<Ticker> arranged(const Definition &definition, std::vector<Ticker> tickers);

// What a pause keeps: the author's state, and the position of the generator if it was used.
// An empty object where there is nothing to keep.
Json capture_state(Algorithm &algorithm);

// Puts back what `capture_state` returned. Throws `Refusal` for a state that this SDK did not
// write.
void restore_state(Algorithm &algorithm, const Json &state);

} // namespace neurotrader::detail
