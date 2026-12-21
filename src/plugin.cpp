// SPDX-FileCopyrightText: 2026 Sigmastone OÜ
// SPDX-License-Identifier: MPL-2.0

#include "neurotrader/plugin.hpp"

#include <algorithm>
#include <cstring>
#include <exception>
#include <mutex>
#include <set>
#include <span>
#include <stdexcept>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <utility>

#include "convert.hpp"
#include "log_sink.hpp"
#include "neurotrader/abi/frame.hpp"

namespace neurotrader::plugin {

namespace {

// What the engine sent cannot be read. The message is for whoever works on the engine.
class InvalidInput : public std::runtime_error {
public:
  using std::runtime_error::runtime_error;
};

constexpr std::int32_t code(Status status) noexcept { return static_cast<std::int32_t>(status); }

std::string_view text_of(const std::uint8_t *data, std::size_t length) noexcept {
  if (data == nullptr || length == 0) {
    return {};
  }
  return {reinterpret_cast<const char *>(data), length};
}

// The buffer protocol: the length needed is always reported, and nothing is written into a
// buffer that is too small.
Status write_out(std::string_view payload, std::uint8_t *out, std::size_t capacity,
                 std::size_t *out_len) noexcept {
  *out_len = payload.size();
  if (payload.size() > capacity) {
    return Status::buffer_too_small;
  }
  if (!payload.empty() && out != nullptr) {
    std::memcpy(out, payload.data(), payload.size());
  }
  return Status::ok;
}

// A message goes with a failure, and a failure cannot be asked for again with a larger
// buffer: the call that failed would run a second time. So a message that does not fit is
// cut, at a character boundary.
void write_message(std::string_view message, std::uint8_t *out, std::size_t capacity,
                   std::size_t *out_len) noexcept {
  std::size_t length = std::min(message.size(), out == nullptr ? 0 : capacity);
  while (length > 0 && length < message.size() &&
         (static_cast<unsigned char>(message[length]) & 0xc0) == 0x80) {
    --length;
  }
  write_out(message.substr(0, length), out, capacity, out_len);
}

std::string compact(const Json &value) {
  // One line, and a text that is not UTF-8 is written with replacement characters, so that
  // what leaves is always a document the engine can read.
  return value.dump(-1, ' ', false, Json::error_handler_t::replace);
}

Json parse(std::string_view payload, const char *what) {
  try {
    return Json::parse(payload);
  } catch (const Json::exception &error) {
    throw InvalidInput(std::string(what) + " cannot be read: " + error.what());
  }
}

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

std::vector<Ticker> tickers_of(const Json &wire) {
  try {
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
  } catch (const Json::exception &error) {
    throw InvalidInput(std::string("the tickers cannot be read: ") + error.what());
  } catch (const std::invalid_argument &error) {
    throw InvalidInput(std::string("the tickers cannot be read: ") + error.what());
  }
}

const char *word(Category category) noexcept {
  switch (category) {
  case Category::ai:
    return "ai";
  case Category::stochastic:
    return "stochastic";
  case Category::technical_analysis:
    return "technical_analysis";
  case Category::event_driven:
    return "event_driven";
  case Category::fundamental:
    return "fundamental";
  case Category::volatility_based:
    return "volatility_based";
  case Category::simple_baseline:
    return "simple_baseline";
  case Category::test:
    return "test";
  }
  return "test";
}

// One algorithm in one run.
class Instance {
public:
  Instance(const Entry &entry, std::string parameters, std::uint64_t seed)
      : entry_(entry), parameters_(std::move(parameters)), seed_(seed) {}

  Status call(Method method, std::string_view input, std::uint8_t *out, std::size_t capacity,
              std::size_t *out_len) {
    switch (method) {
    case Method::validate:
      algorithm().validate(arranged(tickers_of(parse(input, "the tickers"))));
      return Status::ok;
    case Method::setup:
      setup(input);
      return Status::ok;
    case Method::step:
      return step(input, out, capacity, out_len);
    case Method::parameters: {
      algorithm();
      const Json &values = resolved_.json();
      return write_out(values.empty() ? std::string() : compact(values), out, capacity, out_len);
    }
    case Method::indicators: {
      const auto document = declaration(algorithm().indicators());
      return write_out(document ? compact(*document) : std::string(), out, capacity, out_len);
    }
    case Method::store_state: {
      const Json state = capture();
      return write_out(state.empty() ? std::string() : compact(state), out, capacity, out_len);
    }
    case Method::restore_state:
      restore(input);
      return Status::ok;
    case Method::fills:
      for (const auto &record : abi::decode_fills(std::as_bytes(std::span(input)))) {
        fills_.push_back(detail::fill_of(record));
      }
      return Status::ok;
    }
    return Status::unknown_method;
  }

  // Puts a failure in the log, once for each message: an algorithm that fails at one step
  // often fails at the next million as well, and the engine reports each of them itself.
  void report(std::string_view message) noexcept {
    try {
      if (reported_.size() < 20 && reported_.emplace(message).second) {
        detail::write_log(1, detail::algorithm_target,
                          entry_.definition.name + ": " + std::string(message));
      }
    } catch (...) {
    }
  }

private:
  // Made at the first call and not in `nt_instance_new`, which has no way to say why a
  // parameter was refused.
  Algorithm &algorithm() {
    if (!algorithm_) {
      const Json given = parameters_.empty() ? Json() : parse(parameters_, "the parameters");
      resolved_ = Parameters::resolve(entry_.definition.name, entry_.definition.parameters, given);
      auto made = entry_.make(resolved_);
      made->seed(seed_);
      algorithm_ = std::move(made);
    }
    return *algorithm_;
  }

  // The tickers as the author's member functions get them.
  std::vector<Ticker> arranged(std::vector<Ticker> tickers) const {
    const auto &slots = entry_.definition.slots;
    if (slots.empty()) {
      return tickers;
    }
    return assign_slots(entry_.definition.name, slots, tickers);
  }

  void setup(std::string_view input) {
    const Json request = parse(input, "the setup request");
    if (!request.is_object() || !request.contains("tickers")) {
      throw InvalidInput("the setup request has no tickers");
    }
    const auto tickers = arranged(tickers_of(request["tickers"]));
    std::vector<std::string> columns;
    try {
      if (const auto series = request.find("series"); series != request.end()) {
        for (const auto &entry : *series) {
          columns.push_back(entry.at("column").get<std::string>());
        }
      }
    } catch (const Json::exception &error) {
      throw InvalidInput(std::string("the series of the setup request cannot be read: ") +
                         error.what());
    }
    series_ = SeriesIndex(std::move(columns));
    tickers_.clear();
    for (const auto &ticker : tickers) {
      tickers_.insert(ticker.id);
    }
    algorithm().setup(tickers);
  }

  Status step(std::string_view input, std::uint8_t *out, std::size_t capacity,
              std::size_t *out_len) {
    // A step is not repeated. A reply that did not fit waits here, and the call that comes
    // back with a larger buffer is given it.
    if (!reply_pending_) {
      decide(input);
    }
    const auto reply = reply_.bytes();
    const Status status = write_out({reinterpret_cast<const char *>(reply.data()), reply.size()},
                                    out, capacity, out_len);
    reply_pending_ = status == Status::buffer_too_small;
    return status;
  }

  void decide(std::string_view input) {
    const abi::StepRequest request = abi::decode_request(std::as_bytes(std::span(input)));
    if (request.indicators.size() != series_.size()) {
      throw InvalidInput("the step carries " + std::to_string(request.indicators.size()) +
                         " indicator values, and " + std::to_string(series_.size()) +
                         " series were listed at setup");
    }
    Algorithm &algorithm = this->algorithm();
    ++steps_;
    // The fills are this step's whether it succeeds or not.
    const std::vector<Fill> fills = std::exchange(fills_, {});
    const Step step(Step::Parts{steps_, request, &series_, fills});
    const std::vector<Action> actions = algorithm.step(step);

    records_.clear();
    records_.reserve(actions.size());
    for (const auto &action : actions) {
      if (action.is_submission() && tickers_.find(action.ticker()) == tickers_.end()) {
        throw std::logic_error("step() returned an order on " + action.ticker().to_string() +
                               ", which is not a ticker of this run");
      }
      records_.push_back(action.record());
    }
    reply_.resize(abi::reply_len(records_.size(), 0));
    abi::encode_reply(records_, {}, reply_.bytes());
  }

  // What a pause keeps: the author's state, and the position of the generator if it was used.
  Json capture() {
    Json state = Json::object();
    Json own = algorithm().store_state();
    if (!own.is_null()) {
      state["state"] = std::move(own);
    }
    if (const auto position = algorithm().random_state()) {
      state["random"] = *position;
    }
    return state;
  }

  void restore(std::string_view input) {
    if (input.empty()) {
      return;
    }
    const Json state = parse(input, "the saved state");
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
      algorithm().random().set_state(position->get<std::uint64_t>());
    }
    if (const auto own = state.find("state"); own != state.end()) {
      algorithm().restore_state(*own);
    }
  }

  const Entry &entry_;
  std::string parameters_;
  std::uint64_t seed_;
  Parameters resolved_;
  std::unique_ptr<Algorithm> algorithm_;
  std::unordered_set<Id> tickers_;
  SeriesIndex series_;
  std::vector<Fill> fills_;
  std::uint64_t steps_ = 0;
  std::vector<abi::Action> records_;
  abi::AlignedBuffer reply_;
  bool reply_pending_ = false;
  std::set<std::string, std::less<>> reported_;
};

// Every instance of this library, by its handle. A handle is a number that is never used
// twice, so one that was freed, or never given out, is recognised and not followed.
class Registry {
public:
  std::uint64_t add(std::shared_ptr<Instance> instance) {
    const std::lock_guard lock(mutex_);
    const std::uint64_t handle = next_++;
    instances_.emplace(handle, std::move(instance));
    return handle;
  }

  std::shared_ptr<Instance> find(std::uint64_t handle) {
    const std::lock_guard lock(mutex_);
    const auto found = instances_.find(handle);
    return found == instances_.end() ? nullptr : found->second;
  }

  bool remove(std::uint64_t handle) {
    std::shared_ptr<Instance> removed;
    {
      const std::lock_guard lock(mutex_);
      const auto found = instances_.find(handle);
      if (found == instances_.end()) {
        return false;
      }
      removed = std::move(found->second);
      instances_.erase(found);
    }
    // The algorithm's destructor runs here, outside the lock.
    return true;
  }

private:
  std::mutex mutex_;
  std::unordered_map<std::uint64_t, std::shared_ptr<Instance>> instances_;
  std::uint64_t next_ = 1;
};

Registry &registry() {
  static Registry instances;
  return instances;
}

Json definition_json(const Entry &entry) {
  const Definition &definition = entry.definition;
  Json categories = Json::array();
  for (const auto category : definition.categories) {
    categories.push_back(word(category));
  }
  Json document = {{"id", Id::parse(definition.id).to_string()},
                   {"name", definition.name},
                   {"description", definition.description},
                   {"category", std::move(categories)},
                   {"parameter_schema", parameter_schema(definition.parameters)},
                   // The engine computes the indicators, as it does for every language but Rust.
                   {"host_indicators", true}};
  if (!definition.slots.empty()) {
    check_slots(definition.name, definition.slots);
    Json slots = Json::array();
    for (const auto &slot : definition.slots) {
      slots.push_back(slot.to_json());
    }
    document["slots"] = std::move(slots);
  }
  // The indicators as the catalog shows them: those of an instance with every parameter at
  // its default. An algorithm that cannot be made that way is listed without them.
  try {
    const auto parameters = Parameters::resolve(definition.name, definition.parameters, Json());
    if (const auto declared = declaration(entry.make(parameters)->indicators())) {
      document["indicators"] = *declared;
    }
  } catch (const std::exception &) {
  }
  return document;
}

} // namespace

Library::Library(std::string name, std::vector<Entry> entries)
    : name_(std::move(name)), entries_(std::move(entries)) {
  Json algorithms = Json::array();
  for (const auto &entry : entries_) {
    const Definition &definition = entry.definition;
    if (definition.name.empty()) {
      throw std::invalid_argument("the algorithm with the id " + definition.id + " has no name");
    }
    const auto id = Id::try_parse(definition.id);
    if (!id || id->is_nil()) {
      throw std::invalid_argument(definition.name +
                                  " needs an id, a UUID that never changes, and has \"" +
                                  definition.id + "\"");
    }
    for (std::size_t other = 0; other < ids_.size(); ++other) {
      if (ids_[other] == *id) {
        throw std::invalid_argument(entries_[other].definition.name + " and " + definition.name +
                                    " have the same id, " + definition.id);
      }
    }
    ids_.push_back(*id);
    algorithms.push_back(definition_json(entry));
  }
  manifest_ = compact(Json{{"name", name_},
                           {"abi_version", abi_version},
                           {"sdk_version", NEUROTRADER_SDK_VERSION},
                           {"algorithms", std::move(algorithms)}});
}

const Entry *Library::find(const Id &id) const noexcept {
  for (std::size_t index = 0; index < ids_.size(); ++index) {
    if (ids_[index] == id) {
      return &entries_[index];
    }
  }
  return nullptr;
}

std::int32_t manifest(LibraryFn library, std::uint8_t *out, std::size_t capacity,
                      std::size_t *out_len) noexcept {
  if (out_len == nullptr) {
    return code(Status::invalid_input);
  }
  *out_len = 0;
  try {
    return code(write_out(library().manifest(), out, capacity, out_len));
  } catch (const std::exception &error) {
    detail::write_log(1, detail::algorithm_target, error.what());
    write_message(error.what(), out, capacity, out_len);
  } catch (...) {
  }
  return code(Status::internal);
}

std::int32_t instance_new(LibraryFn library, const std::uint8_t *id, const std::uint8_t *params,
                          std::size_t params_len, std::uint64_t seed,
                          std::uint64_t *out_handle) noexcept {
  if (id == nullptr || out_handle == nullptr) {
    return code(Status::invalid_input);
  }
  *out_handle = 0;
  try {
    abi::Id bytes;
    std::memcpy(bytes.data(), id, bytes.size());
    const Entry *entry = library().find(Id(bytes));
    if (entry == nullptr) {
      return code(Status::unknown_algorithm);
    }
    *out_handle = registry().add(
        std::make_shared<Instance>(*entry, std::string(text_of(params, params_len)), seed));
    return code(Status::ok);
  } catch (...) {
    return code(Status::internal);
  }
}

std::int32_t instance_call(std::uint64_t handle, std::uint32_t method, const std::uint8_t *input,
                           std::size_t input_len, std::uint8_t *out, std::size_t capacity,
                           std::size_t *out_len) noexcept {
  if (out_len == nullptr) {
    return code(Status::invalid_input);
  }
  *out_len = 0;
  std::shared_ptr<Instance> instance;
  try {
    instance = registry().find(handle);
  } catch (...) {
    return code(Status::internal);
  }
  if (instance == nullptr) {
    return code(Status::invalid_handle);
  }
  if (method < static_cast<std::uint32_t>(Method::validate) ||
      method > static_cast<std::uint32_t>(Method::fills)) {
    return code(Status::unknown_method);
  }
  // No exception crosses the boundary: each becomes a status, with its message as the payload.
  try {
    return code(instance->call(static_cast<Method>(method), text_of(input, input_len), out,
                               capacity, out_len));
  } catch (const Refusal &refusal) {
    write_message(refusal.what(), out, capacity, out_len);
    return code(Status::refused);
  } catch (const InvalidInput &error) {
    write_message(error.what(), out, capacity, out_len);
    return code(Status::invalid_input);
  } catch (const abi::FrameError &error) {
    write_message(error.what(), out, capacity, out_len);
    return code(Status::invalid_input);
  } catch (const std::exception &error) {
    instance->report(error.what());
    write_message(error.what(), out, capacity, out_len);
    return code(Status::raised);
  } catch (...) {
    constexpr std::string_view message = "an exception that is not a std::exception";
    instance->report(message);
    write_message(message, out, capacity, out_len);
    return code(Status::raised);
  }
}

std::int32_t instance_free(std::uint64_t handle) noexcept {
  try {
    return code(registry().remove(handle) ? Status::ok : Status::invalid_handle);
  } catch (...) {
    // The destructor of an algorithm threw. The instance is gone all the same.
    return code(Status::ok);
  }
}

std::int32_t set_log_sink(LogFn sink) noexcept {
  if (sink == nullptr) {
    return code(Status::invalid_input);
  }
  return code(detail::install_log_sink(sink) ? Status::ok : Status::internal);
}

} // namespace neurotrader::plugin
