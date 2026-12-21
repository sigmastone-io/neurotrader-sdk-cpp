// SPDX-FileCopyrightText: 2026 Sigmastone OÜ
// SPDX-License-Identifier: MPL-2.0

// How the arrays of a step are laid out in a buffer.
//
// A count header, then the arrays back to back, with no separators and no padding between
// them. Every record is a multiple of 8 bytes, so each array begins aligned if the buffer
// does.
//
// Every buffer of a step is 8-aligned, by contract. That lets both sides read the arrays in
// place and copy nothing, on a path that runs once for each candle. A buffer that is not
// aligned is refused, because reading it would be undefined behaviour. `AlignedBuffer` is
// what a host or a test holds.
//
// A decoder returns views into the buffer it was given. They are valid for as long as that
// buffer is, and no longer.
//
// The layouts are those of the Rust SDK (`neurotrader-sdk`, `src/abi/frame.rs`).

#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <span>
#include <stdexcept>
#include <string>
#include <vector>

#include "neurotrader/abi/record.hpp"

namespace neurotrader::abi {

// The alignment that every buffer of a step must satisfy.
inline constexpr std::size_t buffer_align = 8;

// Why a buffer could not be read or written as the frame it should be.
class FrameError : public std::runtime_error {
public:
  enum class Kind {
    // The buffer is shorter than its header says, or than the frame to write.
    length_mismatch,
    // The buffer is not 8-aligned.
    misaligned,
  };

  FrameError(Kind kind, std::size_t expected, std::size_t actual)
      : std::runtime_error(describe(kind, expected, actual)), kind_(kind), expected_(expected),
        actual_(actual) {}

  Kind kind() const noexcept { return kind_; }
  // The number of bytes the frame needs. Zero for a misaligned buffer.
  std::size_t expected() const noexcept { return expected_; }
  // The number of bytes the buffer has. Zero for a misaligned buffer.
  std::size_t actual() const noexcept { return actual_; }

private:
  static std::string describe(Kind kind, std::size_t expected, std::size_t actual) {
    if (kind == Kind::misaligned) {
      return "buffer is not 8-aligned, so its records cannot be read in place";
    }
    return "payload is " + std::to_string(actual) + " bytes, but its header describes " +
           std::to_string(expected);
  }

  Kind kind_;
  std::size_t expected_;
  std::size_t actual_;
};

// What the host sends first in a step: how many records of each array follow.
//
// The arrays come in the order of the fields, then one `Account` record, then the
// liabilities, then the values of the indicators that the host computes.
struct StepRequestHeader {
  std::uint32_t candle_count;
  std::uint32_t holding_count;
  std::uint32_t order_count;
  std::uint32_t liability_count;
};

// What the plugin sends back first: how many actions follow, then how many indicator values.
struct StepReplyHeader {
  std::uint32_t action_count;
  std::uint32_t indicator_count;
  std::uint64_t pad;
};

// What the host sends first when it reports fills: how many records follow.
struct FillsHeader {
  std::uint32_t fill_count;
  std::array<std::uint32_t, 3> pad;
};

static_assert(sizeof(StepRequestHeader) == 16 && std::is_trivially_copyable_v<StepRequestHeader>);
static_assert(sizeof(StepReplyHeader) == 16 && std::is_trivially_copyable_v<StepReplyHeader>);
static_assert(sizeof(FillsHeader) == 16 && std::is_trivially_copyable_v<FillsHeader>);

// The bytes that the header and the three arrays of a request occupy. A host built before
// margin existed sent these and nothing after them.
constexpr std::size_t request_arrays_len(std::size_t candles, std::size_t holdings,
                                         std::size_t orders) noexcept {
  return sizeof(StepRequestHeader) + candles * sizeof(Candle) + holdings * sizeof(Holding) +
         orders * sizeof(OrderView);
}

// The bytes that a request occupies, with its account record and its liabilities, and without
// indicator values.
constexpr std::size_t request_len(std::size_t candles, std::size_t holdings, std::size_t orders,
                                  std::size_t liabilities) noexcept {
  return request_arrays_len(candles, holdings, orders) + sizeof(Account) +
         liabilities * sizeof(Liability);
}

// The bytes that a reply occupies.
constexpr std::size_t reply_len(std::size_t actions, std::size_t indicators) noexcept {
  return sizeof(StepReplyHeader) + actions * sizeof(Action) + indicators * sizeof(double);
}

// The bytes that a report of fills occupies.
constexpr std::size_t fills_len(std::size_t fills) noexcept {
  return sizeof(FillsHeader) + fills * sizeof(Fill);
}

namespace detail {

inline void check(std::span<const std::byte> buffer, std::size_t needed) {
  if (reinterpret_cast<std::uintptr_t>(buffer.data()) % buffer_align != 0) {
    throw FrameError(FrameError::Kind::misaligned, 0, 0);
  }
  if (buffer.size() < needed) {
    throw FrameError(FrameError::Kind::length_mismatch, needed, buffer.size());
  }
}

template <class T> std::size_t write_one(std::span<std::byte> out, std::size_t at, const T &value) {
  std::memcpy(out.data() + at, &value, sizeof(T));
  return at + sizeof(T);
}

template <class T>
std::size_t write_all(std::span<std::byte> out, std::size_t at, std::span<const T> values) {
  if (!values.empty()) {
    std::memcpy(out.data() + at, values.data(), values.size_bytes());
  }
  return at + values.size_bytes();
}

template <class T> T read_one(std::span<const std::byte> input, std::size_t at) {
  T value;
  std::memcpy(&value, input.data() + at, sizeof(T));
  return value;
}

// The records are read where they lie. `check` has confirmed that the buffer is 8-aligned and
// long enough, and every record before `at` is a multiple of 8 bytes.
template <class T>
std::span<const T> read_all(std::span<const std::byte> input, std::size_t &at, std::size_t count) {
  const T *first = reinterpret_cast<const T *>(input.data() + at);
  at += count * sizeof(T);
  return {first, count};
}

} // namespace detail

// A request, as views into the buffer of the host.
struct StepRequest {
  std::span<const Candle> candles;
  std::span<const Holding> holdings;
  std::span<const OrderView> orders;
  // Null from a host built before margin existed, which sent the three arrays and nothing
  // after them. Read that as a spot account.
  const Account *account = nullptr;
  std::span<const Liability> liabilities;
  // The values of the series that the host computes, or nothing. No count travels with them:
  // whoever reads them holds their number to the series that `Setup` listed.
  std::span<const double> indicators;
};

// A reply, as views into the buffer of the plugin.
struct StepReply {
  std::span<const Action> actions;
  std::span<const double> indicators;
};

// Writes a request into `out` and returns its length. `out` must be 8-aligned and hold at
// least `request_len` bytes.
//
// The arrays must already be in the order that the contract requires. This function does not
// sort.
inline std::size_t encode_request(std::span<const Candle> candles,
                                  std::span<const Holding> holdings,
                                  std::span<const OrderView> orders, const Account &account,
                                  std::span<const Liability> liabilities,
                                  std::span<std::byte> out) {
  detail::check(out,
                request_len(candles.size(), holdings.size(), orders.size(), liabilities.size()));
  const StepRequestHeader header{
      static_cast<std::uint32_t>(candles.size()),
      static_cast<std::uint32_t>(holdings.size()),
      static_cast<std::uint32_t>(orders.size()),
      static_cast<std::uint32_t>(liabilities.size()),
  };
  std::size_t at = detail::write_one(out, 0, header);
  at = detail::write_all(out, at, candles);
  at = detail::write_all(out, at, holdings);
  at = detail::write_all(out, at, orders);
  at = detail::write_one(out, at, account);
  return detail::write_all(out, at, liabilities);
}

// Appends the values of the series that the host computes to a request that `encode_request`
// wrote, and returns the new length. `written` is what `encode_request` returned.
//
// The values follow the liabilities, one for each series in the order that `Setup` listed
// them, and NaN for a series that is warming up.
inline std::size_t append_indicators(std::size_t written, std::span<const double> values,
                                     std::span<std::byte> out) {
  detail::check(out, written + values.size_bytes());
  return detail::write_all(out, written, values);
}

// Reads a request.
//
// The header and the three arrays are required. The account record and the liabilities are
// read when the payload carries them, and a payload that ends with the arrays is accepted as
// one from a host that predates them. Whatever follows the liabilities is the indicator
// values.
inline StepRequest decode_request(std::span<const std::byte> input) {
  detail::check(input, sizeof(StepRequestHeader));
  const auto header = detail::read_one<StepRequestHeader>(input, 0);
  const std::size_t arrays =
      request_arrays_len(header.candle_count, header.holding_count, header.order_count);
  if (input.size() < arrays) {
    throw FrameError(FrameError::Kind::length_mismatch, arrays, input.size());
  }

  StepRequest request;
  std::size_t at = sizeof(StepRequestHeader);
  request.candles = detail::read_all<Candle>(input, at, header.candle_count);
  request.holdings = detail::read_all<Holding>(input, at, header.holding_count);
  request.orders = detail::read_all<OrderView>(input, at, header.order_count);
  if (input.size() == arrays) {
    return request;
  }

  const std::size_t needed = arrays + sizeof(Account) + header.liability_count * sizeof(Liability);
  if (input.size() < needed) {
    throw FrameError(FrameError::Kind::length_mismatch, needed, input.size());
  }
  request.account = detail::read_all<Account>(input, at, 1).data();
  request.liabilities = detail::read_all<Liability>(input, at, header.liability_count);

  const std::size_t tail = input.size() - needed;
  if (tail % sizeof(double) != 0) {
    const std::size_t rounded = (tail / sizeof(double) + 1) * sizeof(double);
    throw FrameError(FrameError::Kind::length_mismatch, needed + rounded, input.size());
  }
  request.indicators = detail::read_all<double>(input, at, tail / sizeof(double));
  return request;
}

// Writes a reply into `out` and returns its length. `out` must be 8-aligned and hold at least
// `reply_len` bytes.
//
// `actions` must be in the order the algorithm emitted them: a batch is worked in sequence,
// so a cancellation emitted before its replacement releases the collateral that the
// replacement needs. `indicators` must be in the order that `Setup` reported the series.
inline std::size_t encode_reply(std::span<const Action> actions, std::span<const double> indicators,
                                std::span<std::byte> out) {
  detail::check(out, reply_len(actions.size(), indicators.size()));
  const StepReplyHeader header{
      static_cast<std::uint32_t>(actions.size()),
      static_cast<std::uint32_t>(indicators.size()),
      0,
  };
  std::size_t at = detail::write_one(out, 0, header);
  at = detail::write_all(out, at, actions);
  return detail::write_all(out, at, indicators);
}

// Reads a reply.
inline StepReply decode_reply(std::span<const std::byte> input) {
  detail::check(input, sizeof(StepReplyHeader));
  const auto header = detail::read_one<StepReplyHeader>(input, 0);
  const std::size_t needed = reply_len(header.action_count, header.indicator_count);
  if (input.size() < needed) {
    throw FrameError(FrameError::Kind::length_mismatch, needed, input.size());
  }
  StepReply reply;
  std::size_t at = sizeof(StepReplyHeader);
  reply.actions = detail::read_all<Action>(input, at, header.action_count);
  reply.indicators = detail::read_all<double>(input, at, header.indicator_count);
  return reply;
}

// Writes a report of fills into `out` and returns its length. `out` must be 8-aligned and
// hold at least `fills_len` bytes. The records must already be sorted by order id, then by
// time.
inline std::size_t encode_fills(std::span<const Fill> fills, std::span<std::byte> out) {
  detail::check(out, fills_len(fills.size()));
  const FillsHeader header{static_cast<std::uint32_t>(fills.size()), {}};
  const std::size_t at = detail::write_one(out, 0, header);
  return detail::write_all(out, at, fills);
}

// Reads a report of fills.
inline std::span<const Fill> decode_fills(std::span<const std::byte> input) {
  detail::check(input, sizeof(FillsHeader));
  const auto header = detail::read_one<FillsHeader>(input, 0);
  const std::size_t needed = fills_len(header.fill_count);
  if (input.size() < needed) {
    throw FrameError(FrameError::Kind::length_mismatch, needed, input.size());
  }
  std::size_t at = sizeof(FillsHeader);
  return detail::read_all<Fill>(input, at, header.fill_count);
}

// A buffer on the heap that satisfies `buffer_align`, for a host or a test to reuse across
// the steps of a run. Its bytes start at zero.
class AlignedBuffer {
public:
  AlignedBuffer() = default;
  explicit AlignedBuffer(std::size_t size) { resize(size); }

  // Sets the number of bytes. The contents are not kept in a defined state: call this before
  // a frame is written, never between reading the parts of one.
  void resize(std::size_t size) {
    words_.resize((size + buffer_align - 1) / buffer_align);
    size_ = size;
  }

  std::size_t size() const noexcept { return size_; }

  std::span<std::byte> bytes() noexcept {
    return {reinterpret_cast<std::byte *>(words_.data()), size_};
  }

  std::span<const std::byte> bytes() const noexcept {
    return {reinterpret_cast<const std::byte *>(words_.data()), size_};
  }

private:
  // Words, because a vector of bytes promises no alignment beyond one.
  std::vector<std::uint64_t> words_;
  std::size_t size_ = 0;
};

} // namespace neurotrader::abi
