// SPDX-FileCopyrightText: 2026 Sigmastone OÜ
// SPDX-License-Identifier: MPL-2.0

// The fixed layouts that a step carries across the plugin boundary.
//
// Seven records and the form of an amount in them, all little-endian, none with implicit padding:
// every field is naturally aligned where it sits or follows an explicit `pad`, so the bytes of a
// record are fully determined. Most carry a `reserved` tail, which lets a field be added later
// without the layout moving. A writer leaves `pad` and `reserved` at zero.
//
// A price, a quantity, a balance and a fee are exact, and cross as a `Decimal`. A volume, a
// leverage and a margin level are statistics, and cross as a double.
//
// Times are microseconds since the Unix epoch. An absent optional price is `absent`, and an
// absent id is the all-zero UUID (`no_id`).
//
// The order of every array is part of the contract:
//
//   Holding     sorted ascending by asset id
//   Candle      sorted ascending by ticker id
//   OrderView   the broker's own queue order, oldest first, not sorted
//   Action      the order the algorithm emitted them in, never reordered
//   Fill        sorted ascending by order id, then by time
//   Liability   sorted ascending by asset id
//
// The layouts are those of the Rust SDK (`neurotrader-sdk`, `src/abi/record.rs`), which is
// their definition. The tests hold them to the frames that SDK recorded.

#pragma once

#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <type_traits>

namespace neurotrader::abi {

// A step is read in place, so the records must mean the same bytes on both sides.
static_assert(std::endian::native == std::endian::little,
              "the plugin boundary is little-endian, and so must the target be");
static_assert(sizeof(double) == 8 && sizeof(std::size_t) == 8,
              "the plugin boundary needs a 64-bit target with 8-byte doubles");

// A UUID as its 16 bytes, in the order its text form prints them.
using Id = std::array<std::uint8_t, 16>;

// The all-zero UUID, which is how every record spells "no id here".
inline constexpr Id no_id{};

// How many leverage levels an account record can carry.
inline constexpr std::size_t max_leverage_levels = 8;

// The tags the records use for the order enums. The values are frozen: a new one may be
// added, and none may be renumbered.
namespace tag {

inline constexpr std::uint8_t side_buy = 0;
inline constexpr std::uint8_t side_sell = 1;

inline constexpr std::uint8_t type_market = 0;
inline constexpr std::uint8_t type_limit = 1;
inline constexpr std::uint8_t type_stop_market = 2;
inline constexpr std::uint8_t type_stop_limit = 3;
inline constexpr std::uint8_t type_take_profit = 4;
inline constexpr std::uint8_t type_stop_loss = 5;

inline constexpr std::uint8_t status_pending = 0;
inline constexpr std::uint8_t status_open = 1;
inline constexpr std::uint8_t status_triggered = 2;
inline constexpr std::uint8_t status_partially_filled = 3;
inline constexpr std::uint8_t status_filled = 4;
inline constexpr std::uint8_t status_canceled = 5;
inline constexpr std::uint8_t status_rejected = 6;
inline constexpr std::uint8_t status_expired = 7;

inline constexpr std::uint8_t tif_gtc = 0;
inline constexpr std::uint8_t tif_ioc = 1;
inline constexpr std::uint8_t tif_fok = 2;
// Good till date: the instant is in the record's `tif_expiry_us`.
inline constexpr std::uint8_t tif_gtd = 3;
// Day: the order expires at the close of the session it was placed in.
inline constexpr std::uint8_t tif_day = 4;

inline constexpr std::uint8_t action_submit = 1;
inline constexpr std::uint8_t action_cancel = 2;
inline constexpr std::uint8_t action_close = 3;

} // namespace tag

// An exact amount: a whole number of 96 bits and the number of its decimal places. 16 bytes.
//
// `flags` holds the places, from 0 to 28, in its bits 16 to 23 and the sign in bit 31. Its other
// bits are zero. The value is the whole number `hi:mid:lo` divided by ten to the power of the
// places. The places are kept as the venue wrote them, so 50600.00 and 50600 are two forms of
// one amount, and two records with other bytes may be equal.
//
// The author never sees this form. The SDK turns it into a `neurotrader::Decimal` and back.
struct Decimal {
  std::uint32_t flags;
  std::uint32_t lo;
  std::uint32_t mid;
  std::uint32_t hi;

  friend constexpr bool operator==(const Decimal &, const Decimal &) noexcept = default;
};

// No amount, such as the limit price of a market order. No amount has these flags.
inline constexpr Decimal absent{0xFFFF'FFFFU, 0, 0, 0};

// The most decimal places an amount can have.
inline constexpr int max_places = 28;

// The balance of one asset. 64 bytes.
struct Holding {
  Id asset;
  Decimal free;
  Decimal frozen;
  std::array<std::uint64_t, 2> reserved;
};

// One candle of one ticker. 192 bytes.
//
// Each price is here twice: exact, for a decision, and as the nearest double, for an indicator.
struct Candle {
  Id ticker;
  std::int64_t open_time_us;
  std::int64_t close_time_us;
  Decimal open;
  Decimal high;
  Decimal low;
  Decimal close;
  double open_f64;
  double high_f64;
  double low_f64;
  double close_f64;
  double volume;
  double quote_asset_volume;
  double taker_buy_base_asset_volume;
  double taker_buy_quote_asset_volume;
  std::uint64_t number_of_trades;
  std::array<std::uint64_t, 3> reserved;
};

// What an algorithm is shown of one order it still has working with the broker. 216 bytes.
struct OrderView {
  Id id;
  // `no_id` for an order the algorithm placed itself.
  Id parent;
  Id oco_group;
  Id ticker;
  Decimal quantity;
  // The stop or trigger price, for the types that have one. `absent` otherwise.
  Decimal trigger_price;
  // The limit price, for the types that have one. `absent` otherwise.
  Decimal limit_price;
  Decimal filled_quantity;
  Decimal filled_notional;
  Decimal fees;
  std::int64_t created_us;
  std::int64_t updated_us;
  // Only meaningful when `time_in_force` is `tag::tif_gtd`.
  std::int64_t tif_expiry_us;
  std::uint8_t side;
  std::uint8_t order_type;
  std::uint8_t status;
  std::uint8_t time_in_force;
  std::array<std::uint8_t, 4> pad;
  // The leverage the order was placed at, 1.0 for a spot order.
  double leverage;
  std::array<std::uint64_t, 2> reserved;
};

// One thing an algorithm wants done. 136 bytes.
//
// A submission leaves `order_id` at `no_id`: the host mints the id, and the algorithm learns
// it from the open orders of the next step. `oco_group` is the algorithm's to mint, because
// only the algorithm can say that several submissions of one batch are alternatives.
struct Action {
  // `no_id` for a submission. The order addressed, for a cancellation or a close.
  Id order_id;
  Id oco_group;
  Id ticker;
  Decimal quantity;
  Decimal trigger_price;
  Decimal limit_price;
  // Only meaningful when `time_in_force` is `tag::tif_gtd`.
  std::int64_t tif_expiry_us;
  std::uint8_t kind;
  std::uint8_t side;
  std::uint8_t order_type;
  std::uint8_t time_in_force;
  std::array<std::uint8_t, 4> pad;
  // The leverage a submission asks for, 1.0 for a spot order. Ignored on a cancellation or a
  // close.
  double leverage;
  std::array<std::uint64_t, 2> reserved;
};

// One execution that the broker made against an order of this instance. 144 bytes.
struct Fill {
  Id order;
  // `no_id` for an order the algorithm placed itself.
  Id parent;
  Id ticker;
  Id fee_asset;
  Decimal price;
  Decimal quantity;
  Decimal fee;
  std::int64_t time_us;
  std::uint8_t side;
  std::array<std::uint8_t, 7> pad;
  std::array<std::uint64_t, 2> reserved;
};

// The account beyond its balances. 200 bytes.
//
// One record for each step, after the open orders and before the liabilities. On a spot
// account `margin_account` is zero and the three levels are NaN.
struct Account {
  Decimal assets;
  Decimal liabilities;
  Decimal equity;
  // Cash that may be spent, in the reporting asset. Zero without settlement.
  Decimal settled_cash;
  // Proceeds that have not settled yet, in the reporting asset. Zero without settlement.
  Decimal unsettled_cash;
  // Positive infinity when nothing is owed.
  double margin_level;
  double margin_call_level;
  double normal_level;
  double liquidation_level;
  // The first `level_count` entries are the levels on offer, ascending. The rest are zero.
  std::array<double, max_leverage_levels> leverage_levels;
  std::uint32_t level_count;
  std::uint8_t margin_call;
  // Whether the account is a margin account at all, which decides whether the levels above
  // mean anything.
  std::uint8_t margin_account;
  std::uint8_t liquidated;
  // Whether `settled_cash` and `unsettled_cash` mean anything.
  std::uint8_t has_settlement;
  std::array<std::uint64_t, 2> reserved;
};

// What the account owes in one asset. 64 bytes.
struct Liability {
  Id asset;
  Decimal borrowed;
  Decimal interest;
  std::array<std::uint64_t, 2> reserved;
};

namespace detail {

// What lets a record be read where it lies in a buffer: a fixed layout, no constructor to
// run, and an alignment that an 8-aligned buffer satisfies.
template <class Record>
inline constexpr bool is_wire_record =
    std::is_standard_layout_v<Record> && std::is_trivially_copyable_v<Record> &&
    std::is_trivially_default_constructible_v<Record> && alignof(Record) == 8;

} // namespace detail

static_assert(std::is_standard_layout_v<Decimal> && std::is_trivially_copyable_v<Decimal> &&
              sizeof(Decimal) == 16 && alignof(Decimal) == 4);
static_assert(detail::is_wire_record<Holding> && sizeof(Holding) == 64);
static_assert(detail::is_wire_record<Candle> && sizeof(Candle) == 192);
static_assert(detail::is_wire_record<OrderView> && sizeof(OrderView) == 216);
static_assert(detail::is_wire_record<Action> && sizeof(Action) == 136);
static_assert(detail::is_wire_record<Fill> && sizeof(Fill) == 144);
static_assert(detail::is_wire_record<Account> && sizeof(Account) == 200);
static_assert(detail::is_wire_record<Liability> && sizeof(Liability) == 64);

} // namespace neurotrader::abi
