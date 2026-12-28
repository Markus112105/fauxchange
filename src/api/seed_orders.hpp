#pragma once

// The seed orders of one symbol: which orders fill its book at start-up when the config has
// `seeded_books`.
//
// This is the generating procedure of tickets/0001-depth/design.md, section 6.4, and nothing
// else. The names below (c, PB, G, PA, NB, NA, v, w) are the names it uses there.
//
// Pure integer arithmetic: no I/O, no clock, no random source, no floating point, and no call
// to OrderBook. The same arguments give the same orders on every run and on every platform.
// The functions build a list of commands for OrderBook::add(); they keep nothing, and the
// list is not a book.

#include "common/fixed_point.hpp"
#include "engine/types.hpp"

#include <cstddef>
#include <cstdint>
#include <vector>

namespace fauxchange::api {

/// The values computed once per symbol.
struct SeedSymbolValues {
  std::uint64_t c = 0;   // (7 * seed + 1009 * i) mod 10000
  std::uint64_t pb = 0;  // PB: the bid anchor, in ticks
  std::uint64_t g = 0;   // G: the gap between the anchors, in ticks, 1 to 20
  std::uint64_t pa = 0;  // PA: the ask anchor, in ticks
  std::size_t nb = 0;    // NB: the number of bid levels
  std::size_t na = 0;    // NA: the number of ask levels

  friend bool operator==(const SeedSymbolValues&, const SeedSymbolValues&) = default;
};

/// One level of one side, before the tick size and the step size are applied.
struct SeedLevel {
  std::uint64_t draw = 0;  // v for a bid level, w for an ask level: 0 to 9999
  std::uint64_t price_ticks = 0;
  std::uint64_t quantity_steps = 0;

  friend bool operator==(const SeedLevel&, const SeedLevel&) = default;
};

/// `seed` is the config value `seeded_books.seed`, 0 to 999999. `symbol_index` is the
/// symbol's position in the config's `symbols` array, counted from 0: position 0 gets 7700
/// bid levels and 7600 ask levels, every later position 40 and 25.
[[nodiscard]] SeedSymbolValues seed_symbol_values(std::uint64_t seed,
                                                  std::size_t symbol_index) noexcept;

/// Bid level `k`, for k from 0 (the best bid) to values.nb - 1.
[[nodiscard]] SeedLevel seed_bid_level(const SeedSymbolValues& values, std::size_t k) noexcept;

/// Ask level `k`, for k from 0 (the best ask) to values.na - 1.
[[nodiscard]] SeedLevel seed_ask_level(const SeedSymbolValues& values, std::size_t k) noexcept;

/// The orders of one symbol, in the order they are to be added: the bids for k = 0 to NB - 1,
/// then the asks for k = 0 to NA - 1. Order number n, counted from 1, is a GTC limit order
/// with id n and account n; its price is price_ticks * tick_size and its quantity is
/// quantity_steps * step_size. One level is one order, and no order crosses another.
///
/// The arguments must be what the config loader admits next to `seeded_books`: a seed of at
/// most 999999, and a tick size and a step size above zero and at most 10000. Inside those
/// bounds every value stays far below 2^63.
[[nodiscard]] std::vector<engine::Order> seed_orders(std::uint64_t seed, std::size_t symbol_index,
                                                     Price tick_size, Quantity step_size);

}  // namespace fauxchange::api
