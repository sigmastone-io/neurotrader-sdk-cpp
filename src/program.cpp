// SPDX-FileCopyrightText: 2026 Sigmastone OÜ
// SPDX-License-Identifier: MPL-2.0

#include "neurotrader/program.hpp"

#include <algorithm>
#include <cstdio>
#include <iterator>
#include <mutex>
#include <stdexcept>
#include <unordered_map>
#include <unordered_set>
#include <utility>

#include "log_sink.hpp"
#include "shared.hpp"
#include "wire.hpp"

namespace neurotrader {

namespace {

class ProtocolError : public std::runtime_error {
public:
  ProtocolError(int code, const std::string &message) : std::runtime_error(message), code(code) {}
  int code;
};

Json parse_message(std::string_view data) {
  Json message = Json::parse(data, nullptr, false);
  if (message.is_discarded()) {
    throw ProtocolError(rpc::parse_error, "not JSON");
  }
  if (!message.is_object() || !message.contains("method") || !message["method"].is_string()) {
    throw ProtocolError(rpc::invalid_request, "not a JSON-RPC request");
  }
  if (const auto params = message.find("params");
      params != message.end() && !params->is_object() && !params->is_null()) {
    throw ProtocolError(rpc::invalid_request, "params must be an object");
  }
  return message;
}

std::string error_text(const Json &id, int code, std::string_view message,
                       const std::vector<Json> &log) {
  Json error = Json::object();
  error["code"] = code;
  error["message"] = std::string(message);
  if (!log.empty()) {
    error["data"]["log"] = log;
  }
  Json body = Json::object();
  body["jsonrpc"] = "2.0";
  body["id"] = id;
  body["error"] = std::move(error);
  // A message may hold bytes that are not UTF-8, and the reply has to be written all the same.
  return body.dump(-1, ' ', false, Json::error_handler_t::replace);
}

// What cannot be read in the parameters of a call is the caller's mistake.
template <class Read> auto reading(const char *what, Read &&read) {
  try {
    return read();
  } catch (const Json::exception &error) {
    throw ProtocolError(rpc::invalid_params,
                        std::string(what) + " cannot be read: " + error.what());
  } catch (const std::invalid_argument &error) {
    throw ProtocolError(rpc::invalid_params,
                        std::string(what) + " cannot be read: " + error.what());
  }
}

struct Session {
  std::unique_ptr<Algorithm> algorithm;
  Parameters parameters;
  std::unordered_set<Id> tickers;
  // The last `seq` answered, and the count of the steps.
  std::int64_t seq = 0;
  std::uint64_t steps = 0;
  // The engine has one call in flight for a session. Over HTTP a step that ran into the
  // engine's time limit may still be running when the next one arrives, and the two must not
  // share the instance.
  std::mutex lock;
};

} // namespace

struct Program::State {
  plugin::Entry entry;
  Json parameters;
  mutable std::mutex lock;
  std::unordered_map<std::string, std::shared_ptr<Session>> sessions;

  std::shared_ptr<Session> make() const {
    auto session = std::make_shared<Session>();
    session->parameters =
        Parameters::resolve(entry.definition.name, entry.definition.parameters, parameters);
    session->algorithm = entry.make(session->parameters);
    return session;
  }

  std::vector<Ticker> tickers(const Json &params) const {
    auto read = reading("tickers", [&] {
      const auto wire = params.find("tickers");
      if (wire == params.end()) {
        throw std::invalid_argument("tickers must be a list");
      }
      return detail::tickers_from_json(*wire);
    });
    return detail::arranged(entry.definition, std::move(read));
  }

  Json initialize(const std::string &key, const Json &params) {
    const auto offered = params.find("protocol");
    const bool spoken =
        offered != params.end() && offered->is_array() &&
        std::find(offered->begin(), offered->end(), Json(protocol_version)) != offered->end();
    if (!spoken) {
      throw ProtocolError(rpc::unsupported_version,
                          "this program speaks protocol version " +
                              std::to_string(protocol_version) + ", and was offered " +
                              (offered == params.end() ? "none" : offered->dump()));
    }
    const auto seed = params.find("seed");
    if (seed == params.end() || !seed->is_number_unsigned()) {
      throw ProtocolError(rpc::invalid_params, "seed must be an integer that is not negative");
    }
    auto session = make();
    session->algorithm->seed(seed->get<std::uint64_t>());
    Json result = Json::object();
    result["protocol"] = protocol_version;
    result["name"] = entry.definition.name;
    result["description"] = entry.definition.description;
    if (auto document = declaration(session->algorithm->indicators())) {
      result["indicators"] = std::move(*document);
    }
    const std::lock_guard guard(lock);
    if (!sessions.emplace(key, std::move(session)).second) {
      throw ProtocolError(rpc::invalid_params, "this session is already open");
    }
    return result;
  }

  Json step(Session &session, const Json &params) const {
    const auto seq = params.find("seq");
    if (seq == params.end() || !seq->is_number_integer()) {
      throw ProtocolError(rpc::invalid_params, "seq must be an integer");
    }
    const auto number = seq->get<std::int64_t>();
    if (number <= session.seq) {
      throw ProtocolError(rpc::invalid_params,
                          "step " + std::to_string(number) + " was already answered");
    }
    const detail::StepData data = reading("the step", [&] { return detail::StepData(params); });
    session.seq = number;
    ++session.steps;
    const Step step(Step::Parts{session.steps, data.request(), &data.series, data.fills});
    Json actions = Json::array();
    for (const auto &action : session.algorithm->step(step)) {
      if (action.is_submission() &&
          session.tickers.find(action.ticker()) == session.tickers.end()) {
        throw std::logic_error("step() returned an order on " + action.ticker().to_string() +
                               ", which is not a ticker of this run");
      }
      actions.push_back(detail::action_to_json(action.record()));
    }
    Json result = Json::object();
    result["actions"] = std::move(actions);
    return result;
  }

  Json call(Session &session, const std::string &method, const Json &params) const {
    Json result = Json::object();
    if (method == "validate") {
      session.algorithm->validate(tickers(params));
    } else if (method == "setup") {
      const auto rules = params.find("rules");
      if (rules == params.end() || !rules->is_object()) {
        throw ProtocolError(rpc::invalid_params, "rules must be an object");
      }
      auto known = reading("rules", [&] { return detail::rules_from_json(*rules); });
      const auto arranged = tickers(params);
      session.tickers.clear();
      for (const auto &ticker : arranged) {
        session.tickers.insert(ticker.id);
      }
      session.algorithm->set_rules(std::move(known));
      session.algorithm->setup(arranged);
    } else if (method == "step") {
      return step(session, params);
    } else if (method == "parameters") {
      result["parameters"] = session.parameters.json();
    } else if (method == "store_state") {
      Json state = detail::capture_state(*session.algorithm);
      result["state"] = state.empty() ? Json() : std::move(state);
    } else {
      const auto state = params.find("state");
      detail::restore_state(*session.algorithm, state == params.end() ? Json() : *state);
    }
    return result;
  }

  Json dispatch(const std::string &method, const Json &params) {
    const auto key = params.find("session");
    if (key == params.end() || !key->is_string()) {
      throw ProtocolError(rpc::invalid_params, "session is missing");
    }
    const auto &name = key->get_ref<const std::string &>();
    if (method == "initialize") {
      return initialize(name, params);
    }
    if (method == "terminate") {
      std::shared_ptr<Session> ended;
      {
        const std::lock_guard guard(lock);
        if (const auto found = sessions.find(name); found != sessions.end()) {
          ended = std::move(found->second);
          sessions.erase(found);
        }
      }
      // The algorithm's destructor runs here, outside the lock.
      return Json::object();
    }
    static const char *const known[] = {"validate",   "setup",       "step",
                                        "parameters", "store_state", "restore_state"};
    if (std::find(std::begin(known), std::end(known), method) == std::end(known)) {
      throw ProtocolError(rpc::method_not_found, "no such method: " + method);
    }
    std::shared_ptr<Session> session;
    {
      const std::lock_guard guard(lock);
      if (const auto found = sessions.find(name); found != sessions.end()) {
        session = found->second;
      }
    }
    if (!session) {
      throw ProtocolError(rpc::unknown_session, "unknown session");
    }
    const std::lock_guard guard(session->lock);
    return call(*session, method, params);
  }
};

Program::Program(plugin::Entry entry, Json parameters) : state_(std::make_unique<State>()) {
  state_->entry = std::move(entry);
  state_->parameters = std::move(parameters);
  const Definition &definition = state_->entry.definition;
  Id::parse(definition.id);
  check_slots(definition.name, definition.slots);
  declaration(state_->make()->algorithm->indicators());
}

Program::~Program() = default;

const std::string &Program::name() const noexcept { return state_->entry.definition.name; }

std::size_t Program::sessions() const {
  const std::lock_guard guard(state_->lock);
  return state_->sessions.size();
}

Answer Program::answer(std::string_view data, bool log_in_reply) {
  Answer answer;
  Json message;
  try {
    message = parse_message(data);
  } catch (const ProtocolError &error) {
    // Answered even without an id: what cannot be read cannot be known to be a notification.
    answer.reply = error_text(nullptr, error.code, error.what(), {});
    return answer;
  }
  const auto found = message.find("id");
  const Json id = found == message.end() ? Json() : *found;
  static const std::vector<Json> none;
  const std::vector<Json> &sent = log_in_reply ? answer.log : none;
  std::string text;
  try {
    static const Json empty = Json::object();
    const auto params = message.find("params");
    Json result;
    {
      const detail::LogCapture capture(name(), answer.log);
      result = state_->dispatch(message["method"].get_ref<const std::string &>(),
                                params != message.end() && params->is_object() ? *params : empty);
    }
    if (log_in_reply && !answer.log.empty()) {
      result["log"] = answer.log;
    }
    Json body = Json::object();
    body["jsonrpc"] = "2.0";
    body["id"] = id;
    body["result"] = std::move(result);
    // Written inside the try, because a state may hold text that is not UTF-8.
    text = body.dump();
  } catch (const ProtocolError &error) {
    text = error_text(id, error.code, error.what(), sent);
  } catch (const Refusal &refusal) {
    text = error_text(id, rpc::refused, refusal.what(), sent);
  } catch (const std::exception &error) {
    std::fprintf(stderr, "%s: %s\n", name().c_str(), error.what());
    text = error_text(id, rpc::internal_error, error.what(), sent);
  } catch (...) {
    std::fprintf(stderr, "%s: something that is not an exception was thrown\n", name().c_str());
    text =
        error_text(id, rpc::internal_error, "something that is not an exception was thrown", sent);
  }
  if (!id.is_null()) {
    answer.reply = std::move(text);
  }
  return answer;
}

} // namespace neurotrader
