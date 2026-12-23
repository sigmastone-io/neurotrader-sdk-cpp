// SPDX-FileCopyrightText: 2026 Sigmastone OÜ
// SPDX-License-Identifier: MPL-2.0

// The plugin form: a dynamic library that the engine loads.
//
// An author writes one line, once, in one source file of the library:
//
//   NEUROTRADER_EXPORT_ALGORITHMS(Crossover, Breakout)
//
// It defines the six functions that the engine looks for. Everything behind them is in the
// SDK: the handle, the barrier that no exception crosses, the JSON of the rare calls and the
// records of a step. The boundary is that of the Rust SDK (`neurotrader-sdk`, `src/abi/`),
// and a library made here is loaded as one made there is.
//
// The name of the library, by which the engine files it, is `NEUROTRADER_PLUGIN_NAME`. The
// CMake function `neurotrader_add_plugin` sets it to the name of the target.

#pragma once

#include <concepts>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

#include "neurotrader/algorithm.hpp"
#include "neurotrader/id.hpp"

namespace neurotrader::plugin {

// The version of the boundary: the functions, the method numbers and the record layouts.
inline constexpr std::uint32_t abi_version = 3;

// What a function of the boundary returns. Zero is success, and every failure is negative.
enum class Status : std::int32_t {
  ok = 0,
  // Nothing was written, and the length needed was reported. The engine calls again.
  buffer_too_small = -1,
  unknown_method = -2,
  unknown_algorithm = -3,
  invalid_handle = -4,
  invalid_input = -5,
  // The algorithm declined. Its message is the payload.
  refused = -6,
  // An exception left the algorithm. Its message is the payload.
  raised = -7,
  internal = -8,
};

// The methods of `nt_instance_call`.
enum class Method : std::uint32_t {
  validate = 1,
  setup = 2,
  step = 3,
  parameters = 4,
  indicators = 5,
  store_state = 6,
  restore_state = 7,
  fills = 8,
};

// The function through which the engine receives log lines.
using LogFn = void (*)(std::uint32_t level, const std::uint8_t *target, std::size_t target_len,
                       const std::uint8_t *message, std::size_t message_len);

// One algorithm of a library: its catalog entry and how an instance is made.
struct Entry {
  Definition definition;
  std::function<std::unique_ptr<Algorithm>(const Parameters &)> make;
};

template <class A>
concept Exportable = std::derived_from<A, Algorithm> && requires {
  { A::definition() } -> std::convertible_to<Definition>;
} && (std::constructible_from<A, const Parameters &> || std::default_initializable<A>);

template <Exportable A> Entry entry() {
  return {A::definition(), [](const Parameters &parameters) -> std::unique_ptr<Algorithm> {
            if constexpr (std::constructible_from<A, const Parameters &>) {
              return std::make_unique<A>(parameters);
            } else {
              static_cast<void>(parameters);
              return std::make_unique<A>();
            }
          }};
}

// The algorithms that one library publishes.
class Library {
public:
  // Throws `std::invalid_argument` for a definition that cannot be published: an id that is
  // not a UUID, two algorithms with one id, a parameter that contradicts itself.
  Library(std::string name, std::vector<Entry> entries);

  template <Exportable... Algorithms> static Library of(std::string name) {
    return Library(std::move(name), {entry<Algorithms>()...});
  }

  const std::string &name() const noexcept { return name_; }
  const std::vector<Entry> &entries() const noexcept { return entries_; }
  // The algorithm with this id, or null.
  const Entry *find(const Id &id) const noexcept;
  // The document that `nt_manifest` answers.
  const std::string &manifest() const noexcept { return manifest_; }

private:
  std::string name_;
  std::vector<Entry> entries_;
  std::vector<Id> ids_;
  std::string manifest_;
};

// The bodies of the exported functions. `library` makes the library at the first call, inside
// the barrier, so that a definition that cannot be published is an answer and not a crash.
using LibraryFn = const Library &(*)();

std::int32_t manifest(LibraryFn library, std::uint8_t *out, std::size_t capacity,
                      std::size_t *out_len) noexcept;
std::int32_t instance_new(LibraryFn library, const std::uint8_t *id, const std::uint8_t *params,
                          std::size_t params_len, std::uint64_t seed,
                          std::uint64_t *out_handle) noexcept;
std::int32_t instance_call(std::uint64_t handle, std::uint32_t method, const std::uint8_t *input,
                           std::size_t input_len, std::uint8_t *out, std::size_t capacity,
                           std::size_t *out_len) noexcept;
std::int32_t instance_free(std::uint64_t handle) noexcept;
std::int32_t set_log_sink(LogFn sink) noexcept;

} // namespace neurotrader::plugin

#if defined(_WIN32)
#define NEUROTRADER_EXPORT __declspec(dllexport)
#else
#define NEUROTRADER_EXPORT __attribute__((visibility("default")))
#endif

// Defines the six functions of the plugin boundary for the algorithms named. Write it once,
// at namespace scope, in one source file of the library.
#define NEUROTRADER_EXPORT_ALGORITHMS(...)                                                         \
  namespace {                                                                                      \
  const ::neurotrader::plugin::Library &neurotrader_plugin_library() {                             \
    static const auto library =                                                                    \
        ::neurotrader::plugin::Library::of<__VA_ARGS__>(NEUROTRADER_PLUGIN_NAME);                  \
    return library;                                                                                \
  }                                                                                                \
  }                                                                                                \
  extern "C" {                                                                                     \
  NEUROTRADER_EXPORT std::uint32_t nt_abi_version() { return ::neurotrader::plugin::abi_version; } \
  NEUROTRADER_EXPORT std::int32_t nt_manifest(std::uint8_t *out, std::size_t capacity,             \
                                              std::size_t *out_len) {                              \
    return ::neurotrader::plugin::manifest(&neurotrader_plugin_library, out, capacity, out_len);   \
  }                                                                                                \
  NEUROTRADER_EXPORT std::int32_t nt_instance_new(const std::uint8_t *id,                          \
                                                  const std::uint8_t *params,                      \
                                                  std::size_t params_len, std::uint64_t seed,      \
                                                  std::uint64_t *out_handle) {                     \
    return ::neurotrader::plugin::instance_new(&neurotrader_plugin_library, id, params,            \
                                               params_len, seed, out_handle);                      \
  }                                                                                                \
  NEUROTRADER_EXPORT std::int32_t nt_instance_call(std::uint64_t handle, std::uint32_t method,     \
                                                   const std::uint8_t *input,                      \
                                                   std::size_t input_len, std::uint8_t *out,       \
                                                   std::size_t capacity, std::size_t *out_len) {   \
    return ::neurotrader::plugin::instance_call(handle, method, input, input_len, out, capacity,   \
                                                out_len);                                          \
  }                                                                                                \
  NEUROTRADER_EXPORT std::int32_t nt_instance_free(std::uint64_t handle) {                         \
    return ::neurotrader::plugin::instance_free(handle);                                           \
  }                                                                                                \
  NEUROTRADER_EXPORT std::int32_t nt_set_log_sink(::neurotrader::plugin::LogFn sink) {             \
    return ::neurotrader::plugin::set_log_sink(sink);                                              \
  }                                                                                                \
  }                                                                                                \
  static_assert(true, "NEUROTRADER_EXPORT_ALGORITHMS takes a semicolon")
