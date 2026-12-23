// SPDX-FileCopyrightText: 2026 Sigmastone OÜ
// SPDX-License-Identifier: MPL-2.0

// The class an author writes.

#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <unordered_map>
#include <vector>

#include "neurotrader/errors.hpp"
#include "neurotrader/indicators.hpp"
#include "neurotrader/json.hpp"
#include "neurotrader/log.hpp"
#include "neurotrader/market.hpp"
#include "neurotrader/parameters.hpp"
#include "neurotrader/random.hpp"
#include "neurotrader/rules.hpp"
#include "neurotrader/slots.hpp"
#include "neurotrader/step.hpp"
#include "neurotrader/trading.hpp"

namespace neurotrader {

enum class Category {
  ai,
  stochastic,
  technical_analysis,
  event_driven,
  fundamental,
  volatility_based,
  simple_baseline,
  test,
};

// The entry of an algorithm in the engine's catalog. Every algorithm has a static member
// function `definition()` that returns one.
struct Definition {
  // A UUID that never changes, by which the engine knows the algorithm.
  std::string id;
  // What a user reads.
  std::string name;
  // A sentence for the user.
  std::string description = {};
  std::vector<Category> categories = {};
  std::vector<Param> parameters = {};
  // The instruments the algorithm takes, where it takes certain ones. `validate` and `setup`
  // then get one ticker for each slot, in this order, and tickers that do not fit are refused
  // before either is called.
  std::vector<Slot> slots = {};
};

// One trading algorithm. Derive from it and write `step`; everything else has a default.
//
// The engine makes an instance for every run, and calls it from one thread at a time:
// `validate`, then `setup`, then `step` at every time boundary. Keep state in the instance
// and never in a global, because several runs may use the library at once.
//
// A class that has parameters takes them in its constructor, as `const Parameters &`. One
// without parameters has a default constructor.
//
// An algorithm must not start a thread, a timer or anything else that outlives the call that
// started it. The engine may unload the library once no instance of it is left.
class Algorithm {
public:
  virtual ~Algorithm() = default;

  // Throw `Refusal` if the algorithm cannot trade these tickers. Called before a run starts.
  // The tickers are in the order of the definition's slots, or in the engine's where it has
  // none.
  virtual void validate(std::span<const Ticker> tickers);

  // The indicators the engine is to compute. Asked once for each instance, before `validate`.
  virtual std::vector<Indicator> indicators() const;

  // Called once before the first step, with the tickers of the run.
  virtual void setup(std::span<const Ticker> tickers);

  // Decide. Return the orders to place and to cancel, in order, or nothing.
  //
  // What is returned is worked on after this candle, so no order can trade on the candle that
  // led to it.
  virtual std::vector<Action> step(const Step &step) = 0;

  // What a paused run has to remember, as a JSON value. Null means nothing.
  //
  // The engine keeps open orders and indicators itself, and the SDK keeps the position of
  // `random()`.
  virtual Json store_state() const;

  // Take back what `store_state` returned. Called after `setup` when a run resumes.
  //
  // Throw `Refusal` for a state that cannot be read, so that the run does not go on half
  // restored.
  virtual void restore_state(const Json &state);

  // What the venue allows in an order of the ticker: the tick, the step and the smallest order.
  //
  // Available from `setup` on; before it, this throws `std::logic_error`. Neurotrader holds every
  // order to the same rules. An instrument whose venue published none has empty ones, and an
  // operation that needs a missing rule throws `RulesError`.
  const InstrumentRules &rules(const Id &ticker) const;
  const InstrumentRules &rules(const Ticker &ticker) const { return rules(ticker.id); }

  // Sets what `rules` answers, by the id of the ticker. The engine does this before `setup`; call
  // it yourself only in a test.
  void set_rules(std::unordered_map<Id, InstrumentRules> rules) noexcept;

  // The generator for every random decision. The engine chooses its seed and records it, so
  // that a run can be repeated. Available from `validate` on, and not in the constructor,
  // where it throws `std::logic_error`. A pause saves its position and a resume restores it.
  Random &random();

  // Sets the seed of `random()`. The engine does this; call it yourself only in a test.
  void seed(std::uint64_t seed) noexcept;

  // The position of `random()`, if it was used.
  std::optional<std::uint64_t> random_state() const noexcept;

  // Writes to the engine's log.
  const Logger &log() const noexcept { return log_; }

protected:
  Algorithm() = default;
  Algorithm(const Algorithm &) = default;
  Algorithm &operator=(const Algorithm &) = default;

private:
  Logger log_;
  std::optional<std::unordered_map<Id, InstrumentRules>> rules_;
  std::optional<std::uint64_t> seed_;
  std::optional<Random> random_;
};

} // namespace neurotrader
